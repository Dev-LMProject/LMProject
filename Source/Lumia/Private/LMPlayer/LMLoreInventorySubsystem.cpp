#include "LMPlayer/LMLoreInventorySubsystem.h"

#include "LMUI/LMLoreData.h"

// 월드의 카드와 독립적으로 원본을 보관하고 새 등록 여부를 알린다.
bool ULMLoreInventorySubsystem::CollectLore(ULMLoreData* LoreData)
{
	if (!IsValid(LoreData)) return false;
	if (CollectedLore.Contains(LoreData)) return false;
	CollectedLore.Add(LoreData);
	return true;
}
