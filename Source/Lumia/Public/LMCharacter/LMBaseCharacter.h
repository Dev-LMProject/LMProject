#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "GameplayCueInterface.h"
#include "UObject/SoftObjectPtr.h"
#include "LMBaseCharacter.generated.h"

class UAnimMontage;
class ULMAbilitySystemComponent;
class ULMAttackData;
class UGameplayEffect;
class UMotionWarpingComponent;
class USkeletalMeshComponent;
class UNiagaraSystem;
class USoundBase;

struct FGameplayTag;
struct FGameplayEffectSpec;
struct FLMTraceSocketPair;
struct FStreamableHandle;

// 기존 보스 BP에 저장된 구조체 이름을 유지하면서 모든 공격자가 같은 선택 슬롯을 쓴다.
USTRUCT(BlueprintType, meta = (DisplayName = "LM Combat Feedback"))
struct LUMIA_API FLMBossCombatFeedback
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LM|Combat|Effects", meta = (ToolTip = "한 번 재생하고 끝나는 사운드를 지정합니다."))
	TSoftObjectPtr<USoundBase> Sound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LM|Combat|Effects", meta = (DisplayName = "Niagara Effect", ToolTip = "재생이 끝나면 자동으로 종료되는 Niagara System을 지정합니다."))
	TSoftObjectPtr<UNiagaraSystem> Effect;

	// 지정된 사운드와 Niagara만 중복 없이 프리로드 목록에 넣는다.
	void AddAssetPaths(TArray<FSoftObjectPath>& Paths) const;
};

/** 전투 진영을 구분하며 중립 대상은 자동 적대 관계에서 제외한다. */
UENUM(BlueprintType)
enum class ELMCombatTeam : uint8
{
	Neutral,
	Player,
	Enemy
};

/** ASC의 소유 위치와 캐릭터 종류에 관계없이 GAS 연결, 행동 제한, 공통 피해 접수를 관리한다. */
UCLASS(Abstract)
class LUMIA_API ALMBaseCharacter : public ACharacter, public IAbilitySystemInterface, public IGameplayCueInterface
{
	GENERATED_BODY()

public:
	/** 파생 클래스가 기본 이동 컴포넌트 클래스를 지정할 수 있도록 생성 정보를 받는다. */
	ALMBaseCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	
	/** 캐릭터가 참조 중인 ASC를 GAS 인터페이스로 제공한다. */
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	// 타격창의 실제 공격 데이터를 키로 사용하고 이펙트와 소리는 각각 비울 수 있다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Combat|Effects")
	TMap<TObjectPtr<ULMAttackData>, FLMBossCombatFeedback> AttackFeedback;

	// 실제 타격창의 소켓과 공격 데이터를 담아 선택한 연출의 단발 GameplayCue를 보낸다.
	void ExecuteAttackCue(FGameplayTag CueTag, const ULMAttackData* HitData, USkeletalMeshComponent* StrikeMesh);

	// 패링 대상의 배율을 바꾸며 파생 몬스터는 반응 타이머도 같은 속도로 맞춘다.
	virtual void SetParryTimeScale(float TimeScale);
	
	/**
	 * 공격자 정보를 보존해 이 피격자의 ASC에 피해를 적용하고 HP 계산은 AttributeSet에 맡긴다.
	 * 플레이어·일반 몬스터·보스가 공유하며, HP 소진 이후의 사망·무력화 정책은 각 캐릭터가 결정한다.
	 * @param DamageSource 공격한 캐릭터의 현재 Avatar다. 무기나 PlayerState가 아니며 기존 BP 핀 이름은 유지한다.
	 * @param AttackData 기본 피해를 읽을 공유 공격 데이터다. 이 함수에서 수정하지 않는다.
	 * @param HitResult 공격 판정에서 얻은 충돌 결과다. 액터 정보가 있으면 피해 Context에 보관한다.
	 */
	UFUNCTION(BlueprintCallable, Category = "LM|Combat", meta = (AutoCreateRefTerm = "HitResult"))
	void ReceiveCombatDamage(AActor* DamageSource, const ULMAttackData* AttackData, const FHitResult& HitResult);

	// 공격자의 현재 전투 정책에 맞는 DA 기본 피해를 읽는다.
	virtual float GetAttackDamage(const ULMAttackData* AttackData) const;

