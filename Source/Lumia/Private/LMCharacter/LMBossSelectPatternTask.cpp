#include "LMCharacter/LMBossSelectPatternTask.h"

#include "LMCharacter/LMBossMonsterCharacter.h"
#include "LMCharacter/LMPlayerCharacter.h"
#include "LMCombat/LMAttackAbility.h"
#include "StateTreeExecutionContext.h"

// 거리와 후보를 매 틱 갱신하지 않도록 진입 외 콜백을 끈다.
FLMBossSelectPatternTask::FLMBossSelectPatternTask()
{
	bShouldCallTick = false;
}

// 예약된 궁극기나 현재 거리의 일반기가 있으면 공격 상태를 고른다.
EStateTreeRunStatus FLMBossSelectPatternTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const bool bSelected = IsValid(Data.Boss) && Data.Boss->SelectAttackPattern(Data.TargetPlayer, Data.NormalPatterns, Data.UltimatePattern.AttackClass);
	return bSelected ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
}
