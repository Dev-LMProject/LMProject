#include "LMCharacter/LMBossMonsterCharacter.h"

#include "Abilities/GameplayAbilityTypes.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimStateMachineTypes.h"
#include "BrainComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LMAbilitySystem/LMAbilitySystemComponent.h"
#include "LMCharacter/LMPlayerCharacter.h"
#include "LMPlayer/LMPlayerController.h"
#include "LMCombat/LMAttackAbility.h"
#include "LMCombat/LMAttackData.h"
#include "LMCombat/LMCombatAttributeSet.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "LMUI/LMQTEWidget.h"
#include "LMUI/LMRuntimeRhythmWidget.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace
{
	const FName BossHitEvent(TEXT("BossHit"));
	const FName BossParriedEvent(TEXT("BossParried"));
	const FName BossBaseMachine(TEXT("BossBase"));
	const FName LocomotionState(TEXT("Locomotion"));

	// 리듬 QTE는 전부 놓쳐도 3초를 보장하고 맞힌 노트마다 0.5초씩 더한다.
	constexpr float GetParryRhythmGroggySeconds(int32 SuccessfulNotes)
	{
		return 3.0f + 0.5f * SuccessfulNotes;
	}
	static_assert(GetParryRhythmGroggySeconds(0) == 3.0f && GetParryRhythmGroggySeconds(1) == 3.5f && GetParryRhythmGroggySeconds(4) == 5.0f);
}

// 배치되거나 스폰된 시길룸에 AI가 빙의하도록 하고 몸체 수명의 전투 객체를 생성한다.
ALMBossMonsterCharacter::ALMBossMonsterCharacter()
{
	CombatTeam = ELMCombatTeam::Enemy;
	GetCapsuleComponent()->PrimaryComponentTick.bStartWithTickEnabled = false;
	static ConstructorHelpers::FClassFinder<ULMQTEWidget> PressWidget(TEXT("/Game/UI/LMQTE/WBP_LM_QTEPress"));
	PhasePressWidget = PressWidget.Class;
	// 검 대치는 점프와 같은 물리 키를 사용하고 공용 연타 위젯에 진행도를 표시한다.
	static ConstructorHelpers::FClassFinder<ULMQTEWidget> MashWidget(TEXT("/Game/UI/LMQTE/WBP_LM_QTEMash"));
	BladeClashQTE.InteractionTag = LMGameplayTags::QTE_Interaction_Mash;
	BladeClashQTE.MashKey = EKeys::SpaceBar;
	BladeClashQTE.MashGainPerPress = 0.125f;
	BladeClashQTE.MashDecayPerSecond = 0.08f;
	BladeClashQTE.TimeLimit = 5.0f;
	BladeClashQTE.WidgetClass = MashWidget.Class;
	static ConstructorHelpers::FClassFinder<ULMRuntimeRhythmWidget> RhythmWidget(TEXT("/Game/UI/LMQTE/WBP_LM_QTERhythm"));
	ParryRhythmWidget = RhythmWidget.Class;
	ParryRhythmSequence = FSoftObjectPath(TEXT("/Game/_Sequence/LS_LM_BossParryQTE.LS_LM_BossParryQTE"));
#if WITH_EDITOR
	// 코드에서 지정한 기본 시퀀스도 쿠커가 수집할 수 있도록 경로만 등록한다.
	if (HasAnyFlags(RF_ClassDefaultObject))
		ParryRhythmSequence.ToSoftObjectPath().PostLoadPath(nullptr);
#endif
	static ConstructorHelpers::FObjectFinder<ULMAttackData> RhythmAttackData(TEXT("/Game/LMCharacter/LMPlayer/Data/LMAttackData/DA_LM_PlayerParryRhythmHit.DA_LM_PlayerParryRhythmHit"));
	ParryRhythmAttackData = RhythmAttackData.Object;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	BossASC = CreateDefaultSubobject<ULMAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	BossASC->SetIsReplicated(false);
	BossAttributes = CreateDefaultSubobject<ULMCombatAttributeSet>(TEXT("CombatAttributes"));
}

// 보스가 피해를 받았을 때 쓸 전용 연출도 공격과 같은 요청으로 읽는다.
void ALMBossMonsterCharacter::CollectFeedbackPaths(TArray<FSoftObjectPath>& Paths) const
{
	Super::CollectFeedbackPaths(Paths);
	HitFeedback.AddAssetPaths(Paths);
}

