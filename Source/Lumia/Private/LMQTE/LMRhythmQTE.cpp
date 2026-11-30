#include "LMQTE/LMRhythmQTEChart.h"

#include "Algo/RandomShuffle.h"
#include "HAL/PlatformTime.h"
#include "LevelSequencePlayer.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "LMPlayer/LMPlayerController.h"
#include "LMQTE/LMQTEComponent.h"
#include "LMUI/LMRuntimeRhythmWidget.h"
#include "MovieScene.h"
#include "MovieSceneSequence.h"

namespace
{
    // QTE에서 누름과 해제를 구분할 수 있는 물리 버튼만 사용한다.
    bool IsRhythmButton(const FKey& Key)
    {
        return Key.IsValid() && Key.IsDigital() && !Key.IsVirtual() && Key != EKeys::AnyKey;
    }
}

// 중복·축 키를 제외하고 한 묶음 안의 모든 키가 한 번씩 나오도록 섞는다.
bool FLMRhythmQTEChart::Prepare(const FLMRhythmQTESettings& Settings, TOptional<double> ClipDuration)
{
    if (Settings.NoteCount < 1 || !FMath::IsFinite(Settings.FirstBeatTime) || Settings.FirstBeatTime <= 0.0f || !FMath::IsFinite(Settings.BeatInterval) || Settings.BeatInterval <= 0.0f || !FMath::IsFinite(Settings.HitTolerance) || Settings.HitTolerance <= 0.0f)
        return false;
    if (ClipDuration.IsSet() && (!FMath::IsFinite(ClipDuration.GetValue()) || ClipDuration.GetValue() <= 0.0))
        return false;

    TArray<FKey> PlayableKeys;
    for (const FKey& PoolKey : Settings.KeyPool)
    {
        if (IsRhythmButton(PoolKey))
            PlayableKeys.AddUnique(PoolKey);
    }
    if (PlayableKeys.IsEmpty()) return false;
    Algo::RandomShuffle(PlayableKeys);
    InputWindows.Reset();
    bWindowOpen = false;
    Keys = MoveTemp(PlayableKeys);

    // 짧은 컷에서도 마지막 입력까지 들어가게 첫 박자·간격·오차를 같은 비율로 줄인다.
    const double Tolerance = Settings.NoteCount > 1 ? FMath::Min<double>(Settings.HitTolerance, Settings.BeatInterval * 0.5) : Settings.HitTolerance;
    const double ChartDuration = Settings.FirstBeatTime + static_cast<double>(Settings.NoteCount - 1) * Settings.BeatInterval + Tolerance;
    Duration = ClipDuration.Get(ChartDuration);
    const double TimeScale = FMath::Min(1.0, Duration / ChartDuration);
    FirstBeatTime = Settings.FirstBeatTime * TimeScale;
    BeatInterval = Settings.BeatInterval * TimeScale;
    HitTolerance = Tolerance * TimeScale;
    TotalNotes = Settings.NoteCount;
    NoteIndex = 0;
    SuccessfulNotes = 0;
    RingScale = 2.0f;
    bJudged = false;
    bHit = false;
    return true;
}

