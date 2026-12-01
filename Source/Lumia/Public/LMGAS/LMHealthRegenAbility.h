#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "LMHealthRegenAbility.generated.h"

class ALMPlayerController;
class ALMPlayerCameraManager;
class ULevelSequence;
struct FOnAttributeChangeData;

// 플레이어의 안전 대기와 주기 회복 효과 하나의 수명을 관리한다.
UCLASS()
class LUMIA_API ULMHealthRegenAbility : public UGameplayAbility
{

	GENERATED_BODY()

public:
	// 입력 없이 유지되는 플레이어 전용 능력으로 설정한다.
	ULMHealthRegenAbility();

	// 플레이어 몸체와 ASC가 연결되면 자동 회복 감시를 시작한다.
	virtual void OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;

protected:
	// 체력·전투·장면 전환 알림을 연결하고 현재 회복 조건을 평가한다.
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	// 자신이 만든 예약·효과·구독만 정리한다.
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Health Regen", meta = (ClampMin = "0.1", Units = "s"))
	float RegenDelay = 5.0f;

	// Infinite, 양수 Period, Health Add 한 개와 정수 회복량을 가진 GE를 연결한다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Health Regen")
	TSubclassOf<UGameplayEffect> RegenEffect;

private:
	// 안전 조건과 체력 부족을 함께 확인한다.
	bool CanRegen() const;
	// 조건이 끊기거나 새 피해를 받으면 대기부터 다시 시작한다.
	void RefreshRegen(bool bRestartDelay = false);
	// 안전 대기가 끝난 뒤에도 조건이 유효할 때만 효과를 적용한다.
	void StartRegen();
	// 회복 예약과 이 능력의 GE 핸들만 제거한다.
	void StopRegen();
	// 실제 HP 감소는 대기를 초기화하고 완충은 회복을 종료한다.
	void OnHealthChanged(const FOnAttributeChangeData& Change);
	// 최대 체력이 바뀌면 새 상한에 맞춰 회복 여부를 갱신한다.
	void OnMaxHealthChanged(const FOnAttributeChangeData& Change);
	// 전투·사망·입력 차단 태그 변화만 회복에 전달한다.
	void OnStateTagChanged(FGameplayTag Tag, int32 Count);
	// QTE나 시네마틱 입력 상태가 바뀌면 안전 대기를 다시 평가한다.
	void OnPlayStateChanged();
	// 시퀀스 첫 프레임 전에 회복을 멈춘다.
	UFUNCTION()
	void OnSceneStarted(ULevelSequence* Sequence);
	// 시퀀스 복귀 후 안전 조건을 다시 평가한다.
	UFUNCTION()
	void OnSceneEnded(ULevelSequence* Sequence, bool bFinished);

	TWeakObjectPtr<ALMPlayerController> RegenController;
	TWeakObjectPtr<ALMPlayerCameraManager> RegenCamera;
	FActiveGameplayEffectHandle RegenHandle;
	FTimerHandle RegenTimer;
	FDelegateHandle HealthHandle;
	FDelegateHandle MaxHealthHandle;
	FDelegateHandle StateTagHandle;
	FDelegateHandle PlayStateHandle;
	bool bStoppingRegen = false;
};
