#pragma once

#include "CoreMinimal.h"
#include "LMAbilitySystem/LMAbilitySet.h"
#include "LMCharacter/LMBaseCharacter.h"
#include "Components/SkinnedMeshComponent.h"
#include "LMQTE/LMQTETypes.h"
#include "UObject/SoftObjectPtr.h"
#include "LMBossMonsterCharacter.generated.h"

struct FLMBossAttackPattern;
struct FStreamableHandle;
class UAbilitySystemComponent;
class ALMBossMonsterCharacter;
class ALMPlayerCameraManager;
class ALMPlayerCharacter;
class ULevelSequence;
class ULevelSequencePlayer;
class ULMAttackData;
class ULMAbilitySystemComponent;
class ULMAttackAbility;
class ULMCombatAttributeSet;

class ULMQTEComponent;
class ULMQTEWidget;
class ULMRuntimeRhythmWidget;

// 시퀀서 이벤트 키 하나의 이름과 입력, 화면 위치 및 판정이다.
USTRUCT(BlueprintType)
struct LUMIA_API FLMBossPhaseInputResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "LM|Boss|Phase")
	FName GateName;

	UPROPERTY(BlueprintReadOnly, Category = "LM|Boss|Phase")
	FGameplayTag InputTag;

	UPROPERTY(BlueprintReadOnly, Category = "LM|Boss|Phase")
	FVector2D ScreenPosition = FVector2D(0.5, 0.5);

	UPROPERTY(BlueprintReadOnly, Category = "LM|Boss|Phase")
	ELMQTEResult Result = ELMQTEResult::Cancelled;
};

// 보스의 근접 공격 실행이 끝나면 실행 번호와 성공 여부를 알린다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLMOnBossMeleeFinished, int64, Run, bool, bSucceeded);

// 최종 사망 처리가 끝나면 사망한 보스를 알린다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLMOnBossDied, ALMBossMonsterCharacter*, Boss);

// StateTree가 시작한 근접 공격 한 번의 진행 상태다.
UENUM(BlueprintType)
enum class ELMBossMonsterMeleeResult : uint8
{
	Running,
	Succeeded,
	Failed
};

// 시길룸의 전투 능력을 소유하고 전용 StateTree의 근접 공격 요청을 처리한다.
UCLASS()
class LUMIA_API ALMBossMonsterCharacter : public ALMBaseCharacter
{
	GENERATED_BODY()

public:
	// 시길룸의 전투 컴포넌트와 기본 진영을 설정한다.
	ALMBossMonsterCharacter();

	// 페이즈 전환 중 보스 몸체에 컨트롤러 회전을 적용하지 않는다.
	virtual void FaceRotation(FRotator NewControlRotation, float DeltaTime = 0.0f) override;

	// 보스 그로기의 남은 시간도 느려진 애니메이션 속도에 맞춘다.
	virtual void SetParryTimeScale(float TimeScale) override;

	// 이동 가능한 보스에 StateTree가 선택한 보행 또는 추격 속도를 적용한다.
	bool TrySetApproachSpeed(bool bChase);

	// 전투 박스의 대상을 기억하고 BP가 사용할 조준 대상과 자동 추적 여부를 돌려준다.
	UFUNCTION(BlueprintCallable, Category = "LM|Boss")
	ALMPlayerCharacter* ResolveCombatTarget(ALMPlayerCharacter* Player, bool& bTrackPlayer);

	// 빙의나 모드 전환 후 마지막으로 전투 박스가 전달한 대상을 다시 적용한다.
	UFUNCTION(BlueprintPure, Category = "LM|Boss")
	ALMPlayerCharacter* GetEncounterTarget() const;

	// 사망한 교전 플레이어의 재도전 전에 보스를 최초 배치와 1페이즈로 복구한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Boss")
	bool ResetForRetry(ALMPlayerCharacter* DeadPlayer);

