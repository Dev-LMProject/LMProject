#pragma once

#include "Tasks/StateTreeMoveToTask.h"
#include "LMBossApproachTask.generated.h"

// 내장 Move To의 이동 요청에 보스의 진입 속도를 적용한다.
USTRUCT(meta = (DisplayName = "Boss Approach", Category = "LM|Boss"))
struct FLMBossApproachTask : public FStateTreeMoveToTask
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Task")
	bool bChase = false;

	// 표적과 보스가 이동 가능할 때 선택한 속도로 기존 Move To를 시작한다.
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	// 이동 요청을 정리하고, 이동 가능한 보스를 기본 보행 속도로 되돌린다.
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
