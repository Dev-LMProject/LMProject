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
#include "Kismet/GameplayStatics.h"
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
	// 조건이 있는 네 장치만 이 방에 E 요청을 전달한다. 일반 일지는 독립적으로 열 수 있다.
	for (AActor* Device : {PlantingAccess.Get(), ArchiveAccess.Get(), SampleAccess.Get(), ExitAccess.Get()})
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
		ShowLine(LOCTEXT("Arrival", "가이드  |  창은 닫혀 있는데, 안쪽에선 아직 물이 흐르네요. 수조 옆 밸브를 살펴보세요."));
	}
}

// 수조에 물이 돌아온 순간 앞선 정비 흔적에 맥락을 부여한다.
void ALMTerrariumStory::RestoreCirculation()
{
	bEntered = true;
	Pump->FadeOut(1.f, 0.f);
	ShowLine(LOCTEXT("ScanGoal", "잎 검사대 앞에서 E를 누르세요. 마우스로 끊어진 가지의 양 끝을 이으세요."), true);
	ShowLine(LOCTEXT("Service", "정비 AI  |  여기가 새기 시작할 때마다 필터를 갈았어요. 안쪽에 물이 끊기면 안 됐거든요."));
}

// 잎맥을 대조하면 봉인된 표본을 전시 위치까지 올린다.
void ALMTerrariumStory::PresentSample()
{
	if (bPresented) return;
	bPresented = true;
	ShowCapsule(Capsule, true);
	Slide(Capsule, DisplayPosition, 1.6f);
	SetArchivePage(1);

	ShowLine(LOCTEXT("Specimen", "잎 검사대  |  같은 잎을 찾았습니다. 옆 보관함에 캡슐이 올라왔습니다. 이제 점검 콘솔에서 E를 누르세요."), true);
}

// 경비에게 공격받은 경험과 대비되는 인증 결과를 먼저 제시한다.
void ALMTerrariumStory::Certify()
{
	ShowLine(LOCTEXT("Credential", "점검 콘솔  |  연구소를 도울 로봇으로 확인했습니다. 불이 다 꺼지면 켜졌던 순서대로 발판을 밟으세요."));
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
	if (!IsValid(RevealReading) || RevealReading->Lines.Num() != 4) return;
	if (RevealReading->Lines.IsValidIndex(ReadingIndex))
	{
		const FLMLoreLine& Line = RevealReading->Lines[ReadingIndex++];
		ShowLine(FText::Format(LOCTEXT("Caption", "{0}  |  {1}"), Line.Sender, Line.Message));
		GetWorldTimerManager().SetTimer(ReadingTimer, this, &ThisClass::AdvanceReading, 7.f, false);
		return;
	}
	bRecovery = true;
	ShowLine(LOCTEXT("Recovery", "기록 2를 얻었습니다. 식물을 다시 키울 방법은 기록 모니터에서 다시 읽을 수 있어요."));
	if (IsTravelReady()) ShowLine(ExitGoal(), true);
}