	// 유효한 원래 피해를 캐릭터별 규칙에 맞게 바꾸며 기본 캐릭터는 그대로 받는다.
	virtual float ChangeIncomingDamage(const FGameplayEffectSpec& DamageSpec, float RequestedDamage, float OldHealth, float MaximumHealth, bool& bAllowCritical);

	// 피해 계산이 끝난 뒤 예약된 반응을 처리하며 실제 HP 감소가 0인 보호도 포함한다.
	virtual void FinishCombatDamage();
	
	/** 두 캐릭터가 전투상 적대 관계인지 확인한다. */
	bool IsHostileTo(const ALMBaseCharacter* Other) const;
	
	/** 접근 대상으로 선택할 수 있는 살아 있는 적인지 확인한다. */
	bool CanBeAttackTargetFor(const ALMBaseCharacter* Attacker) const;
	
	/** 피해를 받을 수 있는 살아 있는 적인지 확인한다. */
	bool CanReceiveAttackFrom(const ALMBaseCharacter* Attacker) const;
	
	/** 현재 몸체의 ASC·체력·사망 상태를 확인한다. */
	UFUNCTION(BlueprintPure, Category = "LM|Combat")
	bool IsAliveForCombat() const;

	// 몽타주 첫 슬롯의 소켓 접촉점을 원본 루트 모션으로 평가하고 워프 종료 시 발 기준 오프셋을 반환한다.
	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "LM|Combat|Motion Warping")
	bool TryCalculateMotionWarpingOffset(const UAnimMontage* Montage, const USkeletalMeshComponent* SocketMesh, FName StartSocket, FName EndSocket, float WarpEndTime, float ContactTime, float ContactFraction, FVector& OutOffset) const;

	// 타격 판정과 워프가 같은 본체 또는 포즈를 공유하는 무기 메시의 소켓을 사용하게 한다.
	USkeletalMeshComponent* FindTraceSocketMesh(TConstArrayView<FLMTraceSocketPair> SocketPairs) const;

	// 이름에 해당하는 워프 목표를 대상의 위치와 접촉 오프셋으로 계속 갱신한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Combat|Motion Warping")
	bool FollowWarpTarget(FName _TrackedWarpTargetName, AActor* _WarpAimActor, FVector _WarpContactOffset);

	// 해당 이름을 추적 중이면 마지막 위치와 회전을 확정하고 추적을 끝낸다.
	UFUNCTION(BlueprintCallable, Category = "LM|Combat|Motion Warping")
	void LockWarpTarget(FName TargetName);

	// 조준 연출에서 현재 추적하는 워프를 식별한다. 위치를 고정하면 None이다.
	UPROPERTY(Transient, BlueprintReadOnly, Category = "LM|Combat|Motion Warping")
	FName TrackedWarpTargetName = NAME_None;

	// 컨트롤러가 몸의 Yaw를 쓸 때 실제 회전 워프가 적용되는 동안만 양보한다.
	virtual void FaceRotation(FRotator NewControlRotation, float DeltaTime = 0.0f) override;

	// 이 캐릭터의 회피 GA가 재생할 몽타주다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Dodge")
	TObjectPtr<UAnimMontage> DodgeMontage;

