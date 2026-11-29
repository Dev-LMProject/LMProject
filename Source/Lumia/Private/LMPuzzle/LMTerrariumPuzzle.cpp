#include "LMPuzzle/LMTerrariumPuzzle.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "LMPuzzle/LMLeafScanner.h"
#include "LMPuzzle/LMTerrariumStory.h"
#include "Materials/MaterialInterface.h"
#include "LMComponent/LMInteractionComponent.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "TimerManager.h"

// 감지 크기와 콘솔 외형은 방의 자식 BP에서 맞춘다.
ALMTerrariumPuzzle::ALMTerrariumPuzzle()
{
	UseZone = CreateDefaultSubobject<UBoxComponent>(TEXT("UseZone"));
	SetRootComponent(UseZone);
	Interaction = CreateDefaultSubobject<ULMInteractionComponent>(TEXT("Interaction"));
	Interaction->InteractionName = NSLOCTEXT("LMTerrarium", "CheckConsole", "점검 콘솔 사용");
}

// 잘못 연결된 장치는 닫아 두고 두 밸브가 준비된 경우에만 조작을 연다.
void ALMTerrariumPuzzle::BeginPlay()
{
	Super::BeginPlay();
	Interaction->SetInteractionTags({});
	Interaction->SetDetectionCollision(UseZone);
	ShowPanel(ELMTerrariumPanel::BrokenFilter);
	if (IsValid(LeafScanner))
		LeafScanner->OnSpecimenVerified.AddUObject(this, &ALMTerrariumPuzzle::EnableConsole);

	// 두 장치가 모두 유효할 때만 E 입력을 열어 일부만 작동하는 배치를 피한다.
	for (AActor* Valve : {FilterValve.Get(), ReturnValve.Get()})
	{
		if (!IsValid(Valve) || Valve == this || FilterValve == ReturnValve || Valve->GetLevel() != GetLevel() || !Valve->Implements<ULMInteractable>() || !Valve->FindComponentByClass<ULMInteractionComponent>())
		{
			UE_LOG(LogTemp, Warning, TEXT("%s: assign two distinct interactable valves from this level."), *GetPathName());
			return;
		}
	}

	for (AActor* Valve : {FilterValve.Get(), ReturnValve.Get()})
	{
		// 밸브 BP는 자신의 소유 콘솔로 요청을 전달한다.
		Valve->SetOwner(this);
		Valve->FindComponentByClass<ULMInteractionComponent>()->SetInteractionTags(FGameplayTagContainer(LMGameplayTags::Interaction_Actor_ActiveTarget));
	}

	// 방 인스턴스 안의 서로 다른 세 판만 같은 콘솔에 연결한다.
	bool bValidOrder = PlateOrder.Num() == 3;
	for (int32 Index = 0; bValidOrder && Index < PlateOrder.Num(); ++Index)
	{
		AActor* Plate = PlateOrder[Index];
		bValidOrder = IsValid(Plate) && Plate != this && Plate != FilterValve && Plate != ReturnValve && Plate->GetLevel() == GetLevel() && PlateOrder.Find(Plate) == Index;
	}
	if (!bValidOrder)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: assign three distinct pressure plates in playback order."), *GetPathName());
		PlateOrder.Reset();
		return;
	}
	for (AActor* Plate : PlateOrder)
		Plate->SetOwner(this);
}

// 마지막으로 선택한 배관 조합을 한 번 판정하고 정상 순환일 때만 조작 대상을 바꾼다.
bool ALMTerrariumPuzzle::TryTurnValve(AActor* Valve, bool& bTurned)
{
	if (!IsValid(FilterValve) || !IsValid(ReturnValve) || (bUseSpareFilter && bUseReturnPipe))
	{
		return false;
	}
	if (Valve != FilterValve && Valve != ReturnValve) return false;

	bool& bSelectedPath = Valve == FilterValve ? bUseSpareFilter : bUseReturnPipe;
	bSelectedPath = !bSelectedPath;
	bTurned = bSelectedPath;
	ChangeWater(Valve == FilterValve ? 0 : 1, bTurned);

	// 성공을 확정한 뒤 HUD 후보를 바꿔 재입력으로 순환이 끊기지 않게 한다.
	if (bUseSpareFilter && bUseReturnPipe)
	{
		for (AActor* LockedValve : {FilterValve.Get(), ReturnValve.Get()})
		{
			if (ULMInteractionComponent* ValveInput = LockedValve->FindComponentByClass<ULMInteractionComponent>())
				ValveInput->SetInteractionTags({});
		}
		ShowPanel(ELMTerrariumPanel::Ready);
		if (IsValid(Story)) Story->RestoreCirculation();
		if (IsValid(LeafScanner)) LeafScanner->StartScan();
		else EnableConsole();
	}
	else
	{
		ShowPanel(bUseSpareFilter ? ELMTerrariumPanel::NoReturnPressure : ELMTerrariumPanel::BrokenFilter);
	}
	return true;
}

