#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

struct FLMRhythmQTESettings;

// 입력과 화면이 같은 경과 시각을 쓰도록 현재 박자와 점수를 함께 보관한다.
struct FLMRhythmQTEChart
{
    // 실제로 누를 수 있는 키를 추리고 짧은 시퀀스에 맞게 박자와 오차를 함께 줄인다.
    bool Prepare(const FLMRhythmQTESettings& Settings, TOptional<double> ClipDuration);

    // 지난 노트를 넘기고 이전 화면부터 보이던 노트의 첫 입력만 판정한다.
    void Update(double Elapsed, const FKey& PressedKey);

    // 모든 노트가 끝나면 빈 키를 반환해 남은 연출 동안 원을 숨긴다.
    FKey GetShownKey() const;

    // 후보 밖의 물리 키는 메뉴 등 기존 입력 경로로 전달한다.
    bool UsesKey(const FKey& Key) const { return Keys.Contains(Key); }

    int32 TotalNotes = 0;
    int32 NoteIndex = 0;
    int32 SuccessfulNotes = 0;
    float RingScale = 2.0f;
    bool bJudged = false;
    bool bHit = false;
    double Duration = 0.0;

private:
    TArray<FKey> Keys;
    double FirstBeatTime = 0.0;
    double BeatInterval = 0.0;
    double HitTolerance = 0.0;
};