protected:
	// 전투에 사용할 BP 연출을 캐릭터가 등장할 때 비동기로 읽는다.
	virtual void BeginPlay() override;

	// 몸체별로 지정된 공격과 추가 연출의 소프트 경로를 한 요청으로 모은다.
	virtual void CollectFeedbackPaths(TArray<FSoftObjectPath>& Paths) const;

	// 현재 Avatar가 받은 단발 Cue를 소켓 이펙트·공격음 또는 로컬 스캔음으로 재생한다.
	virtual void GameplayCueDefaultHandler(EGameplayCueEvent::Type EventType, const FGameplayCueParameters& Parameters) override;
	// 종류별 BP에서 설정하며 ASC 재연결 때 다시 채우지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Combat", meta = (ClampMin = "1", ClampMax = "100000"))
	int32 StartHealth = 100;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Critical", meta = (ClampMin = "0", ClampMax = "100"))
	int32 CriticalChance = 10;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Critical", meta = (ClampMin = "0", ClampMax = "100"))
	int32 CriticalStep = 5;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Critical", meta = (ClampMin = "1", ClampMax = "100"))
	int32 CriticalLimit = 10;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Critical", meta = (ClampMin = "100", ClampMax = "300"))
	int32 CriticalDamagePercent = 150;

	// 검증된 일반 타격 또는 지정 시연 Spec을 기존 Instant GE로 적용한다.
	bool ApplyCombatDamage(ALMBaseCharacter* DamageSource, float RequestedDamage, const ULMAttackData* AttackData, const FHitResult& HitResult, FGameplayTag SceneTag);

	// 이 캐릭터의 공격이 패링됐을 때 캐릭터별 반응을 처리한다.
	virtual void ReceiveParryReaction(ALMBaseCharacter* Parrier);

	// BP 기본값이 적용된 뒤 전투 진영에 맞는 몸체 채널을 한 번 설정한다.
	virtual void PostInitializeComponents() override;

	/** 캐릭터 종료 시 남은 GAS 연결을 해제하고 부모 종료 처리를 수행한다. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 착지 직전 속도를 보존하고 실제 착지 사건을 GAS에 한 번 전달한다. */
	virtual void Landed(const FHitResult& Hit) override;

	/** 파생 클래스가 선택한 소유자와 ASC를 현재 몸체에 연결한다. */
	void InitializeAbilitySystem(AActor* AbilityOwner, ULMAbilitySystemComponent* AbilitySystem);

	/** 자신이 등록한 구독과 현재 몸체의 실행만 정리한다. 능력 부여는 회수하지 않는다. */
	void DisconnectAbilitySystem();

	/** ActorInfo 준비 후 소유자별 초기화를 수행한다. 반복 호출될 수 있다. */
	virtual void OnAbilitySystemReady();

	/** 초기 연결·태그 변경·연결 해제 후 파생 클래스의 행동 정책을 갱신한다. */
	virtual void OnAbilitySystemTagsChanged();

	/** 이동 금지·사망·기절 태그에 의해 일반 이동이 제한되는지 반환한다. */
	bool IsMovementBlockedByAbilities() const;

	/** 능력이나 루트 모션이 일반 이동 대신 이동 제어를 맡고 있는지 반환한다. */
	bool IsMovementControlledByAbilities() const;
	
	/** 이 피격자의 IncomingDamage에 피해를 전달할 Instant GE다. HP 소진 이후의 반응은 결정하지 않는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="LM|Combat")
	TSubclassOf<UGameplayEffect> DamageEffectClass;
	
	/** 플레이어·일반 몬스터·보스가 같은 진영 판정 규칙을 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Combat")
	ELMCombatTeam CombatTeam = ELMCombatTeam::Neutral;
	
	/** 무력화나 전투 종료 시 접근 대상에서 제외할 수 있다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|Combat")
	bool bCanBeAttackTarget = true;

	/** 무적 상태에서 접근은 허용하면서 피해만 막을 수 있다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LM|Combat")
	bool bCanReceiveCombatDamage = true;

private:
	TSharedPtr<FStreamableHandle> CombatFeedbackLoad;

	// 컴포넌트가 루트 모션을 처리하기 직전에 대상 방향과 접촉 위치를 맞춘다.
	UFUNCTION()
	void RefreshWarpTarget(UMotionWarpingComponent* Warping);

	TWeakObjectPtr<AActor> WarpAimActor;
	FVector WarpContactOffset = FVector::ZeroVector;

#if WITH_DEV_AUTOMATION_TESTS
	// 실제 피해 경로 검사의 ASC 연결과 GE 설정만 허용한다.
	friend class FLMEliteCombatDamageTest;
	friend class FLMCombatDamagePathTest;
#endif

	/** 현재 Avatar의 태그 변경만 파생 클래스의 행동 정책에 전달한다. */
	void HandleAbilityTagChanged(FGameplayTag Tag, int32 NewCount);

	// 실제 소유자는 PlayerState 또는 파생 캐릭터이며, Base는 수명을 연장하지 않는다.
	TWeakObjectPtr<ULMAbilitySystemComponent> CachedAbilitySystem;
	FDelegateHandle AbilityTagChangedHandle;

	bool bInitializingAbilitySystem = false;
	bool bDisconnectingAbilitySystem = false;
	bool bCombatStatsInitialized = false;
};
