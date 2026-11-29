#include "LMPuzzle/LMTerrariumStory.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/LightComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/WidgetSwitcher.h"
#include "Blueprint/UserWidget.h"
#include "LMComponent/LMInteractionComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Light.h"
#include "GameFramework/Pawn.h"
#include "Kismet/KismetSystemLibrary.h"
#include "LMUI/LMLoreData.h"
#include "TimerManager.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LMTerrariumStory"

namespace
{
	constexpr float CaptionSeconds = 6.f;
	// 개별 액터로 편집하는 캡슐과 내용물을 함께 표시한다.
	void ShowCapsule(AActor* Actor, bool bVisible)
	{
		if (!IsValid(Actor)) return;
		TArray<AActor*> Parts;
		Actor->GetAttachedActors(Parts, true, true);
		Parts.Add(Actor);
		for (AActor* Part : Parts)
			Part->SetActorHiddenInGame(!bVisible);
	}

	// 이동할 때만 잠시 보간하고 정지 상태에서는 틱을 사용하지 않는다.
	void Slide(AActor* Actor, FVector Destination, float Seconds)
	{
		if (!IsValid(Actor)) return;
		USceneComponent* Root = Actor->GetRootComponent();
		FLatentActionInfo Motion;
		Motion.CallbackTarget = Actor;
		Motion.UUID = 1;
		UKismetSystemLibrary::MoveComponentTo(Root, Destination, Root->GetRelativeRotation(), true, true, Seconds, false, EMoveComponentAction::Move, Motion);
	}
}

// 입구와 두 현장음의 위치는 방 배치를 따라간다.
ALMTerrariumStory::ALMTerrariumStory()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Entrance = CreateDefaultSubobject<UBoxComponent>(TEXT("Entrance"));
	SetRootComponent(Entrance);
	Entrance->SetBoxExtent(FVector(280,115,145));
	Entrance->SetCollisionProfileName(TEXT("Trigger"));
	Pump = CreateDefaultSubobject<UAudioComponent>(TEXT("Pump"));
	Pump->SetupAttachment(Entrance);
	Pump->bAutoActivate = false;
	Water = CreateDefaultSubobject<UAudioComponent>(TEXT("Water"));
	Water->SetupAttachment(Entrance);
	Water->bAutoActivate = false;
}

// 보존 중인 표본은 준비 위치에 두고 관측 계통만 정지시킨다.
void ALMTerrariumStory::BeginPlay()
{
	Super::BeginPlay();
	// 설비 세 곳만 이 방에 E 요청을 전달한다. 정비 일지는 언제든 읽을 수 있다.
	for (AActor* Device : {PlantingAccess.Get(), ArchiveAccess.Get(), SampleAccess.Get()})
		if (IsValid(Device)) Device->SetOwner(this);
	for (AActor* Record : {IssueRecord.Get(), PlantingAccess.Get()})
	{
		if (!IsValid(Record)) continue;
		if (ULMInteractionComponent* Reader = Record->FindComponentByClass<ULMInteractionComponent>())
			Reader->OnLoreOpened.AddUObject(this, &ThisClass::OnRecordOpened, Record == IssueRecord);
	}
	if (IsValid(Capsule))
	{
		USceneComponent* Root = Capsule->GetRootComponent();
		DisplayPosition = Root->GetRelativeLocation();
		Root->SetRelativeLocation(DisplayPosition - FVector(0,0,64));
		ShowCapsule(Capsule, false);
	}
	if (IsValid(PlantedSprout))
	{
		GrownScale = PlantedSprout->GetActorScale3D();
		PlantedSprout->SetActorHiddenInGame(true);
	}
	for (ALight* Lamp : ObservationLights)
		if (IsValid(Lamp)) Lamp->GetLightComponent()->SetVisibility(false);
	Entrance->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::EnterRoom);
	TArray<AActor*> Inside;
	Entrance->GetOverlappingActors(Inside, APawn::StaticClass());
	for (AActor* Other : Inside)
		EnterRoom(Entrance, Other, nullptr, 0, false, FHitResult());
}