// 공통 ASC 연결이 끝나면 보스 BP가 지정한 능력을 부여하고 준비를 알린다.
void ALMBossMonsterCharacter::BeginPlay()
{
	Super::BeginPlay();
	InitializeAbilitySystem(this, BossASC.Get());
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	if (!HasAuthority()) return;

	// 몸체의 속성이 연결되고 공격 세트가 지정된 경우에만 전투를 시작한다.
	const bool bHasOwnAttributes = IsValid(BossASC.Get()) && IsValid(BossAttributes.Get()) && GetAbilitySystemComponent() == BossASC.Get() && BossASC->GetSet<ULMCombatAttributeSet>() == BossAttributes.Get();
	if (!ensureMsgf(bHasOwnAttributes, TEXT("%s: Combat attributes are unavailable."), *GetName()))
		return;
	if (!ensureMsgf(IsValid(AttackSet.Get()), TEXT("%s: Assign an Attack Set in the boss Blueprint."), *GetName()))
		return;

	DamageHandle = BossAttributes->OnDamageApplied.AddUObject(this, &ALMBossMonsterCharacter::OnBossDamaged);
	AttackSet->GiveAbilities(BossASC.Get(), this, GrantedAttacks);
	bCombatReady = !GrantedAttacks.Handles.IsEmpty();
	if (!bCombatReady) return;

	// 재도전 시 보스가 이동하기 전의 배치 위치와 방향을 복원한다.
	RetryPose = GetActorTransform();

	// 보스가 있는 월드에서만 미리 읽고, 전투가 끝날 때까지 핸들로 시퀀스를 보관한다.
	if (!ParryRhythmSequence.IsNull())
		ParrySequenceLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(ParryRhythmSequence.ToSoftObjectPath());
	OnCombatReady();
}

// 사망한 플레이어에게 연결된 전투를 닫고 보스를 첫 교전 직전 상태로 돌린다.
bool ALMBossMonsterCharacter::ResetForRetry(ALMPlayerCharacter* DeadPlayer)
{
	UWorld* RetryWorld = GetWorld();
	if (!HasAuthority() || !bCombatReady || !IsValid(DeadPlayer) || EncounterPlayer.Get() != DeadPlayer || DeadPlayer->IsAliveForCombat()
		|| !RetryWorld || RetryWorld->bIsTearingDown || IsActorBeingDestroyed() || RetryPose.ContainsNaN()
		|| !IsValid(BossASC.Get()) || !IsValid(BossAttributes.Get()) || BossASC->GetAvatarActor() != this
		|| BossASC->HasMatchingGameplayTag(LMGameplayTags::State_Dead))
	{
		return false;
	}

	// 종료 콜백이 새 공격이나 페이즈 전환을 시작하지 못하게 교전을 먼저 닫는다.
	bCombatReady = false;
	bInPhaseBreak = false;
	bInPhaseTwo = false;
	LastDiscardedRun = MeleeRun;
	EncounterPlayer.Reset();
	AAIController* BossController = Cast<AAIController>(GetController());
	if (IsValid(BossController))
	{
		if (UBrainComponent* Brain = BossController->FindComponentByClass<UBrainComponent>())
			Brain->StopLogic(TEXT("Sigillum retry"));
		BossController->StopMovement();
		BossController->ClearFocus(EAIFocusPriority::Gameplay);
	}

	ClearParryRhythm();
	ClearPhasePrompt();
	EndParryGroggy();
	StopMelee(MeleeRun);
	const FGameplayTagContainer AttackFilter(LMGameplayTags::Ability_Attack);
	BossASC->CancelAbilities(&AttackFilter);
	if (ALMPlayerController* PlayerController = Cast<ALMPlayerController>(DeadPlayer->GetController()))
		PlayerController->SetCombatActive(this, false);

	// 다음 전투는 1페이즈부터 시작하되 이전 공격 번호는 다시 사용하지 않는다.
	bUsedHealthThreshold = false;
	bUltimatePending = false;
	NormalHitCount = 0;
	UncreditedNormals.Reset();
	SelectedAttack = nullptr;
	LastCastAttack = nullptr;
	PhaseUltimate = nullptr;
	bPatternStarted = false;
	MeleeResult = ELMBossMonsterMeleeResult::Failed;
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
		Anim->ClearTransitionEvents(BossHitEvent);

	UCharacterMovementComponent* BossMovement = GetCharacterMovement();
	BossMovement->StopMovementImmediately();
	SetActorTransform(RetryPose, false, nullptr, ETeleportType::TeleportPhysics);
	if (IsValid(BossController))
		BossController->SetControlRotation(RetryPose.Rotator());
	BossMovement->MaxWalkSpeed = WalkSpeed;
	BossMovement->SetDefaultMovementMode();
	BossAttributes->StartNewLife(StartHealth);

	// 새 플레이어가 연결될 때까지 AI는 정지 상태로 둔다.
	bCombatReady = true;
	return true;
}

