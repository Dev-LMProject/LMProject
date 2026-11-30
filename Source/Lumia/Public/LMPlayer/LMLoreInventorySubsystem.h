#pragma once

#include "Subsystems/GameInstanceSubsystem.h"
#include "LMLoreInventorySubsystem.generated.h"

class ULMLoreData;

// 한 번의 게임 실행 동안 획득한 로어 원본을 처음 읽은 순서로 보관한다.
UCLASS()
class LUMIA_API ULMLoreInventorySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// 처음 등록한 원본만 true를 반환하여 중복 획득 안내를 막는다.
	bool CollectLore(ULMLoreData* LoreData);

	// 목록 화면이 획득 순서대로 로어를 표시할 수 있게 한다.
	const TArray<TObjectPtr<ULMLoreData>>& GetCollectedLore() const { return CollectedLore; }

private:
	// 레벨이 언로드되어도 데이터 애셋을 다시 열 수 있게 참조를 유지한다.
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULMLoreData>> CollectedLore;
};
