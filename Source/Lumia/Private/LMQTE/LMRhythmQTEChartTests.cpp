#include "LMQTE/LMQTEComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMRhythmChartTest, "Lumia.QTE.Rhythm.Judgment", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 실제 판정기로 한 박자 한 입력, 키 중복 방지, 짧은 컷의 원과 판정 시각을 확인한다.
bool FLMRhythmChartTest::RunTest(const FString& Parameters)
{
    FLMRhythmQTESettings Settings;
    Settings.KeyPool = {EKeys::Q, EKeys::W, EKeys::Q, EKeys::MouseX};
    FLMRhythmQTEChart Chart;
    if (!TestTrue(TEXT("Valid chart opens"), Chart.Prepare(Settings, {}))) return false;
    const double FirstBeat = Settings.FirstBeatTime;
    const double SecondBeat = FirstBeat + Settings.BeatInterval;
    const double ThirdBeat = SecondBeat + Settings.BeatInterval;
    const double FourthBeat = ThirdBeat + Settings.BeatInterval;
    const FKey FirstKey = Chart.GetShownKey();
    TestTrue(TEXT("Only physical candidate buttons are drawn"), FirstKey == EKeys::Q || FirstKey == EKeys::W);

    Chart.Update(FirstBeat, EKeys::F);
    TestNearlyEqual(TEXT("Rings coincide on the beat"), Chart.RingScale, 1.0f);
    TestFalse(TEXT("Unlisted keys leave the note available"), Chart.bJudged);
    const FKey WrongKey = FirstKey == EKeys::Q ? EKeys::W : EKeys::Q;
    Chart.Update(FirstBeat, WrongKey);
    Chart.Update(FirstBeat, FirstKey);
    TestTrue(TEXT("First wrong key locks the note"), Chart.bJudged && !Chart.bHit && Chart.SuccessfulNotes == 0);

    Chart.Update(FirstBeat + Settings.HitTolerance + 0.01, FKey());
    TestTrue(TEXT("Second draw is distinct within the cycle"), Chart.GetShownKey() == WrongKey);
    Chart.Update(SecondBeat - 0.2, WrongKey);
    Chart.Update(SecondBeat, WrongKey);
    TestTrue(TEXT("An early press uses up the note"), Chart.bJudged && !Chart.bHit && Chart.SuccessfulNotes == 0);

    Chart.Update(SecondBeat + Settings.HitTolerance + 0.01, FKey());
    Chart.Update(ThirdBeat - Settings.HitTolerance, Chart.GetShownKey());
    Chart.Update(ThirdBeat, Chart.GetShownKey());
    TestEqual(TEXT("First edge counts once"), Chart.SuccessfulNotes, 1);
    Chart.Update(ThirdBeat + Settings.HitTolerance + 0.01, FKey());
    Chart.Update(FourthBeat + Settings.HitTolerance, Chart.GetShownKey());
    TestEqual(TEXT("Last edge is included"), Chart.SuccessfulNotes, 2);
    Chart.Update(Chart.Duration + 0.01, EKeys::W);
    TestFalse(TEXT("Prompt hides after the last note"), Chart.GetShownKey().IsValid());

    // 단일 키만 쓰는 짧은 컷도 각 노트의 새 누름과 같은 시각에 판정한다.
    Settings.KeyPool = {EKeys::LeftMouseButton};
    const double ShortDuration = 1.0;
    const double Scale = ShortDuration / Chart.Duration;
    const double ShortFirstBeat = FirstBeat * Scale;
    const double ShortSecondBeat = ShortFirstBeat + Settings.BeatInterval * Scale;
    if (!TestTrue(TEXT("Single-key short clip opens"), Chart.Prepare(Settings, ShortDuration))) return false;
    Chart.Update(ShortFirstBeat, EKeys::LeftMouseButton);
    TestNearlyEqual(TEXT("Compressed beat and ring coincide"), Chart.RingScale, 1.0f);
    TestEqual(TEXT("Compressed beat is hittable"), Chart.SuccessfulNotes, 1);
    Chart.Update(ShortSecondBeat, EKeys::LeftMouseButton);
    TestFalse(TEXT("A new prompt must first reach the screen"), Chart.bJudged);
    Chart.Update(ShortSecondBeat + Settings.HitTolerance * Scale, EKeys::LeftMouseButton);
    TestEqual(TEXT("Next fresh click can hit the compressed late edge"), Chart.SuccessfulNotes, 2);
    Chart.Update(ShortDuration + 0.01, FKey());
    TestFalse(TEXT("Skipped notes expire in one update"), Chart.GetShownKey().IsValid());
    return true;
}

// 위젯 준비와 정리 사이의 실제 물리 입력 경계를 월드 없이 재현한다.
struct FLMQTETestAccess
{
    // 단일 키 요청을 예약하여 컨트롤러의 실제 입력 소비 함수를 사용할 수 있게 한다.
    static void ReserveSingleKey(ULMQTEComponent& Component)
    {
        FLMRhythmQTESettings Settings;
        Settings.KeyPool = {EKeys::LeftMouseButton};
        Component.RhythmChart.Prepare(Settings, {});
        Component.bStarting = true;
    }

    // 실제 요청 정리를 거쳐 종료 후에도 처음 소비한 물리 키만 기억하는지 확인한다.
    static void Close(ULMQTEComponent& Component)
    {
        Component.ClearRequest();
        Component.bStarting = false;
    }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMRhythmPhysicalKeyTest, "Lumia.QTE.Rhythm.PhysicalKey", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 시작 전부터 누른 키의 해제와 마지막 클릭을 놓기 전까지의 중복 입력을 확인한다.
bool FLMRhythmPhysicalKeyTest::RunTest(const FString& Parameters)
{
    ULMQTEComponent* Component = NewObject<ULMQTEComponent>();
    const FKey Mouse = EKeys::LeftMouseButton;
    TestFalse(TEXT("Gameplay gets a press before the QTE"), Component->SubmitPhysicalKey(Mouse, IE_Pressed));
    FLMQTETestAccess::ReserveSingleKey(*Component);
    TestFalse(TEXT("Menu keys outside the chart reach gameplay"), Component->SubmitPhysicalKey(EKeys::Escape, IE_Pressed));
    TestFalse(TEXT("Menu releases reach gameplay"), Component->SubmitPhysicalKey(EKeys::Escape, IE_Released));
    TestTrue(TEXT("Held key cannot start a new action"), Component->SubmitPhysicalKey(Mouse, IE_Repeat));
    TestFalse(TEXT("Gameplay gets the release of its pre-held key"), Component->SubmitPhysicalKey(Mouse, IE_Released));
    TestTrue(TEXT("Fresh mouse double-click is consumed"), Component->SubmitPhysicalKey(Mouse, IE_DoubleClick));
    FLMQTETestAccess::Close(*Component);
    TestTrue(TEXT("Repeat is consumed after close"), Component->SubmitPhysicalKey(Mouse, IE_Repeat));
    TestTrue(TEXT("Duplicate down is consumed after close"), Component->SubmitPhysicalKey(Mouse, IE_Pressed));
    TestFalse(TEXT("Real release still reaches gameplay"), Component->SubmitPhysicalKey(Mouse, IE_Released));
    TestFalse(TEXT("Next fresh click reaches gameplay"), Component->SubmitPhysicalKey(Mouse, IE_Pressed));
    return true;
}
#endif
