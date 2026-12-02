#include "LMPuzzle/LMTerrariumStory.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/LightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/WidgetSwitcher.h"
#include "Blueprint/UserWidget.h"
#include "LMComponent/LMInteractionComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Light.h"
#include "GameFramework/Pawn.h"
#include "Kismet/KismetSystemLibrary.h"
#include "LMUI/LMLoreData.h"
#include "Sound/SoundBase.h"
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
	// 자막 전자음은 거리와 무관하게 들리고 게임을 멈추면 자막과 함께 멈춘다.
	GuideVoice = CreateDefaultSubobject<UAudioComponent>(TEXT("GuideVoice"));
	GuideVoice->SetupAttachment(Entrance);
	GuideVoice->bAutoActivate = false;
	GuideVoice->bAllowSpatialization = false;
	GuideVoice->bIsUISound = false;
	GuideSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Sounds/LMUI/A_LM_TerrariumGuide.A_LM_TerrariumGuide")));
	// 배양음은 기존 설비와 같은 거리 감쇠를 사용하고 캡슐 투입 때만 켠다.
	CultureAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("CultureAudio"));
	CultureAudio->SetupAttachment(Entrance);
	CultureAudio->bAutoActivate = false;
	CultureAudio->bIsUISound = false;
	CultureAudio->bOverrideAttenuation = true;
	CultureAudio->AttenuationOverrides.AttenuationShapeExtents = FVector(300.f, 0.f, 0.f);
	CultureAudio->AttenuationOverrides.FalloffDistance = 1750.f;
	CultureSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Sounds/LMEnvironment/A_LM_CultureFill.A_LM_CultureFill")));
}

// 보존 중인 표본은 준비 위치에 두고 관측 계통만 정지시킨다.
void ALMTerrariumStory::BeginPlay()
{
	Super::BeginPlay();
	// 설비 세 곳만 이 방에 E 요청을 전달한다. 정비 일지는 언제든 읽을 수 있다.
	for (AActor* Device : {CultureAccess.Get(), ArchiveAccess.Get(), SampleAccess.Get()})
		if (IsValid(Device) && Device->GetLevel() == GetLevel()) Device->SetOwner(this);
	for (AActor* Record : {IssueRecord.Get(), CultureAccess.Get()})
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
    // 배양용 샘플의 표시 부품은 한 번만 수집하고 배양할 때만 갱신한다.
    if (IsValid(CultureSample) && CultureSample->GetLevel() == GetLevel())
    {
        ShowCapsule(CultureSample, false);
        TArray<UPrimitiveComponent*> Parts;
        CultureSample->GetComponents(Parts);
        for (UPrimitiveComponent* Part : Parts)
            if (Part->ComponentHasTag(TEXT("CultureSignal"))) CultureSignals.Add(Part);
    }
    if (IsValid(CultureAccess))
        CultureReadout = CultureAccess->FindComponentByTag<UTextRenderComponent>(TEXT("CultureReadout"));
    UpdateCulture();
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
		ShowLine(LOCTEXT("Arrival", "가이드: 이곳에는 유기체를 복원할 유전 정보가 보존되어 있습니다. DNA 검사대에서 손상된 연결을 복원하세요."));
	}
}

// 복원한 DNA 캡슐을 검사대 배출구에 한 번만 내보낸다.
void ALMTerrariumStory::PresentSample()
{
    if (bPresented) return;
    if (!IsValid(Capsule) || Capsule->GetLevel() != GetLevel())
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: assign the scanner DNA capsule from this level."), *GetPathName());
        return;
    }
    bPresented = true;
    ShowCapsule(Capsule, true);
    Slide(Capsule, DisplayPosition, 1.6f);
    SetArchivePage(1);
    ShowLine(LOCTEXT("DNAReleased", "B-07 유전 정보 복원 완료. 검사대 배출구에서 E로 DNA 샘플을 받으세요."), true);
}

// 경비에게 공격받은 경험과 대비되는 인증 결과를 먼저 제시한다.
void ALMTerrariumStory::Certify()
{
	ShowLine(LOCTEXT("CheckPlates", "지원 기체 인증이 확인되었습니다. 불빛 순서대로 감압판을 밟아 배양 전력을 복구하세요."), true);
}

// 오답 후에도 샘플을 보유한 채 감압판 입력을 다시 시도하게 한다.
void ALMTerrariumStory::RetryPlates()
{
	ShowLine(LOCTEXT("RetryOrder", "순서가 달랐어요. 콘솔에서 불빛을 다시 보고 같은 순서로 밟으세요."), true);
}