	// 현재 보스의 공격 세트가 실제로 부여한 패턴을 반환한다.
	UFUNCTION(BlueprintPure, Category = "LM|Boss|PIE", meta = (DevelopmentOnly))
	TArray<TSubclassOf<ULMAttackAbility>> GetAssignedAttackPatterns() const;

	// 테스트 플레이어가 새 몸체로 교체되어도 직접 끌 때까지 자동 전투를 멈춘다.
	UFUNCTION(BlueprintPure, Category = "LM|Boss|PIE", meta = (DevelopmentOnly))
	bool IsPatternTestMode() const { return !PatternTestPlayer.IsExplicitlyNull(); }

	// PIE에서 테스트할 플레이어를 지정하며 빈 대상을 전달하면 자동 전투로 복귀한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Boss|PIE", meta = (DevelopmentOnly))
	void SetPatternTestPlayer(ALMPlayerCharacter* Player);

	// PIE에서 선택한 능력을 테스트 플레이어에게 한 번 시전한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Boss|PIE", meta = (DevelopmentOnly))
	bool PlayTestPattern(ALMPlayerCharacter* Player, TSubclassOf<ULMAttackAbility> AttackClass);

	// 거리별 일반기 또는 예약된 궁극기를 선택해 StateTree 실행 태스크에 전달한다.
	bool SelectAttackPattern(ALMPlayerCharacter* _TargetPlayer, const TArray<FLMBossAttackPattern>& NormalPatterns, TSubclassOf<ULMAttackAbility> UltimateClass);

	// 실제 몽타주가 열린 공격만 패턴 사용 기록에 반영한다.
	void OnPatternMontageStarted(FGameplayAbilitySpecHandle Handle, TSubclassOf<ULMAttackAbility> AttackClass);

	// 타격창이나 지연 타격이 원래 공격 실행을 식별할 번호를 반환한다.
	int64 GetPatternRun(FGameplayAbilitySpecHandle Handle) const;

	// 해당 실행에서 비롯한 피해를 기존 GAS 경로로 전달한다.
	void ApplyPatternHit(int64 Run, ALMBaseCharacter* Receiver, const ULMAttackData* AttackData, const FHitResult& Hit);

	// 실제 피해 처리자가 확정한 플레이어 HP 감소를 일반기 적중 수에 반영한다.
	void RecordDamageDealt(const ALMBaseCharacter* Receiver);

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "LM|Boss|Pattern")
	TSubclassOf<ULMAttackAbility> SelectedAttack;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "LM|Boss|Pattern")
	int32 NormalHitCount = 0;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "LM|Boss|Pattern")
	bool bUltimatePending = false;

	// 공격을 시작하면 실행 번호를 반환하고, 시작할 수 없으면 0을 반환한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Boss")
	int64 TryStartMelee(ALMPlayerCharacter* _TargetPlayer, TSubclassOf<ULMAttackAbility> _AttackClass);

	// 이번 공격의 진행 상태를 반환하며, 지난 실행 번호는 실패로 처리한다.
	UFUNCTION(BlueprintPure, Category = "LM|Boss")
	ELMBossMonsterMeleeResult ReadMeleeResult(int64 _Run) const;

	// StateTree를 이탈하는 Task가 시작한 공격만 취소한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Boss")
	void StopMelee(int64 _Run);

	// 이번 공격을 기다리는 BP 태스크에 종료 결과를 전달한다.
	UPROPERTY(BlueprintAssignable, Category = "LM|Boss")
	FLMOnBossMeleeFinished OnMeleeFinished;

	// 타겟과 AI 빙의를 해제한 뒤 후속 처리를 시작할 수 있게 알린다.
	UPROPERTY(BlueprintAssignable, Category = "LM|Boss")
	FLMOnBossDied OnBossDied;

	// 능력 부여가 끝나면 BP에서 트리 시작 조건을 다시 확인할 수 있게 알린다.
	UFUNCTION(BlueprintImplementableEvent, Category = "LM|Boss")
	void OnCombatReady();

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "LM|Boss")
	bool bCombatReady = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Boss", meta = (ClampMin = "1.0", Units = "cm"))
	float MeleeRange = 200.0f;

	// 보스의 HP가 감소한 접점에서 재생한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Boss|Effects")
	FLMBossCombatFeedback HitFeedback;

