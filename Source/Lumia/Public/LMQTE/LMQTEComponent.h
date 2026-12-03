#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineBaseTypes.h"
#include "LMQTE/LMQTETypes.h"
#include "LMQTE/LMRhythmQTEChart.h"
#include "LMQTEComponent.generated.h"

class AActor;
class ALMPlayerController;
class ULevelSequencePlayer;
class ULMQTEWidget;
class ULMRuntimeRhythmWidget;

// 화면 정리 후 해당 요청의 결과를 한 번 전달한다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLMOnQTEFinished, int32, RequestId, ELMQTEResult, Result);

// 정상 종료 또는 외부 취소와 함께 실제 적중 수를 전달한다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FLMOnRhythmFinished, int32, RequestId, ELMQTEResult, Result, int32, SuccessfulNotes, int32, TotalNotes);

// 판정과 같은 시계의 남은 시간 비율 및 조작 진행도를 전달한다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FLMOnQTEProgress, int32, RequestId, float, RemainingRatio, float, InputProgress);

// 단일 PlayerController가 소유하는 공통 QTE 판정과 화면 수명을 관리한다.
UCLASS(ClassGroup = (LM), meta = (BlueprintSpawnableComponent))
class LUMIA_API ULMQTEComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    // 진행 중에만 Tick을 켜고 비활성 입력도 기록할 준비를 한다.
    ULMQTEComponent();

    // 화면 준비가 완료된 요청만 시작하며 실패 시 완료 이벤트를 발행하지 않는다.
    UFUNCTION(BlueprintCallable, Category = "LM|QTE")
    bool StartQTE(AActor* _RequestOwner, const FLMQTEConfig& _Config, int32& NewRequestId);

    // 시퀀스가 있으면 재생 시각을, 없으면 실제 경과시간을 기준으로 리듬 입력을 시작한다.
    UFUNCTION(BlueprintCallable, Category = "LM|QTE|Rhythm")
    bool StartRhythmQTE(AActor* _RequestOwner, TSubclassOf<ULMRuntimeRhythmWidget> WidgetClass, const FLMRhythmQTESettings& Settings, ULevelSequencePlayer* SequencePlayer, int32& NewRequestId);

    // 연타와 리듬에 쓰는 물리 키의 새 누름만 받아 일반 조작과 중복되지 않게 한다.
    bool SubmitPhysicalKey(FKey Key, EInputEvent InputEvent);

    // 키 안내 위젯이 현재 연타 요청에 지정된 물리 키를 표시할 때 사용한다.
    FKey GetMashKey(FGameplayTag InputTag) const;

    // 자신을 시작한 시퀀스의 자연 종료와 외부 중단을 구분한다.
    void EndRhythmSequence(int32 RequestId, bool bCompleted);

    // 시작 및 정리 중인 예약도 포함하여 다른 입력 화면의 진입을 막는다.
    UFUNCTION(BlueprintPure, Category = "LM|QTE")
    bool HasActiveQTE() const;

    // 현재 요청 번호를 반환하며 활성 요청이 없으면 INDEX_NONE을 반환한다.
    UFUNCTION(BlueprintPure, Category = "LM|QTE")
    int32 GetActiveRequestId() const;

    // 비활성 때도 실제 누름 상태를 기록하고 활성 창의 새 입력만 판정한다.
    void SubmitButtonPress(FGameplayTag InputTag);

    // 실제 해제를 기록하여 같은 버튼의 다음 새 누름을 허용한다.
    void SubmitButtonRelease(FGameplayTag InputTag);

    // 정규화된 시작 영역의 새 좌클릭만 드래그로 받아들인다.
    UFUNCTION(BlueprintCallable, Category = "LM|QTE")
    bool BeginDrag(int32 RequestId, FVector2D NormalizedPos);

    // 현재 요청의 드래그 위치와 목표 영역 도착을 기록한다.
    UFUNCTION(BlueprintCallable, Category = "LM|QTE")
    void MoveDrag(int32 RequestId, FVector2D NormalizedPos);

    // 목표 안에 놓으면 성공하고, 다른 위치에 놓으면 제한시간을 유지한 채 재시도한다.
    UFUNCTION(BlueprintCallable, Category = "LM|QTE")
    void EndDrag(int32 RequestId);

    // 일치하는 요청만 취소하며 시작 준비 중에는 취소 표시만 남긴다.
    UFUNCTION(BlueprintCallable, Category = "LM|QTE")
    void CancelQTE(int32 RequestId);

    // 포커스 상실이나 일시정지 때 눌림 상태를 비우고 필수 연타만 계속 기다린다.
    void ResetInputState();

    // UI가 판정과 같은 실제 경과시간의 남은 비율을 조회한다.
    UFUNCTION(BlueprintPure, Category = "LM|QTE")
    float GetRemainingRatio() const;

    // 현재 입력 규칙이 계산한 진행도를 조회한다.
    UFUNCTION(BlueprintPure, Category = "LM|QTE")
    float GetInputProgress() const;

    UPROPERTY(BlueprintAssignable, Category = "LM|QTE")
    FLMOnQTEFinished OnQTEFinished;

    UPROPERTY(BlueprintAssignable, Category = "LM|QTE|Rhythm")
    FLMOnRhythmFinished OnRhythmFinished;

    UPROPERTY(BlueprintAssignable, Category = "LM|QTE")
    FLMOnQTEProgress OnQTEProgress;