// 공격·그로기가 이동을 제어하는 동안에는 추격 태스크가 속도를 덮어쓰지 않는다.
bool ALMBossMonsterCharacter::TrySetApproachSpeed(bool bChase)
{
	if (!HasAuthority() || !bCombatReady || bInPhaseBreak || IsPatternTestMode() || ActiveAttack.IsValid() || !IsAliveForCombat()) return false;
	if (IsMovementBlockedByAbilities() || IsMovementControlledByAbilities()) return false;

	GetCharacterMovement()->MaxWalkSpeed = bChase ? ChaseSpeed : WalkSpeed;
	return true;
}

// 실제 피해에 반응하고 체력 소진 시 페이즈를 전환하거나 최종 사망을 처리한다.
void ALMBossMonsterCharacter::OnBossDamaged(float ActualDamage, bool bHealthDepleted)
{
	UAnimInstance* Anim = GetMesh()->GetAnimInstance();
	if (bHealthDepleted)
	{
		// 사망 처리 중 다시 호출되더라도 이벤트를 중복 발행하지 않는다.
		if (BossASC->HasMatchingGameplayTag(LMGameplayTags::State_Dead))
			return;

		// 첫 체력은 페이즈 전환, 두 번째 체력은 사망으로 처리한다.
		if (Anim)
			Anim->ClearTransitionEvents(BossHitEvent);
		bUltimatePending = false;
		NormalHitCount = 0;
		UncreditedNormals.Reset();
		SelectedAttack = nullptr;
		if (bInPhaseTwo)
		{
			// 태스크와 능력을 끝내는 콜백이 새 전투 동작을 시작하지 못하도록 사망을 먼저 확정한다.
			bCombatReady = false;
			BossASC->AddLooseGameplayTag(LMGameplayTags::State_Dead);
			if (AAIController* BossController = Cast<AAIController>(GetController()))
			{
				if (UBrainComponent* Brain = BossController->FindComponentByClass<UBrainComponent>())
					Brain->StopLogic(TEXT("Sigillum defeated"));
				BossController->StopMovement();
			}
			EndParryGroggy();
			StopMelee(MeleeRun);
			const FGameplayTagContainer AttackFilter(LMGameplayTags::Ability_Attack);
			BossASC->CancelAbilities(&AttackFilter);
			GetCharacterMovement()->StopMovementImmediately();
			GetCharacterMovement()->DisableMovement();

			// 공격이 정리된 뒤 전투 및 미리보기 대상을 비우고 AI 빙의를 해제한다.
			EncounterPlayer.Reset();
			PatternTestPlayer.Reset();
			if (AAIController* BossController = Cast<AAIController>(GetController()))
			{
				BossController->ClearFocus(EAIFocusPriority::Gameplay);
				BossController->UnPossess();
			}

			// 플레이어의 전투 상태에서 이 보스를 빼고 현재 포커스 후보를 즉시 갱신한다.
			if (ALMPlayerController* CombatController = Cast<ALMPlayerController>(UGameplayStatics::GetPlayerController(this, 0)))
			{
				CombatController->SetCombatActive(this, false);
				CombatController->OnFocusFrame.Broadcast();
			}
			OnBossDied.Broadcast(this);
		}
		else
		{
			LastCastAttack = nullptr;
			BeginPhaseBreak();
		}
		return;
	}
	if (bInPhaseTwo && !bUsedHealthThreshold && EncounterPlayer.IsValid() && ActualDamage > 0.0f && BossAttributes->GetHealth() * 3.0f <= BossAttributes->GetMaxHealth())
	{
		bUsedHealthThreshold = true;
		ReserveUltimate();
	}
	if (!Anim || ActualDamage <= 0.0f || !bCombatReady || ActiveAttack.IsValid() || IsMovementBlockedByAbilities() || BossASC->GetAnimatingAbility() || Anim->IsAnyMontagePlaying()) return;
	// 피격 중 다시 맞더라도 복귀 직후에 이전 타격이 뒤늦게 재생되지 않게 한다.
	if (Anim->GetCurrentStateName(Anim->GetStateMachineIndex(BossBaseMachine)) == LocomotionState)
		Anim->RequestTransitionEvent(BossHitEvent, 0.15, ETransitionRequestQueueMode::Shared, ETransitionRequestOverwriteMode::Ignore);
}

