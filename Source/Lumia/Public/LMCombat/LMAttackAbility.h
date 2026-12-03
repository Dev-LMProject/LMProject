#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "LMAttackAbility.generated.h"

class ACharacter;
class ALMBaseCharacter;
class ALMBreakableWall;
class UAnimInstance;
class UAnimMontage;
class UAnimNotifyState;
class ULMAttackData;
class ULMAbilityTaskWeaponHitTrace;
struct FBranchingPointNotifyPayload;

/** 공격을 시작할 수 있는 이동 상태를 지정한다. */
UENUM(BlueprintType)
enum class ELMAttackMovementRequirement : uint8
{
	Any,
	Grounded,
	Airborne
};

/** 캐릭터 종류와 관계없이 공격 실행과 몽타주 종료를 공통 처리한다. */
UCLASS(Abstract, Blueprintable)
class LUMIA_API ULMAttackAbility : public UGameplayAbility
{
	GENERATED_BODY()
	
public:
	/** 공격 능력의 공통 실행 정책과 상태 태그를 설정한다. */
	ULMAttackAbility();
	
	/** 기본 GAS 조건에 더해 지상 / 공증 실행 조건을 검사한다. */
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	
	/** 종료 경로와 관계없이 이 공격이 변경한 루트 모션 배율을 정리한다. */
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	
	/** 회복 관련 사건을 구독한 뒤 기존 블루프린트의 공격 실행을 시작한다. */
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	// 현재 공격 몽타주의 패링 창을 연 배치를 기록하거나 비운다.
	void SetParryWindow(const FBranchingPointNotifyPayload& Payload, const UAnimNotifyState& Notify, bool bOpen);

	// 현재 패링 창에서 첫 유효 타격을 소비한다.
	bool TryParryHit();

protected:
	// 패링에 성공한 순간 재생할 반격 섹션이다. 필요한 공격에만 지정한다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Attack|Parry")
	FName ParrySuccessSection = NAME_None;

	/** 능력을 실제로 수행하는 Avatar 캐릭터를 반환한다. */
	UFUNCTION(BlueprintPure, Category="LM|Attack")
	ACharacter* GetAttackCharacter() const;
	
	/** 몽타주를 시작하고 완료·중단·실패를 이 능력의 종료와 연결한다. */
	UFUNCTION(BlueprintCallable, Category = "LM|Attack")
	bool PlayAttackMontage(UAnimMontage* Montage, FName StartSection, float RootMotionTranslationScale = 1.0f);

	// 현재 공격의 워프 노티파이가 넘긴 구간에 조준 대상과 접촉 위치를 등록한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Attack|Motion Warping")
	void RegisterAttackWarp(const FGameplayEventData& Payload, AActor* TargetActor, FName RotationOnlyTarget = NAME_None);

	// 이 공격의 타격창이 열리면 근접 워프의 조준을 마지막 위치에 고정한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Attack|Motion Warping")
	void LockAttackWarp(const FGameplayEventData& Payload);
	
	/** 공격을 시작할 수 있는 이동 상태 조건. 기본값은 지상이며, 낙하 공격은 Airborne으로 설정한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Attack")
	ELMAttackMovementRequirement MovementRequirement = ELMAttackMovementRequirement::Grounded;
	
	/** 이 공격의 회복 상태와 외부에서 조회할 공통 상태 태그를 함께 변경한다. */
	UFUNCTION(BlueprintCallable, Category = "LM|Attack")
	void SetAttackRecovery(bool bNewRecovery);

	/** 이 공격이 현재 취소 가능한 마무리 구간에 있는지 반환한다. */
	UFUNCTION(BlueprintPure, Category = "LM|Attack")
	bool IsInAttackRecovery() const;
	
	/** 검 판정을 연결할 공격에 지정하는 기본 피해와 판정 설정이다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Attack")
	TObjectPtr<ULMAttackData> AttackData;

	/** 실제 착지 이벤트를 받아 이번 낙하 공격의 범위 피해를 한 번 적용한다. */
	UFUNCTION(BlueprintCallable, Category = "LM|Attack|Landing")
	void ApplyLandingAreaDamage(const FGameplayEventData& LandingEvent);

	/** 낙하 범위 공격의 피해량, 벽 검사 채널과 디버그 표시를 지정한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Attack|Landing")
	TObjectPtr<ULMAttackData> LandingAttackData;

	/** 착지 지점을 중심으로 하는 원형 공격 범위의 반경이다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Attack|Landing", meta = (ClampMin = "1.0", Units = "cm"))
	float LandingDamageRadius = 250.0f;

	/** 착지 높이 위아래의 허용 거리이며 전체 판정 높이는 이 값의 두 배다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Attack|Landing", meta = (ClampMin = "1.0", Units = "cm"))
	float LandingDamageHalfHeight = 100.0f;
	
	/** 이전 검 판정을 정리한 뒤 현재 공격 몽타주를 지정한 섹션으로 이동한다. */
	UFUNCTION(BlueprintCallable, Category = "LM|Attack")
	void JumpAttackMontageSection(FName SectionName);

