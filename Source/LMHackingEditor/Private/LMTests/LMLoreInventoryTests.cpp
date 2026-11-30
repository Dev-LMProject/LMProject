#include "LMPlayer/LMLoreInventorySubsystem.h"

#include "Engine/GameInstance.h"
#include "LMUI/LMLoreData.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMLoreCollectionTest, "Lumia.Lore.Inventory.Collection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 카드의 외부 참조가 사라져도 같은 제목의 두 원본과 최초 획득 순서가 남는지 검사한다.
bool FLMLoreCollectionTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UGameInstance> Session(NewObject<UGameInstance>());
	const TStrongObjectPtr<ULMLoreInventorySubsystem> Inventory(NewObject<ULMLoreInventorySubsystem>(Session.Get()));
	const TWeakObjectPtr<ULMLoreData> First(NewObject<ULMLoreData>());
	const TWeakObjectPtr<ULMLoreData> Second(NewObject<ULMLoreData>());
	First->Title = FText::FromString(TEXT("기록"));
	Second->Title = First->Title;

	Inventory->CollectLore(nullptr);
	Inventory->CollectLore(First.Get());
	Inventory->CollectLore(Second.Get());
	Inventory->CollectLore(First.Get());
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);

	const auto& Entries = Inventory->GetCollectedLore();
	if (!TestEqual(TEXT("서로 다른 원본 두 개만 수집한다"), Entries.Num(), 2)) return false;
	TestTrue(TEXT("첫 원본의 수명과 위치를 유지한다"), First.IsValid() && Entries[0] == First.Get());
	TestTrue(TEXT("같은 제목의 다음 원본도 유지한다"), Second.IsValid() && Entries[1] == Second.Get());
	return true;
}

#endif
