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
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LMTerrariumStory"

namespace
{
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
	if (IsValid(GrowLight)) GrowLight->GetLightComponent()->SetVisibility(false);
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
		ShowLine(LOCTEXT("Arrival", "가이드  |  경비는 왜 우리를 공격했을까요? 이 방의 관측 기록에 당시 상황이 남아 있어요."));
		ShowLine(LOCTEXT("CoolFirst", "필터에서 물이 새서 기록 장치가 꺼졌어요. 수조 옆 밸브로 식힐 물을 다시 보내세요."), true);
	}
}

// 수조에 물이 돌아온 순간 앞선 정비 흔적에 맥락을 부여한다.
void ALMTerrariumStory::RestoreCirculation()
{
	bEntered = true;
	Pump->FadeOut(1.f, 0.f);
	ShowLine(LOCTEXT("ScanGoal", "물이 다시 돌아 잎 검사대가 켜졌어요. E로 잎맥을 이어, 정비대의 잎과 같은 시료를 찾으세요."), true);
	ShowLine(LOCTEXT("Service", "정비 AI  |  큰 재배대의 물은 잠갔어요. 그래도 유리 안쪽으로 가는 물길 하나는 남겨 뒀어요."));
}

// 잎맥을 대조하면 봉인된 표본을 전시 위치까지 올린다.
void ALMTerrariumStory::PresentSample()
{
	if (bPresented) return;
	bPresented = true;
	ShowCapsule(Capsule, true);
	Slide(Capsule, DisplayPosition, 1.6f);
	SetArchivePage(1);

	ShowLine(LOCTEXT("Specimen", "잎맥이 일치해 B-07 시료가 올라왔어요. 관측창을 열어 어떤 식물인지 확인하세요. 점검 콘솔에서 E."), true);
}

// 경비에게 공격받은 경험과 대비되는 인증 결과를 먼저 제시한다.
void ALMTerrariumStory::Certify()
{
	ShowLine(LOCTEXT("Credential", "가이드  |  콘솔은 우리를 정비 로봇으로 알아보네요. 경비 기록을 열면 왜 판정이 달랐는지 알 수 있어요."));
	ShowLine(LOCTEXT("CheckPlates", "바닥 스위치로 물길과 기록 연결을 점검하면 창이 열려요. 불빛을 보고, 꺼진 뒤 같은 순서로 밟으세요."), true);
}

void ALMTerrariumStory::RetryPlates()
{
	ShowLine(LOCTEXT("RetryOrder", "스위치 순서가 달라 창이 닫혀 있어요. 콘솔에서 E로 순서를 다시 보고 밟으세요. 물은 계속 돌고 있어요."), true);
}

// 기존 차광판이 올라가는 동안 조명을 켜고 수면의 소리를 들려준다.
void ALMTerrariumStory::StartReveal()
{
	for (ALight* Lamp : ObservationLights)
		if (IsValid(Lamp)) Lamp->GetLightComponent()->SetVisibility(true);
	if (Water->Sound) Water->FadeIn(1.4f);
	if (Speech.IsValid()) Speech->SetText(FText());
	if (Goal.IsValid()) Goal->SetText(FText());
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
	if (RevealReading->Lines.IsValidIndex(ReadingIndex))
	{
		const FLMLoreLine& Line = RevealReading->Lines[ReadingIndex++];
		ShowLine(FText::Format(LOCTEXT("Caption", "{0}  |  {1}"), Line.Sender, Line.Message));
		GetWorldTimerManager().SetTimer(ReadingTimer, this, &ThisClass::AdvanceReading, 7.f, false);
		return;
	}
	bRecovery = true;
	ShowLine(LOCTEXT("Recovery", "기록 2 확보 · 기록 모니터에서 연구소의 약속과 당시 경비의 판정을 다시 읽을 수 있어요."));
}

