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
	for (AActor* Device : {PreparationRecord.Get(), ArchiveAccess.Get(), SampleAccess.Get(), ExitAccess.Get()})
		if (IsValid(Device)) Device->SetOwner(this);
	for (AActor* Record : {IssueRecord.Get(), PreparationRecord.Get()})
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
	UpdateExit();
}

// 기록 1·3은 창 생성과 입력 전환에 성공한 공용 Lore 경로에서만 부여한다.
void ALMTerrariumStory::OnRecordOpened(bool bIssueLog)
{
	bool& bCollected = bIssueLog ? bMaintenance : bPreparation;
	if (bCollected || (!bIssueLog && !bSampleTaken)) return;
	bCollected = true;
	UpdateExit();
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

// 시료 수령과 출구 안내는 여기서 끝내고 승인된 모니터와 준비실은 기존 Lore 창을 연다.
ELMInteractionRequestHandling ALMTerrariumStory::RequestArchiveAccess(AActor* Device)
{
	using EResult = ELMInteractionRequestHandling;
	if (!IsValid(Device) || Device->GetOwner() != this) return EResult::Rejected;
	if ((Device == ArchiveAccess || Device == SampleAccess) && !bRevealed)
		ShowLine(bPresented ? LOCTEXT("AwaitPlates", "아직 잠겨 있어요. 점검 콘솔에서 불빛 순서를 보고 발판을 밟으세요.")
			: LOCTEXT("Locked", "창이 열리면 사용할 수 있어요. 수조 옆 밸브를 돌리고 잎 검사대로 가세요."), true);
	else if (Device == PreparationRecord && !bSampleTaken)
		ShowLine(LOCTEXT("NeedSample", "준비실  |  잎 검사대 옆 보관함에서 식물 캡슐을 가져오세요."), true);
	else if (Device == PreparationRecord || Device == ArchiveAccess)
		return EResult::PassThrough;
	else if (Device == SampleAccess)
	{
		if (bSampleTaken) return EResult::Rejected;
		bSampleTaken = true;
		ShowCapsule(Capsule, false);
		if (ULMInteractionComponent* Input = Device->FindComponentByClass<ULMInteractionComponent>())
			Input->SetInteractionTags({});
		ShowLine(LOCTEXT("Taken", "식물 캡슐 B-07을 받았습니다. 준비실로 가져가서 검사기 앞에서 E를 누르세요."), true);
		UpdateExit();
	}
	else if (Device == ExitAccess)
		ShowLine(ExitGoal(), true);
	else
		return EResult::Rejected;
	return EResult::Accepted;
}

// 빠진 조건을 획득 장소와 함께 나열한다.
FText ALMTerrariumStory::ExitGoal() const
{
	if (bGateOpen) return LOCTEXT("Unlocked", "연구동 출구가 열렸어요. 문을 지나 바깥 마당으로 나가세요.");
	TArray<FText> Missing;
	if (!bMaintenance) Missing.Add(LOCTEXT("R1", "무기 정비대에서 기록 1 읽기"));
	if (!bRecovery) Missing.Add(LOCTEXT("R2", "창이 열린 뒤 안내 듣기 (기록 2)"));
	if (!bPreparation) Missing.Add(LOCTEXT("R3", "준비실 검사기에서 기록 3 읽기"));
	if (!bSampleTaken) Missing.Add(LOCTEXT("Sample", "잎 검사대 옆에서 캡슐 받기"));
	return FText::Format(LOCTEXT("Missing", "출구를 열려면  |  {0}"), FText::Join(LOCTEXT("Separator", "   /   "), Missing));
}

// 플레이어가 네 조건을 충족한 순간 충돌을 가진 실제 문을 올린다.
void ALMTerrariumStory::UpdateExit()
{
	if (bGateOpen || !bMaintenance || !bRecovery || !bPreparation || !bSampleTaken || !IsValid(ExitDoor)) return;
	bGateOpen = true;
	Slide(ExitDoor, ExitDoor->GetRootComponent()->GetRelativeLocation() + FVector(0,0,325), 2.f);
	ShowLine(ExitGoal(), true);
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
	for (AActor* Record : {IssueRecord.Get(), PreparationRecord.Get()})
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
