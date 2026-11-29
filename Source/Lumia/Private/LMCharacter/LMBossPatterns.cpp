#include "LMCharacter/LMBossMonsterCharacter.h"

#include "AIController.h"
#include "Components/StateTreeComponent.h"
#include "GameplayAbilitySpec.h"
#include "LMAbilitySystem/LMAbilitySystemComponent.h"
#include "LMCharacter/LMBossAttackPattern.h"
#include "LMCharacter/LMPlayerCharacter.h"
#include "LMCombat/LMAttackAbility.h"
#include "NativeGameplayTags.h"
#include "StateTreeEvents.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(BossUltimateReadyEvent, "LM.Event.Boss.UltimateReady");

// 이번 보스가 직접 부여한 능력 중 지금 시작할 수 있는 하나를 찾는다.
FGameplayAbilitySpecHandle ALMBossMonsterCharacter::FindReadyAttack(TSubclassOf<ULMAttackAbility> AttackClass) const
{
	if (!AttackClass || !IsValid(BossASC) || !BossASC->AbilityActorInfo.IsValid()) return {};
	for (const FGameplayAbilitySpecHandle Handle : GrantedAttacks.Handles)
	{
		const FGameplayAbilitySpec* Spec = BossASC->FindAbilitySpecFromHandle(Handle);
		if (!Spec || !Spec->Ability || Spec->Ability->GetClass() != AttackClass || Spec->IsActive()) continue;
		const UGameplayAbility* Ability = Spec->GetPrimaryInstance() ? Spec->GetPrimaryInstance() : Spec->Ability.Get();
		if (Ability->CanActivateAbility(Handle, BossASC->AbilityActorInfo.Get())) return Handle;
	}
	return {};
}

// 최초 영역 진입 뒤에만 대상을 보관하고, 예약 궁극기와 거리별 일반기를 순서대로 검사한다.
bool ALMBossMonsterCharacter::SelectAttackPattern(ALMPlayerCharacter* _TargetPlayer, const TArray<FLMBossAttackPattern>& NormalPatterns, TSubclassOf<ULMAttackAbility> UltimateClass)
{
	SelectedAttack = nullptr;
	if (!HasAuthority() || !IsValid(_TargetPlayer) || !bCombatReady || bInPhaseBreak) return false;
	EncounterPlayer = _TargetPlayer;
	PhaseUltimate = bInPhaseTwo ? UltimateClass : nullptr;
	if (!PhaseUltimate) bUltimatePending = false;
	if (ActiveAttack.IsValid() || !_TargetPlayer->CanBeAttackTargetFor(this) || IsMovementBlockedByAbilities() || IsMovementControlledByAbilities()) return false;
	const AAIController* AI = Cast<AAIController>(GetController());
	if (!IsValid(AI) || !AI->LineOfSightTo(_TargetPlayer)) return false;

	if (bUltimatePending && FindReadyAttack(PhaseUltimate).IsValid())
	{
		SelectedAttack = PhaseUltimate;
		return true;
	}
	if (bUltimatePending) return false;

	const double DistanceSquared = FVector::DistSquared2D(GetActorLocation(), _TargetPlayer->GetActorLocation());
	// 월드 좌표의 뺄셈 오차 안에 있는 경계점도 근접으로 포함한다.
	const ELMBossDistanceGroup Group = DistanceSquared <= FMath::Square(NearAttackDistance + UE_DOUBLE_SMALL_NUMBER) ? ELMBossDistanceGroup::Near : ELMBossDistanceGroup::Far;
	TArray<TSubclassOf<ULMAttackAbility>, TInlineAllocator<8>> Choices;
	// 두 번째 페이즈에 일반기가 하나뿐이면 회복 후 같은 공격을 다시 쓸 수 있다.
	const bool bOnlyPhaseTwoNormal = bInPhaseTwo && NormalPatterns.Num() == 1;
	for (const FLMBossAttackPattern& Pattern : NormalPatterns)
	{
		if (Pattern.DistanceGroup == Group && (Pattern.AttackClass != LastCastAttack || bOnlyPhaseTwoNormal) && Pattern.AttackClass != UltimateClass && FindReadyAttack(Pattern.AttackClass).IsValid())
			Choices.AddUnique(Pattern.AttackClass);
	}
	if (Choices.IsEmpty()) return false;
	SelectedAttack = Choices[FMath::RandHelper(Choices.Num())];
	return true;
}

