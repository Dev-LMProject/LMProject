#include "LMComponent/LMScanComponent.h"
#include "LMComponent/LMInteractionComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "LMInterface/LMBreakable.h"
#include "LMCamera/LMPostProcessCameraModifier.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Pawn.h"

// Sets default values for this component's properties
ULMScanComponent::ULMScanComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled=false;
	// ...
}

// 범위 안의 장치와 단서를 한 번씩 강조하고 원래 렌더링 상태를 보관한다.
bool ULMScanComponent::StartScan()
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	
	if (!IsValid(OwnerPawn) || !OwnerPawn->IsLocallyControlled() || !GetWorld() ||
		!PostProcessModifier.IsValid() ||
		!FMath::IsFinite(ScanRadius) || ScanRadius <= 0.0f ||
		ScanStencilValue < 1 || ScanStencilValue > 255)
	{
		return false;
	}

	// 판정과 파동이 같은 곳에서 시작하도록 시전 위치를 한 번만 읽는다.
	const FVector ScanOrigin = OwnerPawn->GetActorLocation();
	if (ScanOrigin.ContainsNaN()) return false;

	StopScan();
	const TArray<AActor*> Targets = CollectScanTargets(ScanOrigin);
	// 플레이어 블루프린트에서 정한 강도를 이번 스캔의 페이드에 사용한다.
	if (!PostProcessModifier->StartScanWithStrength(ScanStencilValue, ScanOrigin, ScanRadius, ScanVignetteStrength))
	{
		return false;
	}
	TMap<AActor*, int32> Highlights;
	for (AActor* Target : Targets)
	{
		if (Target->IsHidden()) continue;
		const ULMInteractionComponent* Interaction = Target->FindComponentByClass<ULMInteractionComponent>();
		const int32 Stencil = IsValid(Interaction) && FMath::IsWithinInclusive(Interaction->ScanColorId, 1, 255)
			? Interaction->ScanColorId : ScanStencilValue;
		Highlights.Add(Target, Stencil);
		AActor* Clue = IsValid(Interaction) ? Interaction->ScanClueActor.Get() : nullptr;
		if (IsValid(Clue) && !Clue->IsHidden() && Clue->GetLevel() == Target->GetLevel())
			Highlights.FindOrAdd(Clue, Stencil);
	}
	for (const auto& Pair : Highlights)
		HighlightActor(Pair.Key, Pair.Value);

	bIsScanning = true;
	SetComponentTickEnabled(true);
	// 대상 수나 페이드 갱신과 무관하게 스캔이 시작된 뒤 한 번만 알린다.
	if (!ScanSound.IsNull())
	{
		if (UAbilitySystemComponent* ScanASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner()))
		{
			FGameplayCueParameters Cue;
			Cue.Instigator = GetOwner();
			Cue.SourceObject = this;
			ScanASC->ExecuteGameplayCue(LMGameplayTags::Cue_Scan, Cue);
		}
	}
	return true;
}

bool ULMScanComponent::UpdateScanIntensity(float Alpha)
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!bIsScanning||
		!IsValid(OwnerPawn) ||
		!OwnerPawn->IsLocallyControlled() ||
		!PostProcessModifier.IsValid() ||
		!FMath::IsFinite(Alpha))
	{
		StopScan();
		return false;
	}
	PostProcessModifier->UpdateScanPostProcess(Alpha);
	return true;
}

void ULMScanComponent::StopScan()
{
	if (bIsScanning && PostProcessModifier.IsValid())
	{
		PostProcessModifier->StopScanPostProcess();
	}
	bIsScanning = false;
	RestoreHighlights();
}

bool ULMScanComponent::InitializeScan(ULMPostProcessCameraModifier* InPostProcessModifier)
{
	StopScan();
	PostProcessModifier = InPostProcessModifier;
	return PostProcessModifier.IsValid();
}


void ULMScanComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopScan();
	Super::EndPlay(EndPlayReason);
}



// 상호작용 센서, 밟기 영역, 아직 부술 수 있는 본체를 같은 반경에서 찾는다.
TArray<AActor*> ULMScanComponent::CollectScanTargets(const FVector& ScanOrigin) const
{
	TArray<AActor*> Targets;

	UWorld* World = GetWorld();
	AActor* OwnerActor = GetOwner();
	
	if (!World || !IsValid(OwnerActor) ||!FMath::IsFinite(ScanRadius) || ScanRadius <= 0.0f)
	{
		return Targets;
	}
	
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_GameTraceChannel2);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(LMScan),false,OwnerActor);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps,ScanOrigin,FQuat::Identity,ObjectParams,FCollisionShape::MakeSphere(ScanRadius),QueryParams);
	
	static const FName ScanTargetTag(TEXT("LMScanTarget"));
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		const UPrimitiveComponent* HitBody = Overlap.GetComponent();
		if (!IsValid(Target) || Target == OwnerActor || !IsValid(HitBody))
		{
			continue;
		}

		if (HitBody->GetCollisionObjectType() == ECC_GameTraceChannel2)
		{
			const ULMInteractionComponent* Interaction = Target->FindComponentByClass<ULMInteractionComponent>();
			if (!IsValid(Interaction) || HitBody != Interaction->GetDetectionCollision()) continue;
		}
		// 발판은 지정된 밟기 영역, 파괴물은 아직 타격할 수 있는 본체만 스캔에 사용한다.
		else if (!HitBody->ComponentHasTag(ScanTargetTag) && !ILMBreakable::IsHitBody(Target, HitBody, ECC_GameTraceChannel3))
		{
			continue;
		}

		Targets.AddUnique(Target);
	}

	return Targets;
}

void ULMScanComponent::HighlightActor(AActor* Target, int32 Stencil)
{
	if (!IsValid(Target))
	{
		return;
	}
	
	TArray<UMeshComponent*> Meshes;
	Target->GetComponents<UMeshComponent>(Meshes);

	for (UMeshComponent* Mesh : Meshes)
	{
		if (!IsValid(Mesh) || !Mesh->IsVisible() || Mesh->bHiddenInGame ||
			(!Mesh->IsA<UStaticMeshComponent>() &&
			 !Mesh->IsA<USkeletalMeshComponent>()))
		{
			continue;
		}

		// shortcut: 스캔 중 CustomDepth 단독 사용, 동시 효과가 생기면 소유권 처리 추가.
		FLMScanMeshState& State = SavedMeshStates.AddDefaulted_GetRef();

		State.Mesh = Mesh;
		State.bRenderCustomDepth = Mesh->bRenderCustomDepth;
		State.StencilValue = Mesh->CustomDepthStencilValue;
		State.WriteMask = Mesh->CustomDepthStencilWriteMask;

		Mesh->SetCustomDepthStencilWriteMask(ERendererStencilMask::ERSM_Default);
		// 이번 대상에 선택된 스캔 색상 번호를 메시에 적용한다.
		Mesh->SetCustomDepthStencilValue(Stencil);
		Mesh->SetRenderCustomDepth(true);
	}
}

void ULMScanComponent::RestoreHighlights()
{
	for (const FLMScanMeshState& State : SavedMeshStates)
	{
		if (UMeshComponent* Mesh = State.Mesh.Get())
		{
			Mesh->SetCustomDepthStencilValue(State.StencilValue);
			Mesh->SetCustomDepthStencilWriteMask(State.WriteMask);
			Mesh->SetRenderCustomDepth(State.bRenderCustomDepth);
		}
	}
	SavedMeshStates.Reset();
}