// 표본 확인 뒤에만 콘솔의 E와 시료함 연출을 연다.
void ALMTerrariumPuzzle::EnableConsole()
{
	Interaction->SetInteractionTags(FGameplayTagContainer(LMGameplayTags::Interaction_Actor_ActiveTarget));
	if (IsValid(LeafScanner) && IsValid(Story)) Story->PresentSample();
}

// 재조작한 순간의 수위를 계산한 뒤 한 번만 머티리얼에 전달한다.
void ALMTerrariumPuzzle::ChangeWater(int32 WaterIndex, bool bFilling) const
{
	if (!ValveWater.IsValidIndex(WaterIndex) || !IsValid(ValveWater[WaterIndex])) return;
	UStaticMeshComponent* Water = ValveWater[WaterIndex]->GetStaticMeshComponent();
	const UMaterialInterface* Material = Water->GetMaterial(0);
	if (!Material) return;
	float Seconds = 3.5f;
	Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("FillSeconds")), Seconds);
	const float Now = GetWorld()->GetTimeSeconds();
	const auto& Data = Water->GetCustomPrimitiveData().Data;
	float Height = 0.f;
	if (Data.Num() >= 3)
	{
		const float Alpha = FMath::Clamp((Now - Data[0]) / FMath::Max(Seconds, .01f), 0.f, 1.f);
		Height = FMath::Lerp(Data[1], Data[2], Alpha * Alpha * (3.f - 2.f * Alpha));
	}
	Water->SetCustomPrimitiveDataVector3(0, FVector(Now, Height, bFilling ? 1.f : 0.f));
}

// 검사 전에는 맥을 다시 추적하고, 검사 후에는 E로 감압판 시범을 재생한다.
bool ALMTerrariumPuzzle::Interact_Implementation(AActor* Interactor)
{
	if (!bUseSpareFilter || !bUseReturnPipe) return false;
	if (PlatePhase == EPlatePhase::Done || PlatePhase == EPlatePhase::Showing) return false;
	if (IsValid(LeafScanner) && !LeafScanner->IsSolved()) return false;

	ShowPanel(ELMTerrariumPanel::Confirmed);
	if (IsValid(Story) && PlatePhase == EPlatePhase::Ready) Story->Certify();
	if (PlateOrder.IsEmpty())
	{
		// 감압판이 없는 기존 배치에서는 준비 확인까지만 제공한다.
		Interaction->SetIsBusy(false);
		return true;
	}
	PressedPlates.Reset();
	PlatePhase = EPlatePhase::Showing;
	LightStep = 0;
	PlayNextLight();
	return true;
}

// 각 판의 점등과 소등 사이에 간격을 두어 순서를 구분할 수 있게 한다.
void ALMTerrariumPuzzle::PlayNextLight()
{
	const int32 PlateIndex = LightStep / 2;
	const bool bOn = LightStep % 2 == 0;
	SetPlateLight(PlateOrder[PlateIndex], bOn);
	++LightStep;
	if (LightStep == PlateOrder.Num() * 2)
	{
		PlatePhase = EPlatePhase::Input;
		Interaction->SetIsBusy(false);
		return;
	}
	constexpr float LightSeconds = 0.75f;
	constexpr float GapSeconds = 0.3f;
	GetWorldTimerManager().SetTimer(LightTimer, this, &ALMTerrariumPuzzle::PlayNextLight, bOn ? LightSeconds : GapSeconds, false);
}

// 세 번을 모두 밟은 뒤에만 판정하여 중간에 정답을 드러내지 않는다.
void ALMTerrariumPuzzle::PressPlate(AActor* Plate)
{
	if (PlatePhase != EPlatePhase::Input || !PlateOrder.Contains(Plate)) return;
	PressedPlates.Add(Plate);
	if (PressedPlates.Num() < PlateOrder.Num()) return;

	if (PressedPlates == PlateOrder)
	{
		PlatePhase = EPlatePhase::Done;
		Interaction->SetInteractionTags({});
		ShowPanel(ELMTerrariumPanel::Complete);
		if (IsValid(Story)) Story->StartReveal();
	}
	else
	{
		// 밸브가 고정된 상태에서 바로 다시 밟거나 E로 순서를 다시 볼 수 있다.
		ShowPanel(IsValid(LeafScanner) ? ELMTerrariumPanel::Confirmed : ELMTerrariumPanel::Ready);
		if (IsValid(Story)) Story->RetryPlates();
	}
	PressedPlates.Reset();
}
