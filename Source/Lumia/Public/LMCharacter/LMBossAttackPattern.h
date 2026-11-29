#pragma once

#include "CoreMinimal.h"
#include "LMBossAttackPattern.generated.h"

class ULMAttackAbility;

// 일반기를 뽑을 때 사용할 보스와 플레이어 사이의 수평 거리 분류다.
UENUM(BlueprintType)
enum class ELMBossDistanceGroup : uint8
{
	Near,
	Far
};

// StateTree에서 일반기와 궁극기에 지정할 공격 클래스와 시전 거리다.
USTRUCT(BlueprintType)
struct LUMIA_API FLMBossAttackPattern
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pattern")
	TSubclassOf<ULMAttackAbility> AttackClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pattern")
	ELMBossDistanceGroup DistanceGroup = ELMBossDistanceGroup::Near;
};