// 기록 1·3은 창 생성과 입력 전환에 성공한 공용 Lore 경로에서만 부여한다.
void ALMTerrariumStory::OnRecordOpened(bool bIssueLog)
{
	bool& bCollected = bIssueLog ? bMaintenance : bGrowthRecord;
	if (bCollected || (!bIssueLog && SampleStage != ESampleStage::Grown)) return;
	bCollected = true;
	ShowLine(bIssueLog ? LOCTEXT("ReadIssue", "기록 1 확보 · 정비대에 남은 잎의 표시는 B-07이에요.")
		: LOCTEXT("ReadSprout", "기록 3 확보 · 유리 안에서 B-07의 새잎을 확인했어요."), true);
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
			ShowLine(LOCTEXT("NeedCutting", "재배 캡슐  |  이 안에서 가지를 다시 키울 수 있어요. 관측창이 열리면 잎 검사대 옆 보관함에서 B-07을 받으세요."), true);
			break;
		case ESampleStage::Carried:
			if (!IsValid(PlantedSprout)) return EResult::Rejected;
			SampleStage = ESampleStage::Growing;
			GrowthProgress = 0.f;
			PlantedSprout->SetActorScale3D(GrownScale * 0.06f);
			PlantedSprout->SetActorHiddenInGame(false);
			if (IsValid(GrowLight)) GrowLight->GetLightComponent()->SetVisibility(true);
			SetActorTickEnabled(true);
			ShowLine(LOCTEXT("Planted", "B-07 가지를 유리 캡슐 안에 심었어요. 기록에 적힌 대로 빛과 물을 주었어요."), true);
			break;
		case ESampleStage::Growing:
			ShowLine(LOCTEXT("WatchSprout", "재배 캡슐 안을 보세요. 가지 끝에서 잎이 펼쳐지고 있어요."), true);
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
		ShowLine(LOCTEXT("TakeToGrower", "B-07 가지를 받았어요. 다시 자랄 수 있는지 확인하려면 유리 재배 캡슐 옆에서 E로 심으세요."), true);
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
		ShowLine(LOCTEXT("NewLeaves", "유리 안의 가지에서 새잎이 났어요. 캡슐 옆에서 E로 관찰 기록을 열어 무엇을 되살렸는지 확인하세요."), true);
	}
}

// 넓이가 작은 화면에서도 비율을 맞추며 로어 UI보다 아래에 입력을 받지 않는 자막을 둔다.
void ALMTerrariumStory::ShowLine(const FText& Message, bool bGoal)
{
	UGameViewportClient* View = GetWorld()->GetGameViewport();
	if (!View) return;
	if (!Captions.IsValid())
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 23);
		Captions = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(28,0,28,86)
			[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			 [SNew(SBox).WidthOverride(910)
			  [SNew(SVerticalBox)
			   + SVerticalBox::Slot().AutoHeight()[SAssignNew(Goal, STextBlock).Font(Font).WrapTextAt(910).Justification(ETextJustify::Center).ColorAndOpacity(FLinearColor(.62f,1.f,.84f)).ShadowOffset(FVector2D(2,2)).ShadowColorAndOpacity(FLinearColor::Black)]
			   + SVerticalBox::Slot().AutoHeight()[SAssignNew(Speech, STextBlock).Font(Font).WrapTextAt(910).Justification(ETextJustify::Center).ColorAndOpacity(FLinearColor::White).ShadowOffset(FVector2D(2,2)).ShadowColorAndOpacity(FLinearColor::Black)]]]];
		View->AddViewportWidgetContent(Captions.ToSharedRef(), 0);
	}
	const TSharedPtr<STextBlock> Line = bGoal ? Goal : Speech;
	Line->SetText(Message);
	GetWorldTimerManager().SetTimer(bGoal ? GoalTimer : SpeechTimer, FTimerDelegate::CreateWeakLambda(this, [Line] { Line->SetText(FText()); }), 7.f, false);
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
	GetWorldTimerManager().ClearAllTimersForObject(this);
	if (Captions.IsValid())
		if (UGameViewportClient* View = GetWorld()->GetGameViewport())
			View->RemoveViewportWidgetContent(Captions.ToSharedRef());
	Captions.Reset();
	Speech.Reset();
	Goal.Reset();
	Super::EndPlay(EndPlayReason);
}

#undef LOCTEXT_NAMESPACE
