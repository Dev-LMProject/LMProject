#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Misc/FrameRate.h"

struct FLMRhythmQTESettings;
struct FMovieSceneMarkedFrame;

// 입력과 화면이 같은 경과 시각을 쓰도록 현재 박자와 점수를 함께 보관한다.
struct FLMRhythmQTEChart
{
    // 실제로 누를 수 있는 키를 추리고 짧은 시퀀스에 맞게 박자와 오차를 함께 줄인다.
    bool Prepare(const FLMRhythmQTESettings& Settings, TOptional<double> ClipDuration);

    // 시퀀스의 시작·끝 마커를 같은 타로 묶어 해당 행동의 실제 입력 구간을 만든다.
    bool PrepareInputWindows(const TArray<FMovieSceneMarkedFrame>& Marks, FFrameRate TickRate, double StartSeconds, double ClipDuration, const TArray<FKey>& AttackKeys, const TArray<FKey>& DodgeKeys);

    // 지난 노트를 넘기고 이전 화면부터 보이던 노트의 첫 입력만 판정한다.
    void Update(double Elapsed, const FKey& PressedKey);

    // 모든 노트가 끝나면 빈 키를 반환해 남은 연출 동안 원을 숨긴다.
    FKey GetShownKey() const;

    // 후보 밖의 물리 키는 메뉴 등 기존 입력 경로로 전달한다.
    bool UsesKey(const FKey& Key) const { return Keys.Contains(Key); }

    // 입력을 기다리는 시퀀스 구간에서만 재생 속도를 낮춘다.
    bool IsWaitingForInput() const { return bWindowOpen && !bJudged; }

    int32 TotalNotes = 0;
    int32 NoteIndex = 0;
    int32 SuccessfulNotes = 0;
    float RingScale = 2.0f;
    bool bJudged = false;
    bool bHit = false;
    double Duration = 0.0;

private:
    struct FLMInputWindow
    {
        double Start = 0.0;
        double End = 0.0;
        TArray<FKey> AllowedKeys;
    };

    // 화면에 열린 한 구간마다 첫 누름만 채점하고 지난 구간은 마감한다.
    void UpdateInputWindow(double Elapsed, const FKey& PressedKey);

    TArray<FLMInputWindow> InputWindows;
    bool bWindowOpen = false;
    TArray<FKey> Keys;
    double FirstBeatTime = 0.0;
    double BeatInterval = 0.0;
    double HitTolerance = 0.0;
};
