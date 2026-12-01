#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "LMCharacter/LMFieldMonsterCharacter.h"
#include "LMCombat/LMAttackData.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMFieldMonsterDamageTest, "Lumia.Combat.FieldMonster.SharedAttackDamage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 공통 공격의 몸체별 피해, 이벤트 해제와 다른 공격의 기존 피해를 함께 확인한다.
bool FLMFieldMonsterDamageTest::RunTest(const FString& Parameters)
{
	UClass* MiddleClass = LoadClass<ALMFieldMonsterCharacter>(nullptr, TEXT("/Game/LMCharacter/LMMonster/BP_LM_MiddleMob.BP_LM_MiddleMob_C"));
	UClass* EliteClass = LoadClass<ALMFieldMonsterCharacter>(nullptr, TEXT("/Game/LMCharacter/LMMonster/BP_LM_EliteChild.BP_LM_EliteChild_C"));
	if (!TestNotNull(TEXT("Middle class exists"), MiddleClass) || !TestNotNull(TEXT("Elite class exists"), EliteClass)) return false;
	ALMFieldMonsterCharacter* MiddleBody = MiddleClass->GetDefaultObject<ALMFieldMonsterCharacter>();
	ALMFieldMonsterCharacter* EliteBody = EliteClass->GetDefaultObject<ALMFieldMonsterCharacter>();
	// 게임 월드 없이 피해 선택만 호출하고 CDO의 일시 상태는 되돌린다.
	MiddleBody->SetEliteFightRules(false);
	EliteBody->SetEliteFightRules(false);
	ON_SCOPE_EXIT
	{
		MiddleBody->SetEliteFightRules(false);
		EliteBody->SetEliteFightRules(false);
	};
	for (const TCHAR* SharedPath : { TEXT("/Game/LMCharacter/LMMonster/DA_LM_MiddleMobLeftPunch"), TEXT("/Game/LMCharacter/LMMonster/DA_LM_MiddleMobRightPunch") })
	{
		ULMAttackData* SharedAttack = LoadObject<ULMAttackData>(nullptr, SharedPath);
		if (!TestNotNull(TEXT("Shared punch data exists"), SharedAttack)) return false;
		TestEqual(TEXT("Middle damage"), MiddleBody->GetAttackDamage(SharedAttack), 90.0f);
		TestEqual(TEXT("Elite uses its own damage with shared data"), EliteBody->GetAttackDamage(SharedAttack), 150.0f);
		EliteBody->SetEliteFightRules(true);
		TestEqual(TEXT("Elite event damage"), EliteBody->GetAttackDamage(SharedAttack), 250.0f);
		TestEqual(TEXT("Elite event does not change middle damage"), MiddleBody->GetAttackDamage(SharedAttack), 90.0f);
		EliteBody->SetEliteFightRules(false);
		TestEqual(TEXT("Event end restores normal elite damage"), EliteBody->GetAttackDamage(SharedAttack), 150.0f);
		MiddleBody->SetEliteFightRules(true);
		TestEqual(TEXT("No event override keeps normal damage"), MiddleBody->GetAttackDamage(SharedAttack), 90.0f);
		MiddleBody->SetEliteFightRules(false);
	}
	ULMAttackData* OtherAttack = NewObject<ULMAttackData>();
	OtherAttack->BaseDamage = 37.0f;
	OtherAttack->EventDamage = 61.0f;
	TestEqual(TEXT("Unlisted attacks keep their own damage"), EliteBody->GetAttackDamage(OtherAttack), 37.0f);
	EliteBody->SetEliteFightRules(true);
	TestEqual(TEXT("Unlisted attacks keep legacy event damage"), EliteBody->GetAttackDamage(OtherAttack), 61.0f);
	TestEqual(TEXT("Missing data cannot damage"), EliteBody->GetAttackDamage(nullptr), 0.0f);
	TestEqual(TEXT("Unconfigured monsters keep data damage"), GetDefault<ALMFieldMonsterCharacter>()->GetAttackDamage(OtherAttack), 37.0f);
	return true;
}

#endif