// 열린 마커와 같은 번호의 끝 마커만 연결해 컷 밖 입력이나 중첩 판정을 막는다.
bool FLMRhythmQTEChart::PrepareInputWindows(const TArray<FMovieSceneMarkedFrame>& Marks, FFrameRate TickRate, double StartSeconds, double ClipDuration, const TArray<FKey>& AttackKeys, const TArray<FKey>& DodgeKeys)
{
    if (Marks.IsEmpty() || Marks.Num() % 2 != 0 || !TickRate.IsValid() || ClipDuration <= 0.0) return false;
    FLMRhythmQTEChart NewChart;
    for (int32 MarkIndex = 0; MarkIndex < Marks.Num(); MarkIndex += 2)
    {
        const FMovieSceneMarkedFrame& OpenMark = Marks[MarkIndex];
        const FMovieSceneMarkedFrame& CloseMark = Marks[MarkIndex + 1];
        FString Group;
        FString Action;
        if (!OpenMark.Label.Split(TEXT("."), &Group, &Action, ESearchCase::CaseSensitive, ESearchDir::FromEnd) || CloseMark.Label != Group + TEXT(".End"))
            return false;
        if (Action != TEXT("Attack") && Action != TEXT("Dodge")) return false;
        const double Start = TickRate.AsSeconds(OpenMark.FrameNumber) - StartSeconds;
        const double End = TickRate.AsSeconds(CloseMark.FrameNumber) - StartSeconds;
        if (Start < 0.0 || End <= Start || End > ClipDuration || (!NewChart.InputWindows.IsEmpty() && Start < NewChart.InputWindows.Last().End))
            return false;

        FLMInputWindow& Window = NewChart.InputWindows.AddDefaulted_GetRef();
        Window.Start = Start;
        Window.End = End;
        const TArray<FKey>& ActionKeys = Action == TEXT("Attack") ? AttackKeys : DodgeKeys;
        for (const FKey& ActionKey : ActionKeys)
        {
            if (!IsRhythmButton(ActionKey)) continue;
            Window.AllowedKeys.AddUnique(ActionKey);
            NewChart.Keys.AddUnique(ActionKey);
        }
        if (Window.AllowedKeys.IsEmpty()) return false;
    }
    NewChart.Duration = ClipDuration;
    NewChart.TotalNotes = NewChart.InputWindows.Num();
    *this = MoveTemp(NewChart);
    return true;
}

// 입력 구간이 끝나면 다음 타까지 안내를 숨기고, 열린 구간의 첫 공격·회피만 받는다.
void FLMRhythmQTEChart::UpdateInputWindow(double Elapsed, const FKey& PressedKey)
{
    while (NoteIndex < TotalNotes && Elapsed >= InputWindows[NoteIndex].End)
    {
        ++NoteIndex;
        bWindowOpen = false;
        bJudged = false;
        bHit = false;
    }
    if (NoteIndex >= TotalNotes) return;
    const FLMInputWindow& Window = InputWindows[NoteIndex];
    if (Elapsed < Window.Start) return;

    // 프레임이 밀려 다음 타로 넘어간 순간에는 아직 보여 주지 않은 입력을 소모하지 않는다.
    const bool bWasShown = bWindowOpen;
    bWindowOpen = true;
    RingScale = 1.0f + static_cast<float>((Window.End - Elapsed) / (Window.End - Window.Start));
    if (!bWasShown || bJudged || !UsesKey(PressedKey)) return;
    bJudged = true;
    bHit = Window.AllowedKeys.Contains(PressedKey);
    if (bHit)
        ++SuccessfulNotes;
}

// 입력 프레임과 화면 갱신 프레임이 달라도 같은 재생 시각으로 박자와 원 크기를 구한다.
void FLMRhythmQTEChart::Update(double Elapsed, const FKey& PressedKey)
{
    if (!TotalNotes) return;
    if (!InputWindows.IsEmpty())
    {
        UpdateInputWindow(Elapsed, PressedKey);
        return;
    }
    // 압축한 박자의 마지막 허용 시각도 적중 판정과 같은 식으로 비교한다.
    const double BeatOffset = FMath::Clamp((Elapsed - FirstBeatTime) / BeatInterval, 0.0, static_cast<double>(TotalNotes - 1));
    const int32 BeatIndex = static_cast<int32>(BeatOffset);
    const double WindowEnd = FirstBeatTime + BeatIndex * BeatInterval + HitTolerance;
    const int32 NextIndex = Elapsed > WindowEnd ? BeatIndex + 1 : BeatIndex;
    if (NextIndex < NoteIndex) return;
    const bool bAlreadyShown = NextIndex == NoteIndex;
    if (!bAlreadyShown)
    {
        // 프레임이 여러 박자를 건너뛰어도 이미 지나간 노트에 입력을 소급하지 않는다.
        if (NextIndex < TotalNotes && NextIndex / Keys.Num() != NoteIndex / Keys.Num())
            Algo::RandomShuffle(Keys);
        NoteIndex = NextIndex;
        bJudged = false;
        bHit = false;
    }
    if (NoteIndex == TotalNotes) return;

    const double BeatTime = FirstBeatTime + NoteIndex * BeatInterval;
    const double ApproachTime = NoteIndex == 0 ? FirstBeatTime : BeatInterval - HitTolerance;
    RingScale = static_cast<float>(FMath::Clamp(1.0 + (BeatTime - Elapsed) / ApproachTime, 0.0, 2.0));
    if (!bAlreadyShown || bJudged || !PressedKey.IsValid() || !Keys.Contains(PressedKey)) return;

    // 후보 키의 첫 누름으로만 판정한다. 다른 키나 너무 이른 입력도 이 노트의 한 번을 쓴다.
    bJudged = true;
    bHit = PressedKey == GetShownKey() && Elapsed >= BeatTime - HitTolerance && Elapsed <= BeatTime + HitTolerance;
    if (bHit)
        ++SuccessfulNotes;
}

