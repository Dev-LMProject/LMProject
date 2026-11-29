#include "LMPuzzle/LMLeafScanner.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "LMComponent/LMInteractionComponent.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "TimerManager.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/Pawn.h"
#include "LMPlayer/LMPlayerController.h"
#include "LMPuzzle/LMLeafLinkView.h"
#include "LMQTE/LMQTEComponent.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"

// 검사대의 어느 쪽에서든 같은 E 상호작용을 제공한다.
ALMLeafScanner::ALMLeafScanner()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Stand")));
	UseZone = CreateDefaultSubobject<UBoxComponent>(TEXT("UseZone"));
	UseZone->SetupAttachment(RootComponent);
	UseZone->SetRelativeLocation(FVector(110, 0, 90));
	UseZone->SetBoxExtent(FVector(105, 195, 115));
	Interaction = CreateDefaultSubobject<ULMInteractionComponent>(TEXT("Interaction"));
	Interaction->InteractionName = NSLOCTEXT("LMTerrarium", "OpenLeafView", "잎 검사대 열기");
}

// BP에서 표시한 채널과 단자를 각 검사대 내부에서 한 번만 수집한다.
void ALMLeafScanner::BeginPlay()
{
	Super::BeginPlay();
	Interaction->SetDetectionCollision(UseZone);
	Interaction->SetInteractionTags({});
	TArray<UStaticMeshComponent*> Meshes;
	GetComponents(Meshes);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (Mesh->ComponentHasTag(TEXT("Vein"))) Veins.Add(Mesh);
		if (Mesh->ComponentHasTag(TEXT("Tip"))) Tips.Add(Mesh);
	}
	Inlet = FindComponentByTag<USceneComponent>(TEXT("Inlet"));
	Link = FindComponentByTag<UStaticMeshComponent>(TEXT("JoinedBranch"));
	Readout = FindComponentByTag<UTextRenderComponent>(TEXT("Readout"));
	if (Link) Link->SetVisibility(false);
}

// 정상 순환이 잡히면 끊긴 표본을 먼저 보여 준다.
void ALMLeafScanner::StartScan()
{
	if (bReady) return;
	if (!Link || !Inlet || !Readout || Tips.Num() != 3 || Veins.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: missing leaf link, channels or terminals."), *GetPathName());
		return;
	}
	bReady = true;
	Interaction->SetInteractionTags(FGameplayTagContainer(LMGameplayTags::Interaction_Actor_ActiveTarget));
	SendPulse();
}

// 기존 E로 내 캐릭터의 검사 화면 하나만 열고, 화면에서만 마우스를 받는다.
bool ALMLeafScanner::Interact_Implementation(AActor* Interactor)
{
	const APawn* Body = Cast<APawn>(Interactor);
	ALMPlayerController* Player = Body ? Cast<ALMPlayerController>(Body->GetController()) : nullptr;
	if (!bReady || bSolved || Screen || !Link || Link->IsVisible() || !Player || !Player->CanStartQTE()) return false;
	if (Player->GetQTEComponent() && Player->GetQTEComponent()->HasActiveQTE()) return false;
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (!Viewport || !Player->SetPause(true)) return false;
	Viewer = Player;
	bPreviousCursor = Player->bShowMouseCursor;
	Player->FlushPressedKeys();

	// 도면은 이 방의 BP에서 읽고, 해상도에 맞춰 표시와 포인터 좌표를 함께 확대한다.
	const TArray<UActorComponent*> Outline = GetComponentsByTag(UStaticMeshComponent::StaticClass(), TEXT("LeafOutline"));
	auto Board = SNew(SLMLeafLinkView, GetActorTransform(), Veins, Link, Outline)
		.OnJoined(FSimpleDelegate::CreateUObject(this, &ALMLeafScanner::JoinBranch))
		.OnClosed(FSimpleDelegate::CreateUObject(this, &ALMLeafScanner::CloseView));
	Screen = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0, 0, 0, .78f)).Padding(10)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(640).HeightOverride(450)[Board]]
		];
	Viewport->AddViewportWidgetContent(Screen.ToSharedRef(), 20);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Board);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Player->bShowMouseCursor = true;
	Player->SetInputMode(Mode);
	return true;
}

// 이 검사대가 소유한 일시정지와 커서만 되돌린다.
void ALMLeafScanner::CloseView()
{
	if (!Screen) return;
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
		Viewport->RemoveViewportWidgetContent(Screen.ToSharedRef());
	Screen.Reset();
	if (ALMPlayerController* Player = Viewer.Get())
	{
		Player->SetInputMode(FInputModeGameOnly());
		Player->bShowMouseCursor = bPreviousCursor;
		Player->SetPause(false);
	}
	Viewer.Reset();
	Interaction->SetIsBusy(false);
}