protected:
	// 보스 피격 소리와 이펙트도 공격 연출과 함께 읽는다.
	virtual void CollectFeedbackPaths(TArray<FSoftObjectPath>& Paths) const override;

	// 시길룸을 ASC에 연결하고 공격 세트를 부여한다.
	virtual void BeginPlay() override;

	// 플레이어가 보스의 공격을 패링하면 이동과 공격을 중단하고 그로기를 시작한다.
	virtual void ReceiveParryReaction(ALMBaseCharacter* Parrier) override;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss|Movement", meta = (ClampMin = "1", Units = "cm/s"))
	float WalkSpeed = 300.0f;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss|Movement", meta = (ClampMin = "1", Units = "cm/s"))
	float ChaseSpeed = 600.0f;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss|Reaction", meta = (ClampMin = "0.1", Units = "s"))
	float ParryGroggySeconds = 2.0f;

	// 실행 중인 공격과 이 몸체가 부여한 능력을 정리한다.
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// 부여 여부, 활성 실행, GAS 발동 조건을 검사한다.
	FGameplayAbilitySpecHandle FindReadyAttack(TSubclassOf<ULMAttackAbility> AttackClass) const;

	// 자동·수동 요청 모두 같은 GAS 실행과 종료 처리를 사용한다.
	int64 StartMelee(ALMPlayerCharacter* _TargetPlayer, TSubclassOf<ULMAttackAbility> _AttackClass, bool bManual);

	// 최초 예약 시 이동 중인 StateTree에 재선택 이벤트를 보낸다.
	void ReserveUltimate();

	// 영역 진입 전과 페이즈 전환 중에는 일반 전투 피해를 받지 않는다.
	virtual float ChangeIncomingDamage(const FGameplayEffectSpec& Spec, float RequestedDamage, float OldHealth, float MaximumHealth, bool& bAllowCritical) override;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss|Pattern", meta = (ClampMin = "0", Units = "cm"))
	double NearAttackDistance = 488.55;

	TWeakObjectPtr<ALMPlayerCharacter> EncounterPlayer;
	FTransform RetryPose;
	TWeakObjectPtr<ALMPlayerCharacter> PatternTestPlayer;
	TSubclassOf<ULMAttackAbility> LastCastAttack;
	TSubclassOf<ULMAttackAbility> PhaseUltimate;
	TSet<int64> UncreditedNormals;
	int64 DamageRun = 0;
	int64 LastDiscardedRun = 0;
	bool bPatternStarted = false;
	bool bUsedHealthThreshold = false;

	// 같은 실행의 종료 결과를 한 번만 기록하고 구독을 해제한다.
	bool FinishMelee(int64 _Run, ELMBossMonsterMeleeResult _Result);

	UPROPERTY(VisibleAnywhere, Category = "LM|Boss")
	TObjectPtr<ULMAbilitySystemComponent> BossASC;

	UPROPERTY(VisibleAnywhere, Category = "LM|Boss")
	TObjectPtr<ULMCombatAttributeSet> BossAttributes;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss")
	TObjectPtr<ULMAbilitySet> AttackSet;

	UPROPERTY(Transient)
	FLMAbilitySetGrantedHandles GrantedAttacks;

	// 피격 반응과 체력 소진에 따른 페이즈 전환 또는 사망을 처리한다.
	void OnBossDamaged(float ActualDamage, bool bHealthDepleted);

	// 세 번째 패링은 QTE가 끝난 시점부터 성공한 노트 수만큼 그로기를 연장한다.
	void HoldParryRhythmGroggy(int32 SuccessfulNotes);

	// 이번 패링이 소유한 기절 태그와 타이머만 정리한다.
	void EndParryGroggy();

	// 세 번째 패링에서 플레이어 입력과 선택한 시퀀스를 함께 연다.
	bool StartParryRhythm(ALMPlayerCharacter* ParryingPlayer);

	// 시퀀스가 준비되면 세 번째 패링을 이어가고 입력을 열 수 없으면 그로기를 복구한다.
	void ContinueThirdParry(TWeakObjectPtr<ALMPlayerCharacter> ParryingPlayer);

	// 이번 보스가 소유한 입력과 시퀀스만 닫고 다음 세 번의 패링을 준비한다.
	void ClearParryRhythm();

	// 자연 종료와 외부 중단을 현재 리듬 요청에 전달한다.
	UFUNCTION()
	void HandleParrySequenceEnded(ULevelSequence* Sequence, bool bCompleted);

	// 이번 요청에서 맞힌 노트로 그로기 시간을 정하고 정상 종료 시 특수기 피해를 적용한다.
	UFUNCTION()
	void HandleParryRhythmFinished(int32 RequestId, ELMQTEResult Result, int32 SuccessfulNotes, int32 TotalNotes);

	// 시퀀스가 비어 있으면 같은 악보를 화면에서 독립 재생한다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss|Parry Rhythm")
	TSoftObjectPtr<ULevelSequence> ParryRhythmSequence;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss|Parry Rhythm")
	TSubclassOf<ULMRuntimeRhythmWidget> ParryRhythmWidget;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss|Parry Rhythm")
	FLMRhythmQTESettings ParryRhythmSettings;

	// 패링 특수기의 기본 피해와 명중 효과를 지정한다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss|Parry Rhythm")
	TObjectPtr<ULMAttackData> ParryRhythmAttackData;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "LM|Boss|Parry Rhythm")
	int32 ParryCount = 0;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "LM|Boss|Parry Rhythm")
	int32 ParryRhythmRequestId = INDEX_NONE;

	TSharedPtr<FStreamableHandle> ParrySequenceLoad;
	TWeakObjectPtr<ULMQTEComponent> ParryRhythmQTE;
	TWeakObjectPtr<ALMPlayerCameraManager> ParryRhythmCamera;
	TWeakObjectPtr<ULevelSequencePlayer> ParryRhythmSequencePlayer;

	FTimerHandle GroggyTimer;
	FDelegateHandle DamageHandle;
	bool bParryGroggy = false;
	int64 MeleeRun = 0;
	ELMBossMonsterMeleeResult MeleeResult = ELMBossMonsterMeleeResult::Failed;
	FGameplayAbilitySpecHandle ActiveAttack;
	FDelegateHandle EndedHandle;
	EVisibilityBasedAnimTickOption BeforeAttackAnimTick = EVisibilityBasedAnimTickOption::AlwaysTickPose;