// 마지막 노트 이후에는 키를 비워 컷이 이어지는 동안 화면만 숨긴다.
FKey FLMRhythmQTEChart::GetShownKey() const
{
    if (!InputWindows.IsEmpty())
        return bWindowOpen ? InputWindows[NoteIndex].AllowedKeys[0] : FKey();
    return NoteIndex < TotalNotes ? Keys[NoteIndex % Keys.Num()] : FKey();
}

// 시퀀스의 틱 프레임을 재생 시작부터의 초로 바꾸고 플레이어의 현재 키 매핑을 연결한다.
bool ULMQTEComponent::PrepareRhythm(const FLMRhythmQTESettings& Settings, ULevelSequencePlayer* SequencePlayer, const ALMPlayerController* PlayerOwner)
{
    if (!SequencePlayer) return RhythmChart.Prepare(Settings, {});
    if (!IsValid(SequencePlayer) || SequencePlayer->GetWorld() != GetWorld() || !IsValid(SequencePlayer->GetSequence())) return false;
    const UMovieScene* Scene = SequencePlayer->GetSequence()->GetMovieScene();
    if (!Scene) return false;
    const double StartSeconds = SequencePlayer->GetStartTime().AsSeconds();
    const double ClipDuration = SequencePlayer->GetDuration().AsSeconds();
    TArray<FMovieSceneMarkedFrame> Marks = Scene->GetMarkedFrames().FilterByPredicate([](const FMovieSceneMarkedFrame& Mark) { return Mark.Label.StartsWith(TEXT("QTE."), ESearchCase::CaseSensitive); });
    if (Marks.IsEmpty())
    {
        if (!RhythmChart.Prepare(Settings, ClipDuration)) return false;
    }
    else
    {
        // 편집 중 마커가 움직였더라도 저장 순서와 관계없이 실제 재생 순서를 따른다.
        Marks.Sort([](const FMovieSceneMarkedFrame& Left, const FMovieSceneMarkedFrame& Right) { return Left.FrameNumber < Right.FrameNumber; });
        if (SequencePlayer->GetPlayRate() <= 0.0f || !RhythmChart.PrepareInputWindows(Marks, Scene->GetTickResolution(), StartSeconds, ClipDuration, PlayerOwner->GetQTEInputKeys(LMGameplayTags::InputTag_Attack), PlayerOwner->GetQTEInputKeys(LMGameplayTags::InputTag_Dash)))
            return false;
    }
    RhythmSequencePlayer = SequencePlayer;
    RhythmBasePlayRate = SequencePlayer->GetPlayRate();
    InputStartTime = StartSeconds;
    return true;
}

// 기존 QTE와 같은 입력 잠금·취소 경로로 실제 키를 누르는 리듬 화면을 연다.
bool ULMQTEComponent::StartRhythmQTE(AActor* _RequestOwner, TSubclassOf<ULMRuntimeRhythmWidget> WidgetClass, const FLMRhythmQTESettings& Settings, ULevelSequencePlayer* SequencePlayer, int32& NewRequestId)
{
    FLMQTEConfig RhythmConfig;
    RhythmConfig.InteractionTag = LMGameplayTags::QTE_Interaction_Rhythm;
    RhythmConfig.WidgetClass = WidgetClass;
    return OpenQTE(_RequestOwner, RhythmConfig, NewRequestId, &Settings, SequencePlayer);
}