// 기존 차광판이 올라가는 동안 조명을 켜고 수면의 소리를 들려준다.
void ALMTerrariumStory::StartReveal()
{
	if (bPowerReady) return;
	bPowerReady = true;
	UpdateCulture();
	for (ALight* Lamp : ObservationLights)
		if (IsValid(Lamp)) Lamp->GetLightComponent()->SetVisibility(true);
	if (Water->Sound) Water->FadeIn(1.4f);
	ClearLine();
	// 감압판 성공 때 한 번 시작하고 문장이 바뀌어도 같은 반복 재생을 유지한다.
	if (IsValid(RevealReading) && !RevealReading->Lines.IsEmpty() && GuideSound.IsValid())
	{
		GuideVoice->SetSound(GuideSound.Get());
		GuideVoice->FadeIn(0.05f);
	}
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
	if (bRecovery || !IsValid(RevealReading) || RevealReading->Lines.IsEmpty())
	{
		GuideVoice->FadeOut(0.1f, 0.f);
		return;
	}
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
	GuideVoice->FadeOut(0.1f, 0.f);
	if (SampleStage == ESampleStage::Carried)
		ShowLine(LOCTEXT("CultureGoal", "배양 전력이 복구되었습니다. 배양 장치에 DNA 샘플을 넣으세요. 보존 기록은 옆 모니터에서 다시 읽을 수 있습니다."), true);
}

// 기록 1·3은 창 생성과 입력 전환에 성공한 공용 Lore 경로에서만 부여한다.
void ALMTerrariumStory::OnRecordOpened(bool bIssueLog)
{
	bool& bCollected = bIssueLog ? bMaintenance : bCultureRecord;
	if (bCollected || (!bIssueLog && SampleStage != ESampleStage::Stable)) return;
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

// 기존 E 경로에서 DNA 수령과 전력 조건을 확인하고 배양을 한 번 시작한다.
ELMInteractionRequestHandling ALMTerrariumStory::RequestArchiveAccess(AActor* Device)
{
    using EResult = ELMInteractionRequestHandling;
    if (!IsValid(Device) || Device->GetOwner() != this || Device->GetLevel() != GetLevel()) return EResult::Rejected;
    if (Device == SampleAccess)
    {
        if (!bPresented || SampleStage != ESampleStage::Sealed) return EResult::Rejected;
        SampleStage = ESampleStage::Carried;
        ShowCapsule(Capsule, false);
        if (ULMInteractionComponent* Input = Device->FindComponentByClass<ULMInteractionComponent>())
            Input->SetInteractionTags({});
        OnSampleTaken.Broadcast();
        ShowLine(LOCTEXT("CarryDNA", "B-07 DNA 샘플을 확보했습니다. 콘솔에서 불빛 순서를 확인하고 감압판으로 배양 전력을 복구하세요."), true);
        return EResult::Accepted;
    }
    if (Device == CultureAccess)
    {
        if (SampleStage == ESampleStage::Stable) return EResult::PassThrough;
        if (SampleStage == ESampleStage::Culturing) return EResult::Accepted;
        if (SampleStage == ESampleStage::Sealed)
            ShowLine(LOCTEXT("NeedDNA", "DNA 검사대에서 유전 정보를 복원하고 봉인 샘플을 먼저 받으세요."), true);
        else if (!bPowerReady)
            ShowLine(LOCTEXT("NeedCulturePower", "DNA 샘플은 확보했습니다. 콘솔의 불빛 순서대로 감압판을 밟아 배양 전력을 복구하세요."), true);
        else
        {
            // 배치 오류가 있을 때 샘플을 소비하거나 완료로 진행하지 않는다.
            if (!IsValid(CultureSample) || CultureSample->GetLevel() != GetLevel() || CultureSignals.IsEmpty())
            {
                UE_LOG(LogTemp, Warning, TEXT("%s: assign a DNA culture sample with CultureSignal components."), *GetPathName());
                return EResult::Rejected;
            }
            SampleStage = ESampleStage::Culturing;
            CultureProgress = 0.f;
            ShowCapsule(CultureSample, true);
            // 실제 투입이 승인된 순간에만 미리 준비된 배양음을 재생한다.
            if (USoundBase* ReadySound = CultureSound.Get())
            {
                CultureAudio->SetWorldLocation(CultureSample->GetActorLocation());
                CultureAudio->SetSound(ReadySound);
                CultureAudio->FadeIn(0.05f);
            }
            UpdateCulture();
            SetActorTickEnabled(true);
            ShowLine(LOCTEXT("CultureStarted", "DNA 샘플 투입 완료. 보존된 유전 정보를 바탕으로 유기체 배양을 시작합니다."), true);
        }
        return EResult::Accepted;
    }
    if (Device == ArchiveAccess)
    {
        if (bRevealed) return EResult::PassThrough;
        ShowLine(LOCTEXT("ArchivePower", "보존 기록은 전력이 복구되면 열립니다. DNA 샘플을 확보한 뒤 감압판 점검을 마치세요."), true);
        return EResult::Accepted;
    }
    return EResult::Rejected;
}

// 배양 중에만 진행도를 올리고 안정 상태에 도달하면 갱신을 멈춘다.
void ALMTerrariumStory::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (SampleStage != ESampleStage::Culturing) return;
    if (!IsValid(CultureSample))
    {
        SetActorTickEnabled(false);
        SampleStage = ESampleStage::Carried;
        CultureAudio->FadeOut(0.1f, 0.f);
        return;
    }
    CultureProgress = FMath::Clamp(CultureProgress + DeltaSeconds / FMath::Max(0.1f, CultureSeconds), 0.f, 1.f);
    if (CultureProgress >= 1.f)
    {
        SetActorTickEnabled(false);
        SampleStage = ESampleStage::Stable;
        // 음원 길이가 아니라 실제 100% 완료 판정에 맞춰 배양음을 끝낸다.
        CultureAudio->FadeOut(0.1f, 0.f);
        ShowLine(LOCTEXT("CultureStable", "배양 안정. 유기체 복원의 가능성을 확인했습니다. E로 복원 기록을 확보하세요."), true);
    }
    UpdateCulture();
}