public:
	// 첫 체력이 소진된 뒤 전환 시퀀스와 그 입력을 처리하는 동안 참이다.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "LM|Boss|Phase")
	bool bInPhaseBreak = false;

	// 두 번째 체력을 시작한 뒤에는 1페이즈 패턴과 입력을 다시 열지 않는다.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "LM|Boss|Phase")
	bool bInPhaseTwo = false;

	// Boss 바인딩의 이벤트 키에서 디렉터의 Player와 이 차례의 입력 및 화면 좌표(0~1)를 전달한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Boss|Phase", meta = (DisplayName = "Open QTE Gate"))
	void OpenQTEGate(ULevelSequencePlayer* SourcePlayer, FName GateName, UPARAM(meta = (Categories = "LM.InputTag")) FGameplayTag InputTag, FVector2D ScreenPosition = FVector2D(0.5, 0.5));

	// 이번 전환에서 성공 또는 실패가 확정된 키만 호출 순서대로 반환한다.
	UFUNCTION(BlueprintPure, Category = "LM|Boss|Phase")
	TArray<FLMBossPhaseInputResult> GetPhaseInputResults() const;

	// 시퀀스가 재개되기 전에 이 키의 성공 또는 실패에 맞는 연출을 재생한다.
	UFUNCTION(BlueprintImplementableEvent, Category = "LM|Boss|Phase")
	void OnPhaseInputResolved(FName GateName, ELMQTEResult Result);

	// 보스 체력을 복구한 뒤 2페이즈 시작을 알린다.
	UFUNCTION(BlueprintImplementableEvent, Category = "LM|Boss|Phase")
	void OnPhaseTwoStarted();