// 공격자가 받은 실제 패링 결과로 그로기를 건 뒤 진행 중인 공격과 추격을 닫는다.
void ALMBossMonsterCharacter::ReceiveParryReaction(ALMBaseCharacter* Parrier)
{
	ALMPlayerCharacter* ParryingPlayer = Cast<ALMPlayerCharacter>(Parrier);
	if (!HasAuthority() || !bCombatReady || bInPhaseBreak || bParryGroggy || !IsValid(ParryingPlayer) || !IsAliveForCombat()) return;

	// 취소 알림으로 StateTree가 다시 진입해도 다음 공격을 시작할 수 없도록 먼저 잠근다.
	bParryGroggy = true;
	BossASC->AddLooseGameplayTag(LMGameplayTags::State_Stunned);
	GetCharacterMovement()->MaxWalkSpeed = 0.0f;
	if (AAIController* AI = Cast<AAIController>(GetController()))
		AI->StopMovement();
	GetCharacterMovement()->StopMovementImmediately();
	const float GroggyDuration = FMath::Max(ParryGroggySeconds, 0.1f);
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
	{
		Anim->ClearTransitionEvents(BossHitEvent);
		Anim->RequestTransitionEvent(BossParriedEvent, GroggyDuration, ETransitionRequestQueueMode::Shared, ETransitionRequestOverwriteMode::Overwrite);
	}
	if (ActiveAttack.IsValid())
		StopMelee(MeleeRun);
	else if (ULMAttackAbility* Attack = Cast<ULMAttackAbility>(BossASC->GetAnimatingAbility()))
		BossASC->CancelAbilityHandle(Attack->GetCurrentAbilitySpecHandle());

	// 세 번째 패링은 리듬 입력이 끝난 뒤부터 그로기 시간을 잰다.
	if (!bParryGroggy) return;
	if (!bInPhaseTwo && EncounterPlayer.Get() == ParryingPlayer && ++ParryCount == 3)
	{
		const TWeakObjectPtr<ALMPlayerCharacter> RhythmPlayer(ParryingPlayer);
		// 로딩 중에 이미 세 번째 패링을 했으면 같은 플레이어의 입력을 완료 시점에 한 번만 연다.
		if (ParrySequenceLoad && ParrySequenceLoad->IsLoadingInProgress())
		{
			const FStreamableDelegate ResumeParry = FStreamableDelegate::CreateUObject(this, &ThisClass::ContinueThirdParry, RhythmPlayer);
			ParrySequenceLoad->BindCompleteDelegate(ResumeParry);
			ParrySequenceLoad->BindCancelDelegate(ResumeParry);
			return;
		}
		ContinueThirdParry(RhythmPlayer);
		return;
	}
	GetWorldTimerManager().SetTimer(GroggyTimer, this, &ALMBossMonsterCharacter::EndParryGroggy, GroggyDuration / FMath::Max(CustomTimeDilation, 0.0001f));
}

// 연출이 돌려준 보스에 그로기 포즈를 다시 요청하고 기존 기절 태그의 해제만 예약한다.
void ALMBossMonsterCharacter::HoldParryRhythmGroggy(int32 SuccessfulNotes)
{
	const float Duration = GetParryRhythmGroggySeconds(SuccessfulNotes);
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
		Anim->RequestTransitionEvent(BossParriedEvent, Duration, ETransitionRequestQueueMode::Shared, ETransitionRequestOverwriteMode::Overwrite);
	GetWorldTimerManager().SetTimer(GroggyTimer, this, &ThisClass::EndParryGroggy, Duration / FMath::Max(CustomTimeDilation, 0.0001f));
}

// 월드 타이머와 보스 몸체의 서로 다른 시계를 배율 변경 순간에 맞춘다.
void ALMBossMonsterCharacter::SetParryTimeScale(float TimeScale)
{
	if (!FMath::IsFinite(TimeScale) || TimeScale <= 0.0f) return;
	const float Remaining = GetWorldTimerManager().GetTimerRemaining(GroggyTimer);
	const float PreviousRate = CustomTimeDilation;
	Super::SetParryTimeScale(TimeScale);
	if (bParryGroggy && Remaining > 0.0f && FMath::IsFinite(PreviousRate) && PreviousRate > 0.0f && IsAliveForCombat())
		GetWorldTimerManager().SetTimer(GroggyTimer, this, &ThisClass::EndParryGroggy, FMath::Max(Remaining * PreviousRate / TimeScale, 0.0001f));
}