// 가지를 잇는 순간 도면을 닫고 월드의 동일한 연결부로 빛을 흘린다.
void ALMLeafScanner::JoinBranch()
{
	if (!Screen || bSolved) return;
	CloseView();
	GetWorldTimerManager().ClearTimer(PulseTimer);
	Link->SetVisibility(true);
	SendPulse();
}

// 맵을 떠나면 열린 검사 화면도 함께 제거한다.
void ALMLeafScanner::EndPlay(const EEndPlayReason::Type Reason)
{
	CloseView();
	Super::EndPlay(Reason);
}

// 실제 메시 양끝이 맞닿은 곳만 통과한다. 같은 도달 시간이 판정과 빛의 진행을 함께 결정한다.
void ALMLeafScanner::SendPulse()
{
	if (!bReady || bSolved || GetWorldTimerManager().IsTimerActive(PulseTimer)) return;
	struct FChannel { UStaticMeshComponent* Mesh; FVector From; FVector To; float Seconds; float Arrival; };
	TArray<FChannel, TInlineAllocator<32>> Channels;
	const FTransform Stand = GetActorTransform();
	const FVector Source = Stand.InverseTransformPosition(Inlet->GetComponentLocation());
	constexpr double SnapDistance = 4.;
	auto AddChannel = [&](UStaticMeshComponent* Mesh)
	{
		const FTransform Local = Mesh->GetComponentTransform().GetRelativeTransform(Stand);
		const FVector From = Local.TransformPosition(FVector(0, 0, -50));
		const FVector To = Local.TransformPosition(FVector(0, 0, 50));
		Channels.Add({Mesh, From, To, float(FVector::Distance(From, To)) / FMath::Max(PulseSpeed, 1.f), From.Equals(Source, SnapDistance) ? 0.f : BIG_NUMBER});
	};
	for (UStaticMeshComponent* Vein : Veins) AddChannel(Vein);
	if (Link->IsVisible()) AddChannel(Link);
	// 나뉜 가지와 다시 만나는 가지에도 가장 먼저 도달하는 펄스를 선택한다.
	for (int32 Pass = 0; Pass < Channels.Num(); ++Pass)
	{
		bool bChanged = false;
		for (const FChannel& Up : Channels)
		{
			if (Up.Arrival == BIG_NUMBER) continue;
			for (FChannel& Down : Channels)
			{
				const float Next = Up.Arrival + Up.Seconds;
				if (Next < Down.Arrival && Up.To.Equals(Down.From, SnapDistance))
				{
					Down.Arrival = Next;
					bChanged = true;
				}
			}
		}
		if (!bChanged) break;
	}
	const float Now = FMath::Max(GetWorld()->GetTimeSeconds(), .001f);
	float Last = .1f;
	for (const FChannel& Channel : Channels)
	{
		const bool bLit = Channel.Arrival != BIG_NUMBER;
		Channel.Mesh->SetCustomPrimitiveDataVector2(0, FVector2D(bLit ? Now + Channel.Arrival : 0.f, Channel.Seconds));
		if (bLit) Last = FMath::Max(Last, Channel.Arrival + Channel.Seconds);
	}
	LitTips = 0;
	for (UStaticMeshComponent* Tip : Tips)
	{
		const FVector Point = Stand.InverseTransformPosition(Tip->GetComponentLocation());
		float First = BIG_NUMBER;
		for (const FChannel& Channel : Channels)
			if (Channel.Arrival != BIG_NUMBER && Point.Equals(Channel.To, SnapDistance)) First = FMath::Min(First, Channel.Arrival + Channel.Seconds);
		const bool bLit = First != BIG_NUMBER;
		Tip->SetCustomPrimitiveDataVector2(0, FVector2D(bLit ? Now + First : 0.f, .12f));
		LitTips += bLit ? 1 : 0;
	}
	Readout->SetText(FText::FromString(TEXT("빛이 잎을 따라가는 중…")));
	GetWorldTimerManager().SetTimer(PulseTimer, this, &ALMLeafScanner::FinishPulse, Last + .2f, false);
}

// 세 단자에 모두 신호가 도착한 판정만 기동 콘솔에 남긴다.
void ALMLeafScanner::FinishPulse()
{
	bSolved = Link->IsVisible() && LitTips == Tips.Num();
	Readout->SetText(bSolved ? NSLOCTEXT("LMTerrarium", "SampleMatch", "B-07 시료 확인 · 점검 콘솔로")
		: FText::Format(NSLOCTEXT("LMTerrarium", "LeafGap", "잎끝 {0}/3 · E로 잎 연결"), FText::AsNumber(LitTips)));
	if (bSolved)
	{
		Interaction->SetInteractionTags({});
		OnSpecimenVerified.Broadcast();
	}
	else
		Link->SetVisibility(false);
}