	// 준비 취소와 분리하여 첫 특수타격의 전환 조건과 1회 소비를 함께 처리한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Special")
	bool TryStartSpecialAttack(FName SectionName);

	// BP의 새 준비 진입 분기에서만 검사하며 기존 Q 취소는 막지 않는다.
	UFUNCTION(BlueprintPure, Category = "LM|Special")
	bool HasFullSpecialCharge() const;

	// 이번 콤보의 준비 입력 창이 바뀔 때 HUD에 현재 조건을 전달한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Special")
	void SetSpecialPrepareWindow(bool bOpen);
	
	/** 지정한 섹션에서만 지상 평타 접근을 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Attack|Approach")
	TArray<FName> MeleeApproachSections;

	// 지정한 섹션에서는 원본 돌진 모션을 유지하며 적 몸체만 통과한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Attack|Pass Move")
	TArray<FName> PassMoveSections;

	// 특수 대기에서는 포커스를 유지한 채 이번 타의 임시 충돌만 복구한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Attack")
	void EndAttackTravel();

	// 강공격의 준비 후퇴·전진·복귀를 환경 충돌에 맞춰 보정한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Attack|Round Trip")
	bool bUseRoundTripMove = false;

	// 공격 시작 위치에서 가장 멀리 전진할 거리다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Attack|Round Trip", meta = (ClampMin = "0.0", Units = "cm"))
	float RoundTripDistance = 623.428f;

	// 원본 모션의 준비 후퇴 거리이며 뒤쪽 장애물에도 맞춰 줄인다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Attack|Round Trip", meta = (ClampMin = "0.0", Units = "cm"))
	float RoundTripWindupDistance = 140.893f;

private:
	// 이 공격이 등록한 이름과 타격 때 고정할지 여부를 함께 보관한다.
	TMap<FName, bool> AttackWarpTargets;

	// 종료·취소·몽타주 교체 때 이 공격이 등록한 목표만 워핑 컴포넌트에서 지운다.
	void ClearAttackWarpTargets();

	// 기존 일반 섹션 이동과 특수 첫 타격이 같은 전환 검증을 사용한다.
	bool TryJumpAttackSection(FName SectionName, bool bSpendSpecialCharge);

	// 같은 GA 실행의 첫 특수타격에서만 소비하며 다음 실행 때 초기화한다.
	bool bSpecialChargeSpent = false;

	// 열린 패링 창과 이 공격에서 기록한 몽타주 재생을 비운다.
	void ResetParryState();

	// 현재 몽타주가 기록해 둔 공격 재생과 일치하는지 확인한다.
	bool HasActiveParryMontage(const UAnimInstance& AnimToCheck, const UAnimMontage& MontageToCheck) const;

	// 재생 ID와 ANS 배치를 같이 보관해 이전 재생이나 타의 알림과 구별한다.
	TWeakObjectPtr<UAnimInstance> ParryAnim;
	int32 ParryMontageId = INDEX_NONE;
	TWeakObjectPtr<const UAnimNotifyState> OpenParryWindow;

	// 열린 창마다 첫 유효 타격에 한 번만 사용한다.
	bool bParryWindowUsed = false;

	/** 몽타주가 끝까지 재생되면 공격을 정상 종료한다. */
	UFUNCTION()
	void HandleAttackMontageCompleted();
	
	/** 몽타주 실행 실패나 중단을 취소된 공격 종료로 처리한다. */
	UFUNCTION()
	void HandleAttackMontageAborted();

	/** 현재 공격 몽타주에서 발생한 회복 시작 알림만 처리한다. */
	UFUNCTION()
	void HandleRecoveryBegin(FGameplayEventData Payload);

	/** 현재 공격이 회복 중일 때만 취소 요청을 받아들인다. */
	UFUNCTION()
	void HandleRecoveryCancel(FGameplayEventData Payload);
	
	/** 현재 공격 실행에 속한 검 판정 Task다. */
	UPROPERTY(Transient)
	TObjectPtr<ULMAbilityTaskWeaponHitTrace> WeaponHitTraceTask;
	
	/** 현재 공격의 검 판정을 종료하고 보관 중인 참조를 비운다. */
	void StopWeaponHitTrace();

	/** 이 능력이 회복 태그를 추가했는지 기록하여 중복 추가·제거를 방지한다. */
	bool bInAttackRecovery = false;

	/** 같은 공격 실행에서 착지 피해가 중복 처리되지 않게 한다. */
	bool bLandingDamageApplied = false;

	/** 피격 콜백에서 같은 능력이 재시작되어도 이전 범위 검사를 이어가지 않게 한다. */
	uint32 LandingDamageRun = 0;

	// 같은 특수 연속 공격의 복귀 방향에만 쓴다. 현재 포커스 후보로 강제 등록하지 않는다.
	TWeakObjectPtr<ALMBaseCharacter> PassReturnTarget;

	// 공격 종류에 맞는 이동과 공통 포커스를 준비하며 왕복 준비 실패를 알린다.
	bool PrepareAttackMovement(UAnimMontage* Montage, FName SectionName);

	// 이 공격이 소유한 접근·왕복 이동·공통 포커스를 해제한다.
	void FinishAttackMovement();
};