// 태그 카운트 하나만 반납하여 다른 시스템이 소유한 기절은 유지한다.
void ALMBossMonsterCharacter::EndParryGroggy()
{
	if (!bParryGroggy) return;
	GetWorldTimerManager().ClearTimer(GroggyTimer);
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
		Anim->ClearTransitionEvents(BossParriedEvent);
	bParryGroggy = false;
	BossASC->RemoveLooseGameplayTag(LMGameplayTags::State_Stunned);
	if (bCombatReady && IsAliveForCombat() && !IsMovementBlockedByAbilities() && !IsMovementControlledByAbilities())
		GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

// 실제 공격 거리와 시야를 확인하고 시길룸의 공격 세트에서 요청한 능력을 시작한다.
int64 ALMBossMonsterCharacter::TryStartMelee(ALMPlayerCharacter* _TargetPlayer, TSubclassOf<ULMAttackAbility> _AttackClass)
{
	return IsPatternTestMode() ? 0 : StartMelee(_TargetPlayer, _AttackClass, false);
}

// 수동 시전은 거리 선택만 건너뛰고 실제 능력의 발동 조건과 실행 번호를 공유한다.
int64 ALMBossMonsterCharacter::StartMelee(ALMPlayerCharacter* _TargetPlayer, TSubclassOf<ULMAttackAbility> _AttackClass, bool bManual)
{
	if (bInPhaseBreak || !bCombatReady || ActiveAttack.IsValid() || !_AttackClass || !IsValid(_TargetPlayer))
		return 0;
	if (!_TargetPlayer->CanBeAttackTargetFor(this) || IsMovementBlockedByAbilities() || IsMovementControlledByAbilities())
		return 0;

	// 기존 직접 근접 호출만 사거리를 검사한다. 패턴 선택이 끝난 공격은 해당 거리 규칙을 따른다.
	if (!bManual && (!SelectedAttack || _AttackClass != SelectedAttack || _TargetPlayer != EncounterPlayer.Get()))
	{
		const FVector BossCenter = GetActorLocation();
		const FVector TargetCenter = _TargetPlayer->GetActorLocation();
		const double BossFoot = BossCenter.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const double TargetFoot = TargetCenter.Z - _TargetPlayer->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (FVector::DistSquared2D(BossCenter, TargetCenter) > FMath::Square(MeleeRange) || FMath::Abs(BossFoot - TargetFoot) > 100.0)
			return 0;
	}

	AAIController* BossController = Cast<AAIController>(GetController());
	if (!IsValid(BossController) || !BossController->LineOfSightTo(_TargetPlayer))
		return 0;

	const FGameplayAbilitySpecHandle StartedHandle = FindReadyAttack(_AttackClass);
	if (!StartedHandle.IsValid()) return 0;

	// 시전 직전에 한 번만 플레이어를 바라본다. 이후 움직임은 패턴의 워핑이 맡는다.
	if (bManual)
	{
		SelectedAttack = _AttackClass;
		const FVector ToPlayer = (_TargetPlayer->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (!ToPlayer.IsNearlyZero())
		{
			const FRotator Aim = ToPlayer.Rotation();
			SetActorRotation(Aim);
			BossController->SetControlRotation(Aim);
		}
	}

	const int64 StartedRun = ++MeleeRun;
	ActiveAttack = StartedHandle;
	bPatternStarted = false;
	// 화면 밖에서도 타격 소켓과 칼날 보정 포즈를 갱신한다.
	BeforeAttackAnimTick = GetMesh()->VisibilityBasedAnimTickOption;
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	MeleeResult = ELMBossMonsterMeleeResult::Running;

	// 활성화 호출 안에서 몽타주가 즉시 종료돼도 결과를 보존하도록 먼저 구독한다.
	const auto OnEnded = [this, StartedRun, StartedHandle](const FAbilityEndedData& Ended)
	{
		if (Ended.AbilitySpecHandle != StartedHandle) return;

		const bool bSucceeded = !Ended.bWasCancelled && (!SelectedAttack || bPatternStarted);
		const ELMBossMonsterMeleeResult Result = bSucceeded ? ELMBossMonsterMeleeResult::Succeeded : ELMBossMonsterMeleeResult::Failed;
		if (FinishMelee(StartedRun, Result))
			OnMeleeFinished.Broadcast(StartedRun, bSucceeded);
	};
	EndedHandle = BossASC->OnAbilityEnded.AddWeakLambda(this, OnEnded);
	if (!BossASC->TryActivateAbility(StartedHandle, false))
	{
		FinishMelee(StartedRun, ELMBossMonsterMeleeResult::Failed);
		return 0;
	}
	// 공격 직전 프레임에 요청된 피격이 공격 종료 뒤에 재생되지 않게 한다.
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
		Anim->ClearTransitionEvents(BossHitEvent);
	return StartedRun;
}

// 이전 Task가 다음 공격의 진행 상태를 읽지 않도록 실행 번호를 대조한다.
ELMBossMonsterMeleeResult ALMBossMonsterCharacter::ReadMeleeResult(int64 _Run) const
{
	return _Run > 0 && _Run == MeleeRun ? MeleeResult : ELMBossMonsterMeleeResult::Failed;
}

// 현재 공격의 종료 구독을 해제하고 해당 Task가 읽을 결과를 남긴다.
bool ALMBossMonsterCharacter::FinishMelee(int64 _Run, ELMBossMonsterMeleeResult _Result)
{
	if (_Run != MeleeRun || !ActiveAttack.IsValid()) return false;

	BossASC->OnAbilityEnded.Remove(EndedHandle);
	EndedHandle.Reset();
	if (GetMesh()->VisibilityBasedAnimTickOption == EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones)
		GetMesh()->VisibilityBasedAnimTickOption = BeforeAttackAnimTick;
	ActiveAttack = FGameplayAbilitySpecHandle();
	MeleeResult = _Result;
	return true;
}

// 같은 실행만 취소하며 GAS의 동기 종료 알림이 결과를 다시 쓰지 않게 한다.
void ALMBossMonsterCharacter::StopMelee(int64 _Run)
{
	const FGameplayAbilitySpecHandle HandleToStop = ActiveAttack;
	if (!FinishMelee(_Run, ELMBossMonsterMeleeResult::Failed)) return;

	BossASC->CancelAbilityHandle(HandleToStop);
	OnMeleeFinished.Broadcast(_Run, false);
}

// 몸체가 끝날 때 새 공격을 막고 부여한 능력을 회수한 뒤 부모의 ASC 연결을 해제한다.
void ALMBossMonsterCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bCombatReady = false;
	// 맵을 떠나면 대기 중인 패링 콜백과 이 보스가 보관한 시퀀스를 함께 해제한다.
	if (ParrySequenceLoad)
		ParrySequenceLoad->CancelHandle();
	ParrySequenceLoad.Reset();
	bInPhaseBreak = false;
	ClearParryRhythm();
	ClearPhasePrompt();
	if (BossAttributes && DamageHandle.IsValid())
		BossAttributes->OnDamageApplied.Remove(DamageHandle);
	EndParryGroggy();
	StopMelee(MeleeRun);
	GrantedAttacks.RemoveFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMBossFeedbackPathsTest, "Lumia.Boss.Feedback.PreloadPaths", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 빈 슬롯과 소리만 지정한 타격, 여러 타격이 공유하는 애셋의 프리로드 목록을 검사한다.
bool FLMBossFeedbackPathsTest::RunTest(const FString& Parameters)
{
	FLMBossCombatFeedback Feedback;
	TArray<FSoftObjectPath> Paths;
	Feedback.AddAssetPaths(Paths);
	TestTrue(TEXT("Empty slots request nothing"), Paths.IsEmpty());
	Feedback.Sound = FSoftObjectPath(TEXT("/Game/Tests/A_LM_TestHit.A_LM_TestHit"));
	Feedback.AddAssetPaths(Paths);
	TestEqual(TEXT("Sound can be assigned on its own"), Paths.Num(), 1);
	TestTrue(TEXT("The assigned sound is included"), Paths.Contains(Feedback.Sound.ToSoftObjectPath()));
	Feedback.Effect = FSoftObjectPath(TEXT("/Game/Tests/NS_LM_TestHit.NS_LM_TestHit"));
	Feedback.AddAssetPaths(Paths);
	Feedback.Sound.Reset();
	Feedback.AddAssetPaths(Paths);
	TestEqual(TEXT("Shared assets are requested once"), Paths.Num(), 2);
	TestTrue(TEXT("The Niagara slot is included"), Paths.Contains(Feedback.Effect.ToSoftObjectPath()));
	return true;
}
#endif