// 방 입구를 지나는 실제 플레이어에게만 안내를 시작한다.
void ALMTerrariumStory::EnterRoom(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* Component, int32 BodyIndex, bool bSweep, const FHitResult& Hit)
{
	const APawn* Pawn = Cast<APawn>(Other);
	if (bEntered || !Pawn || !Pawn->IsPlayerControlled()) return;
	bEntered = true;
	if (!bPresented && !bRevealed)
	{
		if (Pump->Sound) Pump->Play();
		ShowLine(LOCTEXT("Arrival", "가이드: 정비대에서 본 잎은 어디서 왔을까요? 필터가 새서 잎 검사대가 꺼졌어요. 수조 옆 밸브로 물길을 돌려 보세요."));
	}
}

// 수조에 물이 돌아온 순간 앞선 정비 흔적에 맥락을 부여한다.
void ALMTerrariumStory::RestoreCirculation()
{
	bEntered = true;
	Pump->FadeOut(1.f, 0.f);
	ShowLine(LOCTEXT("ScanGoal", "물이 돌아 검사대가 켜졌어요. 검사대에서 잎맥을 이어 정비대에 남은 잎과 같은 식물을 찾으세요."), true);
}

// 잎맥을 대조하면 봉인된 표본을 전시 위치까지 올린다.
void ALMTerrariumStory::PresentSample()
{
	if (bPresented) return;
	bPresented = true;
	ShowCapsule(Capsule, true);
	Slide(Capsule, DisplayPosition, 1.6f);
	SetArchivePage(1);

	ShowLine(LOCTEXT("Specimen", "두 잎의 모양이 같아요. 보관함에는 이 식물의 보존 번호 B-07이 적혀 있어요. 창 옆 콘솔로 가세요."), true);
}

// 경비에게 공격받은 경험과 대비되는 인증 결과를 먼저 제시한다.
void ALMTerrariumStory::Certify()
{
	ShowLine(LOCTEXT("CheckPlates", "콘솔에서 정비 권한을 확인했어요. 창을 열기 전에 세 장치를 점검해야 해요. 불이 켜진 순서대로 발판을 밟으세요."), true);
}

void ALMTerrariumStory::RetryPlates()
{
	ShowLine(LOCTEXT("RetryOrder", "순서가 달랐어요. 콘솔에서 불빛을 다시 보고 같은 순서로 밟으세요."), true);
}

// 기존 차광판이 올라가는 동안 조명을 켜고 수면의 소리를 들려준다.
void ALMTerrariumStory::StartReveal()
{
	for (ALight* Lamp : ObservationLights)
		if (IsValid(Lamp)) Lamp->GetLightComponent()->SetVisibility(true);
	if (Water->Sound) Water->FadeIn(1.4f);
	if (Speech.IsValid()) Speech->SetText(FText());
	GetWorldTimerManager().SetTimer(ReadingTimer, this, &ThisClass::AdvanceReading, ShutterSeconds, false);
}

// 공개 완료와 시료함 해제를 먼저 처리해 수령 순서와 무관하게 세 안내를 마친다.
void ALMTerrariumStory::AdvanceReading()
{
	if (!bRevealed)
	{
		bRevealed = true;
		SetArchivePage(2);

		GetWorldTimerManager().SetTimer(ReadingTimer, this, &ThisClass::AdvanceReading, 1.7f, false);
		return;
	}
	if (bRecovery || !IsValid(RevealReading) || RevealReading->Lines.IsEmpty()) return;
	if (bShowingReading) ++ReadingIndex;
	bShowingReading = false;
	if (RevealReading->Lines.IsValidIndex(ReadingIndex))
	{
		const FLMLoreLine& Line = RevealReading->Lines[ReadingIndex];
		bShowingReading = true;
		ShowLine(FText::Format(LOCTEXT("Caption", "{0}: {1}"), Line.Sender, Line.Message));
		GetWorldTimerManager().SetTimer(ReadingTimer, this, &ThisClass::AdvanceReading, CaptionSeconds, false);
		return;
	}
	bRecovery = true;
	if (SampleStage == ESampleStage::Sealed)
		ShowLine(LOCTEXT("Recovery", "보관함에서 가지를 받아 유리 재배 캡슐에 심어 보세요. 보존 기록은 옆 모니터에서 다시 읽을 수 있어요."), true);
}