// 최초 예약만 이동 상태에 알린다. 실행 중인 일반기는 자신의 종료 경로를 따른다.
void ALMBossMonsterCharacter::ReserveUltimate()
{
	if (bUltimatePending || !bCombatReady || bInPhaseBreak || !bInPhaseTwo || !EncounterPlayer.IsValid()) return;
	bUltimatePending = true;
	const AAIController* AI = Cast<AAIController>(GetController());
	if (UStateTreeComponent* Brain = AI ? AI->FindComponentByClass<UStateTreeComponent>() : nullptr)
		Brain->SendStateTreeEvent(FStateTreeEvent(BossUltimateReadyEvent));
}

// 시전이 확인된 몽타주만 직전 패턴으로 기록한다. 같은 실행의 섹션 전환은 다시 세지 않는다.
void ALMBossMonsterCharacter::OnPatternMontageStarted(FGameplayAbilitySpecHandle Handle, TSubclassOf<ULMAttackAbility> AttackClass)
{
	if (Handle != ActiveAttack || !Handle.IsValid() || bPatternStarted || !SelectedAttack || SelectedAttack != AttackClass) return;
	bPatternStarted = true;
	LastCastAttack = AttackClass;
	if (AttackClass == PhaseUltimate)
	{
		bUltimatePending = false;
		NormalHitCount = 0;
	}
	else if (PhaseUltimate)
	{
		UncreditedNormals.Add(MeleeRun);
	}
}

// 트레이스 또는 지연 타격이 생성된 시점에 시전 번호를 보관한다.
int64 ALMBossMonsterCharacter::GetPatternRun(FGameplayAbilitySpecHandle Handle) const
{
	return bPatternStarted && Handle == ActiveAttack && Handle.IsValid() ? MeleeRun : 0;
}

// 동기 GAS 피해 처리 중에만 원래 시전 번호를 전달하고, 중첩 타격 뒤에는 이전 번호를 복원한다.
void ALMBossMonsterCharacter::ApplyPatternHit(int64 Run, ALMBaseCharacter* Receiver, const ULMAttackData* AttackData, const FHitResult& Hit)
{
	// 전환 전 시전한 지연 타격은 두 번째 체력에서 피해를 주지 않는다.
	if (!IsValid(Receiver) || !bCombatReady || bInPhaseBreak || Run <= LastPhaseOneRun) return;
	TGuardValue<int64> HitScope(DamageRun, Run);
	Receiver->ReceiveCombatDamage(this, AttackData, Hit);
}

// 방어를 통과해 플레이어 체력이 실제로 감소한 일반기만 한 시전당 한 번 센다.
void ALMBossMonsterCharacter::RecordDamageDealt(const ALMBaseCharacter* Receiver)
{
	if (!bInPhaseTwo || !EncounterPlayer.IsValid() || Receiver != EncounterPlayer.Get() || DamageRun <= 0) return;
	if (UncreditedNormals.Remove(DamageRun) == 0) return;
	NormalHitCount = FMath::Min(NormalHitCount + 1, 3);
	if (NormalHitCount == 3) ReserveUltimate();
}

// 영역 밖의 선제 피해와 QTE 진행 중의 피해가 첫 체력을 소진하지 않도록 한다.
float ALMBossMonsterCharacter::ChangeIncomingDamage(const FGameplayEffectSpec& Spec, float RequestedDamage, float OldHealth, float MaximumHealth, bool& bAllowCritical)
{
	if (bInPhaseBreak || (!bInPhaseTwo && !EncounterPlayer.IsValid()))
	{
		bAllowCritical = false;
		return 0.0f;
	}
	return Super::ChangeIncomingDamage(Spec, RequestedDamage, OldHealth, MaximumHealth, bAllowCritical);
}