// 식물 확대 대신 챔버의 신호 밝기와 진행 표시를 함께 바꾼다.
void ALMTerrariumStory::UpdateCulture()
{
    for (UPrimitiveComponent* Part : CultureSignals)
        if (IsValid(Part)) Part->SetCustomPrimitiveDataFloat(0, CultureProgress);
    if (!IsValid(CultureReadout)) return;
    if (SampleStage == ESampleStage::Stable)
        CultureReadout->SetText(LOCTEXT("CultureDone", "배양 안정 / E 복원 기록"));
    else if (SampleStage == ESampleStage::Culturing)
        CultureReadout->SetText(FText::Format(LOCTEXT("CultureProgress", "DNA 배양 중  {0}%"), FText::AsNumber(FMath::FloorToInt(CultureProgress * 100.f))));
    else
        CultureReadout->SetText(bPowerReady ? LOCTEXT("CultureReady", "전력 정상 / E DNA 샘플 투입") : LOCTEXT("CultureNoPower", "배양 전력 대기"));
}

// 가이드와 연출 대사를 화면 상단 중앙에 같은 형식으로 표시하며 작은 화면에서는 축소한다.
void ALMTerrariumStory::ShowLine(const FText& Message, bool bGoal)
{
	ClearLine();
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
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(28,86,28,0)
			[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			 [SNew(SBox).WidthOverride(910)
			  [SAssignNew(Speech, STextBlock).Font(Font).WrapTextAt(910).Justification(ETextJustify::Center)
			   .ShadowOffset(FVector2D(2,2)).ShadowColorAndOpacity(FLinearColor::Black)]]];
		View->AddViewportWidgetContent(Captions.ToSharedRef(), 0);
	}
	Speech->SetColorAndOpacity(bGoal ? FLinearColor(.50f,.90f,1.f) : FLinearColor::White);
	Speech->SetText(Message);
	GetWorldTimerManager().SetTimer(SpeechTimer, this, &ThisClass::ClearLine, CaptionSeconds, false);
}

// 문구만 지워 가이드 반복음이 자막마다 다시 시작되지 않게 한다.
void ALMTerrariumStory::ClearLine()
{
	GetWorldTimerManager().ClearTimer(SpeechTimer);
	if (Speech.IsValid()) Speech->SetText(FText());
}