private:
	// Boss 바인딩에 이벤트 키를 배치한 전환 연출이다. 비어 있으면 바로 2페이즈를 시작한다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss|Phase")
	TObjectPtr<ULevelSequence> PhaseSequence;

	// 각 이벤트 키에서 플레이어가 눌러야 할 키를 표시하는 Press 위젯이다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss|Phase")
	TSubclassOf<ULMQTEWidget> PhasePressWidget;

	// 시퀀스가 일시정지된 동안 각 키를 입력할 수 있는 실제 시간이다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss|Phase", meta = (ClampMin = "0.01", Units = "s"))
	float PhaseInputSeconds = 1.2f;

	// 검 대치 마커에서 성공할 때까지 열어 두는 연타 창의 키와 게이지 설정이다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Boss|Phase")
	FLMQTEConfig BladeClashQTE;

	// 이번 보스가 요청한 입력 창만 취소하거나 결과를 받을 수 있도록 보관한다.
	TWeakObjectPtr<ULMQTEComponent> PhaseQTE;
	TWeakObjectPtr<ALMPlayerCameraManager> PhaseCamera;
	TWeakObjectPtr<ULevelSequencePlayer> PhaseSequencePlayer;
	TWeakObjectPtr<UAbilitySystemComponent> PhasePlayerAbilities;
	int32 PhaseRequestId = INDEX_NONE;

	// 같은 프레임에 전달된 여러 키도 순서대로 판정한다. 앞쪽의 완료된 항목만 BP에 공개한다.
	UPROPERTY(Transient)
	TArray<FLMBossPhaseInputResult> PhaseInputs;
	int32 ResolvedPhaseInputs = 0;
	bool bNeedsBladeClash = false;
	bool bPhaseSequenceFinished = false;
	FTimerHandle PhaseSequenceStartTimer;

	// 첫 체력 소진 시 진행 중인 전투를 멈추고 페이즈 전환 시퀀스를 준비한다.
	void BeginPhaseBreak();

	// 실제 전투의 보스와 플레이어를 시퀀스에 연결한 뒤 재생한다.
	void StartPhaseSequence();

	// 현재 전환 시퀀스가 두 검이 맞닿는 프레임에 도착했을 때 연타 창을 연다.
	UFUNCTION()
	void HandleBladeClashPause();

	// 대기 중인 키를 차례로 열고, 시퀀스 재생까지 끝나면 2페이즈를 시작한다.
	void ContinuePhaseSequence();

	// 정상 종료와 외부 중단을 구분하고 마지막 프레임에 열린 입력까지 기다린다.
	UFUNCTION()
	void HandlePhaseSequenceEnded(ULevelSequence* Sequence, bool bFinished);

	// 현재 입력 요청의 성공, 시간 초과, 중단을 처리한다.
	UFUNCTION()
	void HandlePhasePrompt(int32 RequestId, ELMQTEResult Result);

	// 보스가 구독한 완료 알림과 보스 자신의 입력 요청만 정리한다.
	void ClearPhasePrompt();

	// 필수 연타를 아직 성공하지 못했으면 다시 기다리고 완료했으면 체력과 전투 AI를 복구한다.
	void TryEnterPhaseTwo();
};
