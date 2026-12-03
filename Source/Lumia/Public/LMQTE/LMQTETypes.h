#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "InputCoreTypes.h"
#include "LMQTETypes.generated.h"

class ULMQTEWidget;

// 입력 성공과 시간 실패, 외부 중단을 구분한다.
UENUM(BlueprintType)
enum class ELMQTEResult : uint8
{
    Success,
    Failed,
    Cancelled
};

// 리듬 QTE에서 추첨할 실제 키와 원이 겹치는 박자를 정한다.
USTRUCT(BlueprintType)
struct LUMIA_API FLMRhythmQTESettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE|Rhythm")
    TArray<FKey> KeyPool = {EKeys::Q, EKeys::W, EKeys::E, EKeys::A, EKeys::S, EKeys::D, EKeys::LeftMouseButton, EKeys::RightMouseButton};

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE|Rhythm", meta = (ClampMin = "1"))
    int32 NoteCount = 4;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE|Rhythm", meta = (ClampMin = "0.01", Units = "s"))
    float FirstBeatTime = 0.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE|Rhythm", meta = (ClampMin = "0.01", Units = "s"))
    float BeatInterval = 0.5f;

    // 한 노트씩 표시하므로 인접한 두 박자의 판정 구간은 중간 지점에서 나뉜다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE|Rhythm", meta = (ClampMin = "0.001", Units = "s"))
    float HitTolerance = 0.12f;
};

// 공유 설정만 보관하며 진행 시간과 입력 횟수는 컴포넌트가 관리한다.
USTRUCT(BlueprintType)
struct LUMIA_API FLMQTEConfig
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE", meta = (Categories = "LM.QTE.Interaction"))
    FGameplayTag InteractionTag;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE", meta = (Categories = "LM.InputTag"))
    FGameplayTag InputTag;

    // 연타에서 0초는 게이지가 찰 때까지 시간 제한 없이 기다린다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE", meta = (ClampMin = "0", Units = "s"))
    float TimeLimit = 5.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE", meta = (ClampMin = "1"))
    int32 TargetPresses = 8;

    // 지정하면 행동 태그 대신 이 물리 키의 새 누름만 연타로 받는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE|Mash")
    FKey MashKey;

    // 한 번 누를 때 채우는 비율이다. 0이면 기존 TargetPresses로 계산한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE|Mash", meta = (ClampMin = "0", ClampMax = "1"))
    float MashGainPerPress = 0.0f;

    // 실제 1초 동안 줄어드는 게이지 비율이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE|Mash", meta = (ClampMin = "0"))
    float MashDecayPerSecond = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE")
    FVector2D DragStart = FVector2D(0.2, 0.5);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE")
    FVector2D DragGoal = FVector2D(0.8, 0.5);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE", meta = (ClampMin = "0.001", ClampMax = "1.0"))
    float DragRadius = 0.1f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|QTE")
    TSubclassOf<ULMQTEWidget> WidgetClass;

    // 시퀀서 키가 위치를 지정한 요청에만 적용한다. 일반 QTE는 위젯 디자이너의 배치를 쓴다.
    TOptional<FVector2D> ScreenPosition;
};