// 기록 1·3은 창 생성과 입력 전환에 성공한 공용 Lore 경로에서만 부여한다.
void ALMTerrariumStory::OnRecordOpened(bool bIssueLog)
{
	bool& bCollected = bIssueLog ? bMaintenance : bGrowthRecord;
	if (bCollected || (!bIssueLog && SampleStage != ESampleStage::Grown)) return;
	bCollected = true;
	if (IsTravelReady()) ShowLine(ExitGoal(), true);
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

// 기존 E 요청 하나로 캡슐 수령, 재배, 관찰 기록 열람, 이동을 순서대로 처리한다.
ELMInteractionRequestHandling ALMTerrariumStory::RequestArchiveAccess(AActor* Device)
{
	using EResult = ELMInteractionRequestHandling;
	if (!IsValid(Device) || Device->GetOwner() != this) return EResult::Rejected;
	if ((Device == ArchiveAccess || Device == SampleAccess) && !bRevealed)
		ShowLine(bPresented ? LOCTEXT("AwaitPlates", "아직 잠겨 있어요. 점검 콘솔에서 불빛 순서를 보고 발판을 밟으세요.")
			: LOCTEXT("Locked", "창이 열리면 사용할 수 있어요. 수조 옆 밸브를 돌리고 잎 검사대로 가세요."), true);
	else if (Device == PlantingAccess)
	{
		switch (SampleStage)
		{
		case ESampleStage::Sealed:
			ShowLine(LOCTEXT("NeedCutting", "재배대  |  창이 열리면 잎 검사대 옆 보관함에서 식물 캡슐을 가져오세요."), true);
			break;
		case ESampleStage::Carried:
			if (!IsValid(PlantedSprout)) return EResult::Rejected;
			SampleStage = ESampleStage::Growing;
			GrowthProgress = 0.f;
			PlantedSprout->SetActorScale3D(GrownScale * 0.06f);
			PlantedSprout->SetActorHiddenInGame(false);
			if (IsValid(GrowLight)) GrowLight->GetLightComponent()->SetVisibility(true);
			SetActorTickEnabled(true);
			ShowLine(LOCTEXT("Planted", "캡슐에서 꺼낸 어린 가지를 심었어요. 흙 위를 살펴보세요."), true);
			break;
		case ESampleStage::Growing:
			ShowLine(LOCTEXT("WatchSprout", "재배대  |  가지가 자라고 있어요."), true);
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
		ShowLine(LOCTEXT("TakeToGrower", "식물 캡슐 B-07을 받았어요. 이 방의 재배대에서 E를 눌러 가지를 심으세요."), true);
	}
	else if (Device == ExitAccess)
	{
		if (IsTravelReady() && !NextMap.IsNull())
			UGameplayStatics::OpenLevelBySoftObjectPtr(this, NextMap);
		else
			ShowLine(ExitGoal(), true);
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
		ShowLine(LOCTEXT("NewLeaves", "새잎이 났어요. 재배대에서 E를 눌러 관찰 기록을 읽으세요."), true);
	}
}

bool ALMTerrariumStory::IsTravelReady() const
{
	return bMaintenance && bRecovery && bGrowthRecord && SampleStage == ESampleStage::Grown;
}

// 남은 일과 다음 상호작용 장소를 안내한다.
FText ALMTerrariumStory::ExitGoal() const
{
	if (IsTravelReady())
		return NextMap.IsNull() ? LOCTEXT("NoDestination", "관찰과 기록을 마쳤어요. 이동 단말에 다음 목적지가 아직 등록되지 않았어요.")
			: LOCTEXT("TravelReady", "관찰과 기록을 마쳤어요. 벽의 이동 단말에서 E를 누르면 다음 구역으로 갑니다.");
	TArray<FText> Missing;
	if (!bMaintenance) Missing.Add(LOCTEXT("R1", "무기 정비대에서 기록 1 읽기"));
	if (!bRecovery) Missing.Add(LOCTEXT("R2", "창이 열린 뒤 안내 듣기 (기록 2)"));
	if (SampleStage == ESampleStage::Sealed) Missing.Add(LOCTEXT("Sample", "잎 검사대 옆에서 캡슐 받기"));
	if (SampleStage == ESampleStage::Carried) Missing.Add(LOCTEXT("PlantGoal", "재배대에 가지 심기"));
	if (SampleStage == ESampleStage::Growing) Missing.Add(LOCTEXT("GrowingGoal", "새잎이 자라는 모습 보기"));
	if (!bGrowthRecord && SampleStage == ESampleStage::Grown) Missing.Add(LOCTEXT("ReadGrowth", "재배대에서 관찰 기록 3 읽기"));
	return FText::Format(LOCTEXT("BeforeTravel", "다음 구역으로 가려면  |  {0}"), FText::Join(LOCTEXT("Separator", "   /   "), Missing));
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