protected:
    // 게임 화면과 UI 사이의 이동은 허용하고 실제 앱 전환만 관찰한다.
    virtual void BeginPlay() override;

    // 활성 기간에만 요청 수명과 제한시간을 확인하고 화면을 갱신한다.
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    // 종료 중 새 요청을 막고 자신이 소유한 화면과 입력만 정리한다.
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    // 앱이 비활성화되면 먼저 새 요청을 막은 뒤 현재 요청과 눌림을 정리한다.
    void HandleAppActive(bool _bAppActive);

    // 알려진 정확한 태그와 유효한 수치 및 드래그 영역을 검사한다.
    bool IsConfigValid(const FLMQTEConfig& _Config) const;

    // 모든 입력 방식이 같은 예약·위젯·입력 잠금과 시작 실패 처리를 거친다.
    bool OpenQTE(AActor* _RequestOwner, const FLMQTEConfig& _Config, int32& NewRequestId, const FLMRhythmQTESettings* RhythmSettings, ULevelSequencePlayer* SequencePlayer);

    // 시퀀스에 입력 마커가 있으면 그 구간을 쓰고 일반 리듬은 기존 박자를 준비한다.
    bool PrepareRhythm(const FLMRhythmQTESettings& Settings, ULevelSequencePlayer* SequencePlayer, const ALMPlayerController* PlayerOwner);

    // 해당 재생 범위나 입력 창의 시작부터 흐른 초를 구한다.
    double GetRhythmTime() const;

    // 화면이 보여 준 노트에만 입력을 적용하고 같은 시각의 원 크기와 점수를 표시한다.
    void UpdateRhythm(double Elapsed, const FKey& PressedKey);

    // UI 준비가 끝나면 입력을 열고, 시퀀스가 없는 요청은 이 순간부터 시간을 잰다.
    void BeginInput();

    // 일시 중단·취소·시간 만료로 현재 입력을 처리할 수 없으면 true를 반환한다.
    bool CheckRequest();

    // 마지막 누름 이후 경과시간을 반영한 연타 누름 수를 돌려준다. 부분 감소도 보존한다.
    double GetMashPresses(double Now) const;

    // 새 누름을 더하고 게이지가 가득 찼는지 반환한다.
    bool AddMashPress(double Now);

    // 행동 태그와 물리 키로 받은 연타를 같은 게이지에서 판정한다.
    void SubmitMashPress();

    // 같은 시계에서 계산한 상태를 현재 위젯과 구독자에게 전달한다.
    void PublishProgress(const FKey& RhythmKey = FKey());

    // 완료 표시를 먼저 고정하고 정리를 마친 뒤 결과를 한 번 알린다.
    void FinishQTE(ELMQTEResult Result);

    // 자신이 생성한 위젯과 변경한 입력 모드 및 요청자 연결만 해제한다.
    void ClearRequest();

    // 요청한 방이 종료되면 남은 QTE를 취소한다.
    UFUNCTION()
    void HandleRequestOwnerEndPlay(AActor* EndedOwner, EEndPlayReason::Type EndReason);

    UPROPERTY(Transient)
    FLMQTEConfig Config;

    UPROPERTY(Transient)
    TObjectPtr<ULMQTEWidget> ActiveWidget;

    TWeakObjectPtr<AActor> RequestOwner;
    TWeakObjectPtr<ALMPlayerController> InputOwner;
    TSet<FGameplayTag> HeldInputs;
    // 값이 true인 키는 QTE에서 처음 소비했으므로 종료 뒤 반복 입력도 실제 해제까지 막는다.
    TMap<FKey, bool> HeldPhysicalKeys;
    FLMRhythmQTEChart RhythmChart;
    TWeakObjectPtr<ULevelSequencePlayer> RhythmSequencePlayer;
    float RhythmBasePlayRate = 1.0f;
    bool bRhythmSlowed = false;
    FDelegateHandle AppFocusHandle;
    int32 ActiveRequestId = INDEX_NONE;
    int32 NextRequestId = 1;
    double MashPresses = 0.0;
    double LastMashPressTime = 0.0;
    // 시퀀스가 있으면 재생 범위의 시작 시각, 그 외에는 입력 창을 연 실제 시각이다.
    double InputStartTime = 0.0;
    float InputProgress = 0.0f;
    bool bStarting = false;
    bool bActive = false;
    bool bFinishing = false;
    bool bStartCancelled = false;
    bool bIsEndingPlay = false;
    bool bInputOwned = false;
    bool bDragging = false;
    bool bMustRelease = false;
    bool bAppActive = true;

#if WITH_DEV_AUTOMATION_TESTS
    friend struct FLMQTETestAccess;
#endif
};