// 기록 1·3은 창 생성과 입력 전환에 성공한 공용 Lore 경로에서만 부여한다.
void ALMTerrariumStory::OnRecordOpened(bool bIssueLog)
{
	bool& bCollected = bIssueLog ? bMaintenance : bGrowthRecord;
	if (bCollected || (!bIssueLog && SampleStage != ESampleStage::Grown)) return;
	bCollected = true;
}

// 세계 화면의 레이아웃과 문안은 모니터에 배치된 위젯의 페이지로 편집한다.
void ALMTerrariumStory::SetArchivePage(int32 Page) const
{
	if (!IsValid(ArchiveAccess)) return;
	UWidgetComponent* Screen = ArchiveAccess->FindComponentByClass<UWidgetComponent>();
	UUserWidget* View = Screen ? Screen->GetUserWidgetObject() : nullptr;
	if (UWidgetSwitcher* Pages = View ? Cast<UWidgetSwitcher>(View->GetRootWidget()) : nullptr)
	{
		Pages->SetActiveWidgetIndex(Page);
		Screen->RequestRedraw();
	}
}

// 기존 E 요청으로 시료 수령, 캡슐 안에서의 재배, 관찰 기록 열람을 처리한다.
ELMInteractionRequestHandling ALMTerrariumStory::RequestArchiveAccess(AActor* Device)
{
	using EResult = ELMInteractionRequestHandling;
	if (!IsValid(Device) || Device->GetOwner() != this) return EResult::Rejected;
	if ((Device == ArchiveAccess || Device == SampleAccess) && !bRevealed)
		ShowLine(bPresented ? LOCTEXT("AwaitPlates", "B-07을 찾았어요. 보관함과 기록을 열려면 콘솔에서 순서를 보고 바닥 스위치를 밟으세요.")
			: LOCTEXT("Locked", "시료와 기록이 잠겨 있어요. 수조에서 물길을 복구한 뒤 잎 검사대에서 같은 잎을 찾으세요."), true);
	else if (Device == PlantingAccess)
	{
		switch (SampleStage)
		{
		case ESampleStage::Sealed:
			ShowLine(LOCTEXT("NeedCutting", "이 유리 캡슐은 가지를 심는 곳이에요. 창이 열리면 잎 검사대 옆 보관함에서 가지를 가져오세요."), true);
			break;
		case ESampleStage::Carried:
			if (!IsValid(PlantedSprout)) return EResult::Rejected;
			SampleStage = ESampleStage::Growing;
			GrowthProgress = 0.f;
			PlantedSprout->SetActorScale3D(GrownScale * 0.06f);
			PlantedSprout->SetActorHiddenInGame(false);
			SetActorTickEnabled(true);
			ShowLine(LOCTEXT("Planted", "창 너머 나무에서 잘라 둔 가지를 캡슐 안의 흙에 심었어요. 가지 끝을 보세요."), true);
			break;
		case ESampleStage::Growing:
			break;
		case ESampleStage::Grown:
			return EResult::PassThrough;
		}
	}
	else if (Device == ArchiveAccess)
		return EResult::PassThrough;
	else if (Device == SampleAccess)
	{
		if (SampleStage != ESampleStage::Sealed) return EResult::Rejected;
		SampleStage = ESampleStage::Carried;
		ShowCapsule(Capsule, false);
		if (ULMInteractionComponent* Input = Device->FindComponentByClass<ULMInteractionComponent>())
			Input->SetInteractionTags({});
		ShowLine(LOCTEXT("TakeToGrower", "보관함에서 B-07 나무의 가지를 꺼냈어요. 흙이 담긴 유리 재배 캡슐에서 E로 심으세요."), true);
	}
	else
		return EResult::Rejected;
	return EResult::Accepted;
}

