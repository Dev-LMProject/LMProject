#include "LMPlayer/LMLoreInventorySubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "LMUI/LMLoreData.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMLoreCollectionTest, "Lumia.Lore.Inventory.Collection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 이전 월드를 제거한 뒤에도 새 월드에서 같은 제목의 두 원본과 최초 획득 순서를 얻는지 검사한다.
bool FLMLoreCollectionTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UGameInstance> Session(NewObject<UGameInstance>(GEngine));
	Session->InitializeStandalone();
	ON_SCOPE_EXIT
	{
		UWorld* CurrentWorld = Session->GetWorld();
		Session->Shutdown();
		GEngine->DestroyWorldContext(CurrentWorld);
		CurrentWorld->DestroyWorld(false);
	};

	UWorld* FirstWorld = Session->GetWorld();
	ULMLoreInventorySubsystem* Inventory = FirstWorld->GetGameInstance()->GetSubsystem<ULMLoreInventorySubsystem>();
	if (!TestNotNull(TEXT("게임 시작 시 로어 인벤토리를 생성한다"), Inventory))
		return false;
	const TWeakObjectPtr<ULMLoreData> First(NewObject<ULMLoreData>());
	const TWeakObjectPtr<ULMLoreData> Second(NewObject<ULMLoreData>());
	First->Title = FText::FromString(TEXT("기록"));
	Second->Title = First->Title;

	Inventory->CollectLore(nullptr);
	Inventory->CollectLore(First.Get());
	Inventory->CollectLore(Second.Get());
	Inventory->CollectLore(First.Get());

	// 같은 게임 인스턴스의 현재 월드를 교체하고 이전 월드의 참조를 수거한다.
	UWorld* NextWorld = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("다음 월드를 생성한다"), NextWorld))
		return false;
	NextWorld->SetGameInstance(Session.Get());
	Session->GetWorldContext()->SetCurrentWorld(NextWorld);
	FirstWorld->SetGameInstance(nullptr);
	FirstWorld->DestroyWorld(false, NextWorld);
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);

	const ULMLoreInventorySubsystem* NextInventory = NextWorld->GetGameInstance()->GetSubsystem<ULMLoreInventorySubsystem>();
	if (!TestNotNull(TEXT("레벨 이동 후에도 인벤토리를 얻는다"), NextInventory))
		return false;
	const auto& Entries = NextInventory->GetCollectedLore();
	if (!TestEqual(TEXT("서로 다른 원본 두 개만 수집한다"), Entries.Num(), 2))
		return false;
	TestTrue(TEXT("첫 원본의 수명과 위치를 유지한다"), First.IsValid() && Entries[0] == First.Get());
	TestTrue(TEXT("같은 제목의 다음 원본도 유지한다"), Second.IsValid() && Entries[1] == Second.Get());
	return true;
}

#endif
