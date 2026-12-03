#pragma once

#include "LMCharacter/LMBossAttackPattern.h"
#include "StateTreeTaskBase.h"
#include "LMBossSelectPatternTask.generated.h"

class ALMBossMonsterCharacter;
class ALMPlayerCharacter;

// StateTree의 현재 대상과 페이즈 파라미터를 선택 태스크에 바인딩한다.
USTRUCT()
struct FLMBossSelectPatternTaskInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<ALMBossMonsterCharacter> Boss;

	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<ALMPlayerCharacter> TargetPlayer;

	UPROPERTY(EditAnywhere, Category = "Input")
	TArray<FLMBossAttackPattern> NormalPatterns;

	UPROPERTY(EditAnywhere, Category = "Input", meta = (Optional))
	FLMBossAttackPattern UltimatePattern;
};

// 진입 시 패턴을 한 번 고른다. 후보가 없으면 StateTree의 접근 상태로 넘어간다.
USTRUCT(meta = (DisplayName = "Boss Select Pattern", Category = "LM|Boss"))
struct FLMBossSelectPatternTask : public FStateTreeTaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FLMBossSelectPatternTaskInstanceData;

	// 태스크는 진입 시에만 패턴을 고른다.
	FLMBossSelectPatternTask();

	// StateTree가 생성하고 바인딩할 입력 구조체를 반환한다.
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }

	// 현재 타깃과 패턴 목록으로 공격 또는 접근 전이를 결정한다.
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