// 시퀀스 시작 프레임이 0이 아니어도 실제 컷의 시작부터 흐른 초를 반환한다.
double ULMQTEComponent::GetRhythmTime() const
{
    if (const ULevelSequencePlayer* SequencePlayer = RhythmSequencePlayer.Get())
        return FMath::Max(0.0, SequencePlayer->GetCurrentTime().AsSeconds() - InputStartTime);
    return RhythmSequencePlayer.IsExplicitlyNull() ? FPlatformTime::Seconds() - InputStartTime : 0.0;
}

// 화면과 점수가 같은 박자를 가리키도록 한 번의 시각 조회 결과를 양쪽에 전달한다.
void ULMQTEComponent::UpdateRhythm(double Elapsed, const FKey& PressedKey)
{
    RhythmChart.Update(Elapsed, PressedKey);
    const bool bWaitingForInput = RhythmChart.IsWaitingForInput();
    if (bWaitingForInput != bRhythmSlowed && RhythmSequencePlayer.IsValid())
    {
        // 월드 속도는 유지하고 한 타의 입력 대기 시간에만 현재 재생기를 늦춘다.
        bRhythmSlowed = bWaitingForInput;
        constexpr float InputPlayRate = 0.25f;
        RhythmSequencePlayer->SetPlayRate(bRhythmSlowed ? RhythmBasePlayRate * InputPlayRate : RhythmBasePlayRate);
    }
    InputProgress = static_cast<float>(RhythmChart.SuccessfulNotes) / RhythmChart.TotalNotes;
    if (ULMRuntimeRhythmWidget* RhythmWidget = Cast<ULMRuntimeRhythmWidget>(ActiveWidget))
    {
        const int32 NoteNumber = RhythmChart.NoteIndex < RhythmChart.TotalNotes ? RhythmChart.NoteIndex + 1 : RhythmChart.TotalNotes;
        RhythmWidget->ShowRhythmNote(RhythmChart.GetShownKey(), RhythmChart.RingScale, NoteNumber, RhythmChart.TotalNotes, RhythmChart.SuccessfulNotes, RhythmChart.bJudged, RhythmChart.bHit);
    }
}

// 연타와 리듬이 같은 물리 키 상태를 사용해 길게 누른 키와 운영체제 반복 입력을 걸러 낸다.
bool ULMQTEComponent::SubmitPhysicalKey(FKey Key, EInputEvent InputEvent)
{
    if (!Key.IsValid() || !Key.IsDigital()) return false;
    if (InputEvent == IE_Released)
    {
        HeldPhysicalKeys.Remove(Key);
        return false;
    }
    if (InputEvent != IE_Pressed && InputEvent != IE_DoubleClick && InputEvent != IE_Repeat) return false;
    const bool bMashKey = GetMashKey(Config.InputTag) == Key;
    const bool bOwnsPress = bMashKey || (RhythmChart.TotalNotes > 0 && HasActiveQTE() && RhythmChart.UsesKey(Key));
    if (const bool* WasConsumed = HeldPhysicalKeys.Find(Key))
        return bOwnsPress || *WasConsumed;
    HeldPhysicalKeys.Add(Key, bOwnsPress);
    if (bOwnsPress && bActive && InputEvent != IE_Repeat && !CheckRequest())
    {
        if (bMashKey)
            SubmitMashPress();
        else if (!RhythmSequencePlayer.IsValid() || RhythmSequencePlayer->IsPlaying())
            PublishProgress(Key);
    }
    return bOwnsPress;
}

// 명시적으로 연결된 연출만 결과를 확정하며 외부 중단은 피해 지급과 구분한다.
void ULMQTEComponent::EndRhythmSequence(int32 RequestId, bool bCompleted)
{
    if (RequestId != ActiveRequestId || !RhythmChart.TotalNotes || RhythmSequencePlayer.IsExplicitlyNull()) return;
    if (!bCompleted || bStarting)
    {
        CancelQTE(RequestId);
        return;
    }
    if (!CheckRequest())
        FinishQTE(ELMQTEResult::Success);
}
