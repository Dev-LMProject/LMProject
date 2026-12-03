#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "LMDodgeAbility.generated.h"

class UAnimInstance;
class UAnimMontage;
class ALMPlayerController;
struct FBranchingPointNotifyPayload;

// 플레이어와 AI가 같은 회피 판정과 몽타주 종료 규칙을 사용한다.
UCLASS(Abstract, Blueprintable)
class LUMIA_API ULMDodgeAbility : public UGameplayAbility
{
    GENERATED_BODY()

public:
    // 캐릭터별 실행 정책과 회피를 시작할 수 없는 상태를 지정한다.
    ULMDodgeAbility();

    // 이 회피의 실제 재생에서 온 ANS가 맞으면 창을 열거나 닫는다.
    bool SetJustDodgeWindow(const FBranchingPointNotifyPayload& Payload, bool bOpen);

    // 이번 타격을 회피로 무효화할 수 있으면 true를 반환한다.
    bool TryAvoidDamage();

    // 이동 또는 회피 입력으로 마무리 구간을 끝냈으면 true를 반환한다.
    bool FinishRecoveryOnInput();

    // 외부 취소가 접수되면 피해 보호부터 해제한다.
    virtual void CancelAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateCancelAbility) override;

protected:
    // 저스트 회피 성공 직후 화면 가장자리를 어둡게 하는 강도다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Dodge|Vignette", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float DodgeVignetteStrength = 0.9f;

    // 슬로 모션과 별개로 비네트가 사라질 때까지의 실제 시간이다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Dodge|Vignette", meta = (ClampMin = "0.0", Units = "s"))
    float DodgeVignetteSeconds = 0.3f;

    // 전체 월드와 플레이어가 함께 느려지는 배율이며 1이면 슬로를 사용하지 않는다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Dodge|Slow Motion", meta = (ClampMin = "0.05", ClampMax = "1.0"))
    float DodgeSlowRate = 0.35f;

    // 느려진 몽타주 시간이 아닌 실제 초 단위의 최대 지속 시간이다. 0이면 사용하지 않는다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Dodge|Slow Motion", meta = (ClampMin = "0.0", ClampMax = "1.0", Units = "s"))
    float DodgeSlowSeconds = 0.3f;

    // 이번 회피를 준비하고 자식 BP의 활성화 이벤트를 실행한다.
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

    // 몽타주와 능력의 모든 종료 경로에서 이번 판정을 정리한다.
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

    // 재생 실패나 몽타주 중단을 BP에서 취소된 종료로 전달한다.
    UFUNCTION(BlueprintCallable, Category = "LM|Dodge")
    void AbortDodge();

private:
    // 한 번의 회피에서 열릴 수 있는 판정과 종료 경로를 구분한다.
    enum class ELMDodgeState : uint8
    {
        Stopped,
        Ready,
        WindowOpen,
        JustDodged,
        Cancelling
    };

    // 같은 그룹에서 다음 몽타주가 시작되면 이전 회피의 보호를 끝낸다.
    UFUNCTION()
    void HandleMontageStarted(UAnimMontage* StartedMontage);

    // 이번 회피의 마무리 구간을 열고 플레이어의 다음 회피 입력을 기다린다.
    UFUNCTION()
    void HandleDodgeNotify(FName NotifyName, const FBranchingPointNotifyPayload& Payload);

    // 마무리 구간에서 회피키를 다시 누르면 같은 입력으로 다음 회피를 시작한다.
    UFUNCTION()
    void OnRecoveryDodgePressed(float TimeWaited);

    // 피해 판정을 닫고 구독했던 애니메이션 인스턴스에서 알림을 해제한다.
    void StopDodgeJudgment();

    // Recovery와 모든 종료 경로에서 이번 실행의 슬로 요청만 회수한다.
    void StopDodgeSlow();

    ELMDodgeState DodgeState = ELMDodgeState::Stopped;
    TWeakObjectPtr<UAnimInstance> DodgeAnim;
    TWeakObjectPtr<ALMPlayerController> DodgeSlowController;
    int32 DodgeMontageInstanceID = INDEX_NONE;
    bool bCanFinishRecovery = false;
};
