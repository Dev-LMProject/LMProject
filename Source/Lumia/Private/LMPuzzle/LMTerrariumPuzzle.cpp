#include "LMPuzzle/LMTerrariumPuzzle.h"

#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LMPuzzle/LMDNAScanner.h"
#include "LMPuzzle/LMTerrariumStory.h"
#include "LMComponent/LMInteractionComponent.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

// 감지 크기와 콘솔 외형은 방의 자식 BP에서 맞춘다.
ALMTerrariumPuzzle::ALMTerrariumPuzzle()
{
	UseZone = CreateDefaultSubobject<UBoxComponent>(TEXT("UseZone"));
	SetRootComponent(UseZone);
	Interaction = CreateDefaultSubobject<ULMInteractionComponent>(TEXT("Interaction"));
	Interaction->InteractionName = NSLOCTEXT("LMTerrarium", "CheckConsole", "점검 콘솔 사용");
	PlateSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Sounds/LMEnvironment/A_LM_PlateStep.A_LM_PlateStep")));
}

// 스캐너와 감압판을 같은 방 안에서 연결하고 샘플 수령을 기다린다.
void ALMTerrariumPuzzle::BeginPlay()
{
    Super::BeginPlay();
    Interaction->SetInteractionTags({});
    Interaction->SetDetectionCollision(UseZone);
    ShowPanel(ELMTerrariumPanel::BrokenFilter);
    if (!IsValid(DNAScanner) || !IsValid(Story) || DNAScanner->GetLevel() != GetLevel() || Story->GetLevel() != GetLevel())
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: assign a scanner and story from this level."), *GetPathName());
        return;
    }

    // 판을 모두 확인한 뒤 연결하여 일부만 작동하는 배치를 막는다.
    bool bValidOrder = PlateOrder.Num() == 3;
    for (int32 Index = 0; bValidOrder && Index < PlateOrder.Num(); ++Index)
    {
        AActor* Plate = PlateOrder[Index];
        bValidOrder = IsValid(Plate) && Plate != this && Plate != DNAScanner && Plate != Story && Plate->GetLevel() == GetLevel() && PlateOrder.Find(Plate) == Index;
    }
    if (!bValidOrder)
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: assign three distinct pressure plates in playback order."), *GetPathName());
        PlateOrder.Reset();
        return;
    }
    for (AActor* Plate : PlateOrder)
        Plate->SetOwner(this);
    DNAScanner->OnSpecimenVerified.AddUObject(Story, &ALMTerrariumStory::PresentSample);
    Story->OnSampleTaken.AddUObject(this, &ThisClass::EnableConsole);
}

// 폐기한 밸브 BP가 남아 있어도 기존 함수 참조를 안전하게 유지한다.
bool ALMTerrariumPuzzle::TryTurnValve(AActor* Valve, bool& bTurned)
{
    bTurned = false;
    return false;
}

// 샘플 수령 알림을 받은 콘솔만 불빛 시범을 시작할 수 있다.
void ALMTerrariumPuzzle::EnableConsole()
{
    if (!IsValid(Story) || !Story->HasSample() || PlateOrder.Num() != 3) return;
    ShowPanel(ELMTerrariumPanel::Ready);
    Interaction->SetInteractionTags(FGameplayTagContainer(LMGameplayTags::Interaction_Actor_ActiveTarget));
}

// 샘플을 받은 뒤 기존 세 판의 점등 순서를 재생한다.
bool ALMTerrariumPuzzle::Interact_Implementation(AActor* Interactor)
{
    if (!IsValid(Story) || !Story->HasSample() || PlateOrder.Num() != 3) return false;
    if (PlatePhase == EPlatePhase::Done || PlatePhase == EPlatePhase::Showing) return false;
    if (!IsValid(DNAScanner) || !DNAScanner->IsSolved()) return false;
    ShowPanel(ELMTerrariumPanel::Confirmed);
    if (PlatePhase == EPlatePhase::Ready) Story->Certify();
    PressedPlates.Reset();
    PlatePhase = EPlatePhase::Showing;
    LightStep = 0;
    PlayNextLight();
    return true;
}

// 종료된 방의 콘솔로 수령 알림과 타이머가 전달되지 않게 한다.
void ALMTerrariumPuzzle::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(LightTimer);
    if (IsValid(Story)) Story->OnSampleTaken.RemoveAll(this);
    if (IsValid(DNAScanner) && IsValid(Story)) DNAScanner->OnSpecimenVerified.RemoveAll(Story);
    Super::EndPlay(Reason);
}

// 각 판의 점등과 소등 사이에 간격을 두어 순서를 구분할 수 있게 한다.
void ALMTerrariumPuzzle::PlayNextLight()
{
	const int32 PlateIndex = LightStep / 2;
	const bool bOn = LightStep % 2 == 0;
	SetPlateLight(PlateOrder[PlateIndex], bOn);
	// 순서 시연은 점등 순간에만 실제 발판과 같은 소리를 낸다.
	if (bOn && IsValid(PlateOrder[PlateIndex]))
		if (USoundBase* ReadySound = PlateSound.Get())
			UGameplayStatics::PlaySoundAtLocation(this, ReadySound, PlateOrder[PlateIndex]->GetActorLocation());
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
	if (!IsValid(Plate) || !PlateOrder.Contains(Plate)) return;
	// 실제 눌림마다 소리를 내되 퍼즐 입력 가능 여부와 중복 정답 판정은 따로 유지한다.
	if (USoundBase* ReadySound = PlateSound.Get())
		UGameplayStatics::PlaySoundAtLocation(this, ReadySound, Plate->GetActorLocation());
	if (PlatePhase != EPlatePhase::Input) return;
	// 같은 판의 연속 입력은 건너뛰어 재접촉으로 순서가 초기화되지 않게 한다.
	if (!PressedPlates.IsEmpty() && PressedPlates.Last() == Plate)
		return;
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
		// 오답 뒤 바로 다시 밟거나 E로 불빛 순서를 다시 볼 수 있다.
		ShowPanel(IsValid(DNAScanner) ? ELMTerrariumPanel::Confirmed : ELMTerrariumPanel::Ready);
		if (IsValid(Story)) Story->RetryPlates();
	}
	PressedPlates.Reset();
}