// 레벨 밖에 자막이 남지 않게 뷰포트 연결과 지연 안내를 해제한다.
void ALMTerrariumStory::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (AActor* Record : {IssueRecord.Get(), CultureAccess.Get()})
	{
		if (!IsValid(Record)) continue;
		if (ULMInteractionComponent* Reader = Record->FindComponentByClass<ULMInteractionComponent>())
			Reader->OnLoreOpened.RemoveAll(this);
	}
	ClearLine();
	GuideVoice->Stop();
	CultureAudio->Stop();
	GetWorldTimerManager().ClearAllTimersForObject(this);
	if (Captions.IsValid())
		if (UGameViewportClient* View = GetWorld()->GetGameViewport())
			View->RemoveViewportWidgetContent(Captions.ToSharedRef());
	Captions.Reset();
	Speech.Reset();
	Super::EndPlay(EndPlayReason);
}

#undef LOCTEXT_NAMESPACE

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMDNACultureFlowTest, "Lumia.Puzzle.DNA.SampleAndCulture", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 실제 요청 처리로 선행 조건·중복 수령·배양 재입력을 함께 확인한다.
bool FLMDNACultureFlowTest::RunTest(const FString& Parameters)
{
    using EResult = ELMInteractionRequestHandling;
    UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Isolated test world"), TestWorld)) return false;
    ALMTerrariumStory* Room = TestWorld->SpawnActor<ALMTerrariumStory>();
    AActor* ScannerDevice = TestWorld->SpawnActor<AActor>();
    AActor* CultureDevice = TestWorld->SpawnActor<AActor>();
    AStaticMeshActor* SampleBody = TestWorld->SpawnActor<AStaticMeshActor>();
    AStaticMeshActor* CultureBody = TestWorld->SpawnActor<AStaticMeshActor>();
    SampleBody->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    ScannerDevice->SetOwner(Room);
    CultureDevice->SetOwner(Room);
    Room->SampleAccess = ScannerDevice;
    Room->CultureAccess = CultureDevice;
    Room->Capsule = SampleBody;
    int32 PickupCount = 0;
    Room->OnSampleTaken.AddLambda([&PickupCount] { ++PickupCount; });

    TestTrue(TEXT("No sample before restoration"), Room->RequestArchiveAccess(ScannerDevice) == EResult::Rejected);
    Room->RequestArchiveAccess(CultureDevice);
    TestFalse(TEXT("Early culture request does not grant a sample"), Room->HasSample());
    Room->PresentSample();
    Room->PresentSample();
    TestTrue(TEXT("Restored sample can be collected"), Room->RequestArchiveAccess(ScannerDevice) == EResult::Accepted);
    TestTrue(TEXT("Duplicate pickup is rejected"), Room->RequestArchiveAccess(ScannerDevice) == EResult::Rejected);
    TestEqual(TEXT("Console receives one pickup"), PickupCount, 1);

    Room->RequestArchiveAccess(CultureDevice);
    TestTrue(TEXT("No power preserves carried sample"), Room->SampleStage == ALMTerrariumStory::ESampleStage::Carried);
    Room->StartReveal();
    TestTrue(TEXT("Power is ready before the reveal timer finishes"), Room->bPowerReady);
    TestTrue(TEXT("Missing culture visual rejects without consumption"), Room->RequestArchiveAccess(CultureDevice) == EResult::Rejected);
    TestTrue(TEXT("Failed start preserves sample"), Room->SampleStage == ALMTerrariumStory::ESampleStage::Carried);
    Room->CultureSample = CultureBody;
    Room->CultureSignals.Add(CultureBody->GetStaticMeshComponent());
    TestTrue(TEXT("Sample and power allow culture"), Room->RequestArchiveAccess(CultureDevice) == EResult::Accepted);
    Room->Tick(2.f);
    const float MidProgress = Room->CultureProgress;
    Room->RequestArchiveAccess(CultureDevice);
    TestEqual(TEXT("Repeated input does not restart culture"), Room->CultureProgress, MidProgress);
    Room->Tick(10.f);
    TestEqual(TEXT("Culture progress is clamped"), Room->CultureProgress, 1.f);
    TestTrue(TEXT("Stable culture exposes the existing Lore path"), Room->RequestArchiveAccess(CultureDevice) == EResult::PassThrough);
    TestFalse(TEXT("Stable culture stops ticking"), Room->IsActorTickEnabled());
    TestTrue(TEXT("Foreign device is rejected"), Room->RequestArchiveAccess(SampleBody) == EResult::Rejected);
    TestWorld->DestroyWorld(false);
    return true;
}
#endif
