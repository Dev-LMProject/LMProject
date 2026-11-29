#include "LMCharacter/LMBossApproachTask.h"

#include "AIController.h"
#include "LMCharacter/LMBossMonsterCharacter.h"
#include "StateTreeExecutionContext.h"

// 표적 소실 시 원점으로 이동하지 않도록 요청 전에 검사한다.
EStateTreeRunStatus FLMBossApproachTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	ALMBossMonsterCharacter* Boss = IsValid(Data.AIController) ? Cast<ALMBossMonsterCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (!IsValid(Data.TargetActor) || !IsValid(Boss) || !Boss->TrySetApproachSpeed(bChase))
		return EStateTreeRunStatus::Failed;

	return Super::EnterState(Context, Transition);
}

// 이탈 시 내장 Move To가 진행 중인 요청을 취소하고 보행 상한을 복원한다.
void FLMBossApproachTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	Super::ExitState(Context, Transition);
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (IsValid(Data.AIController))
	{
		if (ALMBossMonsterCharacter* Boss = Cast<ALMBossMonsterCharacter>(Data.AIController->GetPawn()))
			Boss->TrySetApproachSpeed(false);
	}
}
