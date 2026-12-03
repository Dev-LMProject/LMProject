#include "LMCamera/LMTargetQueryLibrary.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMFocusLockTest, "Lumia.Focus.LockOutsideView", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 검색에서 유지가 허용된 기존 락온만 화면 밖에서도 보존하고 자동 후보로 확대하지 않는다.
bool FLMFocusLockTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues WorldValues = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &WorldValues);
	TestWorld->InitializeActorsForPlay(FURL());
	AActor* LockedEnemy = TestWorld->SpawnActor<AActor>();
	AActor* VisibleEnemy = TestWorld->SpawnActor<AActor>();
	TArray<TWeakObjectPtr<AActor>> Candidates;
	Candidates.Add(VisibleEnemy);

	// 화면 밖 보스는 후보에 없지만 거리·생존·가림 검사를 통과한 검색 결과로 전달된다.
	bool bLockOn = true;
	TestEqual(TEXT("An eligible locked enemy remains selected outside the visible candidates"), ULMTargetQueryLibrary::ChooseFocusTarget(Candidates, LockedEnemy, LockedEnemy, VisibleEnemy, bLockOn), LockedEnemy);
	TestTrue(TEXT("Leaving the screen does not end manual lock"), bLockOn);
	TestEqual(TEXT("Keeping the lock does not add an offscreen auto candidate"), Candidates.Num(), 1);

	// 검색이 다른 적을 반환했다면 기존 대상은 거리·가림 등의 유지 조건을 잃은 상태다.
	bLockOn = true;
	TestEqual(TEXT("A lost lock returns to the visible automatic target"), ULMTargetQueryLibrary::ChooseFocusTarget(Candidates, VisibleEnemy, LockedEnemy, nullptr, bLockOn), VisibleEnemy);
	TestFalse(TEXT("The new automatic target is not manually locked"), bLockOn);

	TestNull(TEXT("Automatic focus never selects an offscreen enemy"), ULMTargetQueryLibrary::ChooseFocusTarget(Candidates, LockedEnemy, LockedEnemy, nullptr, bLockOn));
	TestEqual(TEXT("An active visible attack target still has priority"), ULMTargetQueryLibrary::ChooseFocusTarget(Candidates, nullptr, nullptr, VisibleEnemy, bLockOn), VisibleEnemy);

	// 제거된 대상과 빈 검색 결과도 수동 고정 상태로 남기지 않는다.
	TestWorld->DestroyActor(LockedEnemy);
	bLockOn = true;
	TestEqual(TEXT("A destroyed enemy cannot keep the lock"), ULMTargetQueryLibrary::ChooseFocusTarget(Candidates, LockedEnemy, LockedEnemy, VisibleEnemy, bLockOn), VisibleEnemy);
	TestFalse(TEXT("Destroying the target clears manual lock"), bLockOn);
	Candidates.Reset();
	bLockOn = true;
	TestNull(TEXT("An empty search clears the selected enemy"), ULMTargetQueryLibrary::ChooseFocusTarget(Candidates, nullptr, nullptr, nullptr, bLockOn));
	TestFalse(TEXT("An empty search clears manual lock"), bLockOn);

	TestWorld->DestroyWorld(false);
	return true;
}

#endif
