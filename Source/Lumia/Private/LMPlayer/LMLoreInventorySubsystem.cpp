#include "LMPlayer/LMLoreInventorySubsystem.h"

#include "LMUI/LMLoreData.h"

// 월드의 카드와 독립적으로 유효한 로어 원본을 한 번만 등록한다.
void ULMLoreInventorySubsystem::CollectLore(ULMLoreData* LoreData)
{
	if (IsValid(LoreData))
		CollectedLore.AddUnique(LoreData);
}