// 바닥에 고정된 뿌리를 기준으로 키가 먼저 자라고 잎이 차츰 펼쳐진다.
void ALMTerrariumStory::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsValid(PlantedSprout))
	{
		SetActorTickEnabled(false);
		SampleStage = ESampleStage::Carried;
		return;
	}
	GrowthProgress = FMath::Min(GrowthProgress + DeltaSeconds / FMath::Max(0.1f, GrowthSeconds), 1.f);
	const float Height = FMath::SmoothStep(0.f, .85f, GrowthProgress);
	const float Spread = FMath::SmoothStep(.12f, 1.f, GrowthProgress);
	PlantedSprout->SetActorScale3D(GrownScale * FVector(.06f + .94f * Spread, .06f + .94f * Spread, .06f + .94f * Height));
	if (GrowthProgress >= 1.f)
	{
		SetActorTickEnabled(false);
		SampleStage = ESampleStage::Grown;
		ShowLine(LOCTEXT("NewLeaves", "심은 가지에서 새잎이 났어요. 이 나무를 한 그루 더 키울 수 있겠어요. E로 관찰 기록을 읽으세요."), true);
	}
}

// 넓이가 작은 화면에서도 비율을 맞추며 로어 UI보다 아래에 입력을 받지 않는 자막을 둔다.
void ALMTerrariumStory::ShowLine(const FText& Message, bool bGoal)
{
	UGameViewportClient* View = GetWorld()->GetGameViewport();
	if (!View) return;
	if (bGoal && bRevealed && !bRecovery)
	{
		// 시료를 먼저 받아도 행동 안내 뒤에 아직 다 읽지 못한 문장을 다시 보여 준다.
		bShowingReading = false;
		GetWorldTimerManager().SetTimer(ReadingTimer, this, &ThisClass::AdvanceReading, CaptionSeconds, false);
	}
	if (!Captions.IsValid())
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 23);
		Captions = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(28,0,28,86)
			[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			 [SNew(SBox).WidthOverride(910)
			  [SAssignNew(Speech, STextBlock).Font(Font).WrapTextAt(910).Justification(ETextJustify::Center)
			   .ShadowOffset(FVector2D(2,2)).ShadowColorAndOpacity(FLinearColor::Black)]]];
		View->AddViewportWidgetContent(Captions.ToSharedRef(), 0);
	}
	Speech->SetColorAndOpacity(bGoal ? FLinearColor(.62f,1.f,.84f) : FLinearColor::White);
	Speech->SetText(Message);
	GetWorldTimerManager().SetTimer(SpeechTimer, FTimerDelegate::CreateWeakLambda(this, [this] { Speech->SetText(FText()); }), CaptionSeconds, false);
}

// 레벨 밖에 자막이 남지 않게 뷰포트 연결과 지연 안내를 해제한다.
void ALMTerrariumStory::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (AActor* Record : {IssueRecord.Get(), PlantingAccess.Get()})
	{
		if (!IsValid(Record)) continue;
		if (ULMInteractionComponent* Reader = Record->FindComponentByClass<ULMInteractionComponent>())
			Reader->OnLoreOpened.RemoveAll(this);
	}
	GetWorldTimerManager().ClearTimer(SpeechTimer);
	GetWorldTimerManager().ClearAllTimersForObject(this);
	if (Captions.IsValid())
		if (UGameViewportClient* View = GetWorld()->GetGameViewport())
			View->RemoveViewportWidgetContent(Captions.ToSharedRef());
	Captions.Reset();
	Speech.Reset();
	Super::EndPlay(EndPlayReason);
}

#undef LOCTEXT_NAMESPACE
