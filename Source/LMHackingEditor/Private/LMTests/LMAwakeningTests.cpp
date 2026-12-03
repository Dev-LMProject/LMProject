#include "LMCharacter/LMPlayerCharacter.h"
#include "LMCharacter/LMFieldMonsterCharacter.h"
#include "LMPlayer/LMPlayerState.h"
#include "LMAbilitySystem/LMAbilitySystemComponent.h"
#include "LMCombat/LMCombatAttributeSet.h"
#include "LMCombat/LMAttackData.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "Misc/AutomationTest.h"
#include "TimerManager.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"
#include "Tests/AutomationEditorCommon.h"
#include "Tests/AutomationCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
    // 테스트만 보호된 기존 연결·패링 경로에 접근하며 제품 클래스의 공개 범위는 바꾸지 않는다.
    class ALMAwakeningTestAccess : public ALMFieldMonsterCharacter
    {
    public:
        using ALMBaseCharacter::InitializeAbilitySystem;
        using ALMBaseCharacter::DisconnectAbilitySystem;
        using ALMFieldMonsterCharacter::ReceiveParryReaction;
    };

    // 실제 캐릭터와 GAS 피해 경로를 사용하되 맵·UI·AI는 시작하지 않는다.
    struct FLMAwakeningTestWorld
    {
        UWorld* World = nullptr;
        ALMPlayerCharacter* Player = nullptr;
        ALMFieldMonsterCharacter* Elite = nullptr;
        ALMFieldMonsterCharacter* OtherMob = nullptr;
        ULMAbilitySystemComponent* PlayerASC = nullptr;
        ULMAbilitySystemComponent* EliteASC = nullptr;
        ULMAbilitySystemComponent* OtherASC = nullptr;
        ULMAttackData* HitData = nullptr;

        // 각 전투의 소유자와 몸체를 연결하고 엘리트의 피해 1 규칙을 켠다.
        FLMAwakeningTestWorld()
        {
            const UWorld::InitializationValues WorldValues = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
            World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &WorldValues);
            World->InitializeActorsForPlay(FURL());
            ALMPlayerState* State = World->SpawnActor<ALMPlayerState>();
            Player = World->SpawnActor<ALMPlayerCharacter>();
            Elite = World->SpawnActor<ALMFieldMonsterCharacter>();
            OtherMob = World->SpawnActor<ALMFieldMonsterCharacter>();
            PlayerASC = CastChecked<ULMAbilitySystemComponent>(State->GetAbilitySystemComponent());
            EliteASC = Elite->FindComponentByClass<ULMAbilitySystemComponent>();
            OtherASC = OtherMob->FindComponentByClass<ULMAbilitySystemComponent>();
            (Player->*&ALMAwakeningTestAccess::InitializeAbilitySystem)(State, PlayerASC);
            (Elite->*&ALMAwakeningTestAccess::InitializeAbilitySystem)(Elite, EliteASC);
            (OtherMob->*&ALMAwakeningTestAccess::InitializeAbilitySystem)(OtherMob, OtherASC);
            PlayerASC->SetNumericAttributeBase(ULMCombatAttributeSet::GetMaxHealthAttribute(), 100.0f);
            PlayerASC->SetNumericAttributeBase(ULMCombatAttributeSet::GetHealthAttribute(), 100.0f);
            Elite->SetEliteFightRules(true);
            HitData = NewObject<ULMAttackData>(World);
        }

        // 예약된 각성과 구독을 테스트 월드 밖으로 남기지 않는다.
        ~FLMAwakeningTestWorld()
        {
            Player->StopAwakeningWatch();
            (Player->*&ALMAwakeningTestAccess::DisconnectAbilitySystem)();
            (Elite->*&ALMAwakeningTestAccess::DisconnectAbilitySystem)();
            (OtherMob->*&ALMAwakeningTestAccess::DisconnectAbilitySystem)();
            World->DestroyWorld(false);
        }

        // 실제 패링 성공 직후 사용되는 몬스터의 가상 함수를 호출한다.
        void Parry(ALMFieldMonsterCharacter* Mob)
        {
            (Mob->*&ALMAwakeningTestAccess::ReceiveParryReaction)(Player);
        }

        // 입력 횟수가 아니라 실제 HP를 차감하는 공통 효과를 적용한다.
        void Hit(ULMAbilitySystemComponent* SourceASC, ULMAbilitySystemComponent* TargetASC, float Damage)
        {
            UGameplayEffect* DamageEffect = NewObject<UGameplayEffect>();
            DamageEffect->DurationPolicy = EGameplayEffectDurationType::Instant;
            FGameplayModifierInfo& Modifier = DamageEffect->Modifiers.AddDefaulted_GetRef();
            Modifier.Attribute = ULMCombatAttributeSet::GetIncomingDamageAttribute();
            Modifier.ModifierOp = EGameplayModOp::Additive;
            Modifier.ModifierMagnitude = FScalableFloat(Damage);
            FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
            Context.AddSourceObject(HitData);
            TargetASC->ApplyGameplayEffectSpecToSelf(FGameplayEffectSpec(DamageEffect, Context, 1.0f));
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMAwakeningHitTest, "Lumia.Combat.Awakening.FourConfirmedHits", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 다른 적과 무효 피해는 빼고 지정 엘리트에 대한 네 번째 실제 타격에서만 시작한다.
bool FLMAwakeningHitTest::RunTest(const FString& Parameters)
{
    FLMAwakeningTestWorld Fight;
    TestTrue(TEXT("A live elite can be watched"), Fight.Player->WatchAwakening(Fight.Elite));
    Fight.Hit(Fight.PlayerASC, Fight.OtherASC, 1.0f);
    Fight.Hit(Fight.PlayerASC, Fight.EliteASC, 0.0f);
    Fight.Hit(Fight.OtherASC, Fight.EliteASC, 1.0f);
    for (int32 HitIndex = 0; HitIndex < 3; ++HitIndex)
    {
        Fight.Hit(Fight.PlayerASC, Fight.EliteASC, 20.0f);
        TestTrue(TEXT("Watching again preserves progress without starting before four hits"), Fight.Player->WatchAwakening(Fight.Elite));
    }
    Fight.Hit(Fight.PlayerASC, Fight.EliteASC, 20.0f);
    TestFalse(TEXT("The fourth confirmed player hit starts awakening"), Fight.Player->WatchAwakening(Fight.Elite));

    // 각성 직후 같은 프레임의 추가 공격에도 플레이어 보호가 이미 적용돼 있어야 한다.
    Fight.Hit(Fight.EliteASC, Fight.PlayerASC, 10.0f);
    TestEqual(TEXT("Awakening protects the player immediately"), Fight.PlayerASC->GetNumericAttribute(ULMCombatAttributeSet::GetHealthAttribute()), 100.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMAwakeningParryTest, "Lumia.Combat.Awakening.TwoEliteParries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 다른 몬스터의 패링을 제외하고 실제 패링 성공 수신 경로의 두 번째 결과를 사용한다.
bool FLMAwakeningParryTest::RunTest(const FString& Parameters)
{
    FLMAwakeningTestWorld Fight;
    TestTrue(TEXT("Start the watched fight"), Fight.Player->WatchAwakening(Fight.Elite));
    Fight.Parry(Fight.OtherMob);
    Fight.Parry(Fight.OtherMob);
    Fight.Parry(Fight.Elite);
    TestTrue(TEXT("One elite parry does not start awakening"), Fight.Player->WatchAwakening(Fight.Elite));
    Fight.Parry(Fight.Elite);
    TestFalse(TEXT("The second elite parry starts awakening even without reaction animation"), Fight.Player->WatchAwakening(Fight.Elite));

    Fight.Player->StopAwakeningWatch();
    TestTrue(TEXT("Retry starts a new watch"), Fight.Player->WatchAwakening(Fight.Elite));
    Fight.Parry(Fight.Elite);
    TestTrue(TEXT("Retry does not keep old parry count"), Fight.Player->WatchAwakening(Fight.Elite));
    Fight.Parry(Fight.Elite);
    TestFalse(TEXT("The retry also starts on its second parry"), Fight.Player->WatchAwakening(Fight.Elite));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMAwakeningHealthTest, "Lumia.Combat.Awakening.PlayerHealthProtection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 기존 30% 조건과 치명 피해 보호는 새 횟수 조건을 추가해도 그대로 동작해야 한다.
bool FLMAwakeningHealthTest::RunTest(const FString& Parameters)
{
    FLMAwakeningTestWorld Fight;
    TestTrue(TEXT("Start watching the elite"), Fight.Player->WatchAwakening(Fight.Elite));
    Fight.Hit(Fight.EliteASC, Fight.PlayerASC, 69.0f);
    TestTrue(TEXT("31 health does not start awakening"), Fight.Player->WatchAwakening(Fight.Elite));
    Fight.Hit(Fight.EliteASC, Fight.PlayerASC, 1.0f);
    TestFalse(TEXT("Exactly 30 health starts awakening"), Fight.Player->WatchAwakening(Fight.Elite));
    Fight.Player->StopAwakeningWatch();
    Fight.PlayerASC->SetNumericAttributeBase(ULMCombatAttributeSet::GetHealthAttribute(), 100.0f);
    TestTrue(TEXT("A new fight can watch again"), Fight.Player->WatchAwakening(Fight.Elite));
    Fight.Hit(Fight.EliteASC, Fight.PlayerASC, 1000.0f);
    TestEqual(TEXT("A lethal elite hit leaves one health for awakening"), Fight.PlayerASC->GetNumericAttribute(ULMCombatAttributeSet::GetHealthAttribute()), 1.0f);
    TestFalse(TEXT("Lethal damage also starts awakening"), Fight.Player->WatchAwakening(Fight.Elite));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMAwakeningResetTest, "Lumia.Combat.Awakening.ResetAndDeferredEvent", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 중단은 누적을 비우고 각성 알림은 피해 계산이 끝난 뒤 다음 틱에 한 번 전달한다.
bool FLMAwakeningResetTest::RunTest(const FString& Parameters)
{
    FLMAwakeningTestWorld Fight;
    Fight.Player->WatchAwakening(Fight.Elite);
    for (int32 HitIndex = 0; HitIndex < 3; ++HitIndex)
        Fight.Hit(Fight.PlayerASC, Fight.EliteASC, 1.0f);
    Fight.Player->StopAwakeningWatch();
    Fight.Hit(Fight.PlayerASC, Fight.EliteASC, 1.0f);
    TestTrue(TEXT("Hits while stopped cannot start awakening"), Fight.Player->WatchAwakening(Fight.Elite));
    for (int32 HitIndex = 0; HitIndex < 3; ++HitIndex)
    {
        Fight.Hit(Fight.PlayerASC, Fight.EliteASC, 1.0f);
        TestTrue(TEXT("Retry requires four fresh hits"), Fight.Player->WatchAwakening(Fight.Elite));
    }

    // 기존 공개 종료 함수를 수신자로 연결하여 알림의 실제 전달 시점을 관찰한다.
    Fight.Player->OnAwakeningStarted.AddDynamic(Fight.Player, &ALMPlayerCharacter::StopAwakeningWatch);
    Fight.Hit(Fight.PlayerASC, Fight.EliteASC, 1.0f);
    TestFalse(TEXT("The event does not run inside the damage callback"), Fight.Player->WatchAwakening(Fight.Elite));
    Fight.World->GetTimerManager().Tick(0.1f);
    TestTrue(TEXT("The next tick delivers the existing awakening event"), Fight.Player->WatchAwakening(Fight.Elite));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMAwakeningPIETest, "Lumia.Combat.AwakeningPIE.TriggerAndDoor", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 실행 중인 실제 방의 네 번째 적중 진입과 처형 완료 알림에 따른 문 개방을 확인한다.
bool FLMAwakeningPIETest::RunTest(const FString& Parameters)
{
    // 자동 검사 시작은 기존 PIE를 종료하므로 검사 안에서 별도 플레이 세션을 시작한다.
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(2.0f));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]()
    {
        [this]()
        {
            UWorld* PlayWorld = GEditor ? GEditor->PlayWorld : nullptr;
            if (!TestNotNull(TEXT("Start PIE in LV_LM_Main before this integration test"), PlayWorld)) return false;
            AActor* Room = nullptr;
            for (TActorIterator<AActor> ActorIt(PlayWorld); ActorIt; ++ActorIt)
            {
                if (ActorIt->GetClass()->GetName() == TEXT("BP_LM_CombatArea_Awakening_C"))
                {
                    Room = *ActorIt;
                    break;
                }
            }
            ALMPlayerCharacter* PlayerBody = Cast<ALMPlayerCharacter>(UGameplayStatics::GetPlayerPawn(PlayWorld, 0));
            if (!TestNotNull(TEXT("Awakening room exists"), Room) || !TestNotNull(TEXT("Playable character exists"), PlayerBody)) return false;
            const FObjectPropertyBase* EliteProperty = FindFProperty<FObjectPropertyBase>(Room->GetClass(), TEXT("Elite"));
            const FObjectPropertyBase* DoorProperty = FindFProperty<FObjectPropertyBase>(Room->GetClass(), TEXT("TerrariumDoor"));
            ALMFieldMonsterCharacter* EliteBody = EliteProperty ? Cast<ALMFieldMonsterCharacter>(EliteProperty->GetObjectPropertyValue_InContainer(Room)) : nullptr;
            AActor* Door = DoorProperty ? Cast<AActor>(DoorProperty->GetObjectPropertyValue_InContainer(Room)) : nullptr;
            if (!TestNotNull(TEXT("Room has its elite"), EliteBody) || !TestNotNull(TEXT("Room has its terrarium door"), Door)) return false;
            UStaticMeshComponent* DoorMesh = Door->FindComponentByClass<UStaticMeshComponent>();
            if (!TestNotNull(TEXT("The reused door has a mesh"), DoorMesh)) return false;
            const float ClosedDoorZ = DoorMesh->GetComponentLocation().Z;
            const FBoolProperty* OpenProperty = FindFProperty<FBoolProperty>(Door->GetClass(), TEXT("bOpenStarted"));
            if (!TestNotNull(TEXT("The reused door exposes its open state"), OpenProperty)) return false;
            TestFalse(TEXT("The terrarium is closed before execution"), OpenProperty->GetPropertyValue_InContainer(Door));
        
            // 일반 몬스터·등장 연출은 기존 연결을 유지하고 이번 변경의 시작 경계부터 실행한다.
            UFunction* FindPlayer = Room->FindFunctionChecked(TEXT("FindPlayer"));
            FStructOnScope FindArguments(FindPlayer);
            Room->ProcessEvent(FindPlayer, FindArguments.GetStructMemory());
            Room->ProcessEvent(Room->FindFunctionChecked(TEXT("StartEliteFight")), nullptr);
            ULMAttackData* HitData = NewObject<ULMAttackData>(PlayWorld);
            const float EliteHealthBefore = EliteBody->GetAbilitySystemComponent()->GetNumericAttribute(ULMCombatAttributeSet::GetHealthAttribute());
            const FNameProperty* StepProperty = FindFProperty<FNameProperty>(Room->GetClass(), TEXT("RoomStep"));
            if (!TestNotNull(TEXT("Room has its progression state"), StepProperty)) return false;
            for (int32 HitIndex = 0; HitIndex < 3; ++HitIndex)
                EliteBody->ReceiveCombatDamage(PlayerBody, HitData, FHitResult());
            TestEqual(TEXT("Three hits preserve the elite fight"), StepProperty->GetPropertyValue_InContainer(Room), FName(TEXT("EliteFight")));
            EliteBody->ReceiveCombatDamage(PlayerBody, HitData, FHitResult());
            TestEqual(TEXT("Four actual hits apply the elite's fixed one damage"), EliteBody->GetAbilitySystemComponent()->GetNumericAttribute(ULMCombatAttributeSet::GetHealthAttribute()), EliteHealthBefore - 4.0f);
        
            const double StartedAt = FPlatformTime::Seconds();
            ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, RoomWeak = TWeakObjectPtr<AActor>(Room), EliteWeak = TWeakObjectPtr<ALMFieldMonsterCharacter>(EliteBody), PlayerWeak = TWeakObjectPtr<ALMPlayerCharacter>(PlayerBody), DoorWeak = TWeakObjectPtr<AActor>(Door), MeshWeak = TWeakObjectPtr<UStaticMeshComponent>(DoorMesh), ClosedDoorZ, StartedAt, bCompleted = false]() mutable
            {
                if (!RoomWeak.IsValid() || !EliteWeak.IsValid() || !PlayerWeak.IsValid() || !DoorWeak.IsValid() || !MeshWeak.IsValid())
                {
                    AddError(TEXT("The PIE actors disappeared during the room test."));
                    return true;
                }
                if (FPlatformTime::Seconds() - StartedAt > 12.0)
                {
                    const FName LastStep = FindFProperty<FNameProperty>(RoomWeak->GetClass(), TEXT("RoomStep"))->GetPropertyValue_InContainer(RoomWeak.Get());
                    AddError(FString::Printf(TEXT("Awakening/door timeout: Step=%s, CompletionSent=%d, DoorRise=%.1f"), *LastStep.ToString(), bCompleted, MeshWeak->GetComponentLocation().Z - ClosedDoorZ));
                    return true;
                }
                const FName Step = FindFProperty<FNameProperty>(RoomWeak->GetClass(), TEXT("RoomStep"))->GetPropertyValue_InContainer(RoomWeak.Get());
                if (!bCompleted)
                {
                    if (Step != TEXT("Awakening") && Step != TEXT("QTE")) return false;
                    TestFalse(TEXT("Starting the cinematic does not open the door"), FindFProperty<FBoolProperty>(DoorWeak->GetClass(), TEXT("bOpenStarted"))->GetPropertyValue_InContainer(DoorWeak.Get()));
                    // 이 검사는 QTE 입력·영상의 검사가 아니라 기존 최종타와 정상 종료 알림의 소비 계약을 확인한다.
                    TestTrue(TEXT("The existing first cinematic hit succeeds"), EliteWeak->ApplySceneHit(PlayerWeak.Get(), false));
                    TestTrue(TEXT("The existing final cinematic hit executes the elite"), EliteWeak->ApplySceneHit(PlayerWeak.Get(), true));
                    FindFProperty<FBoolProperty>(RoomWeak->GetClass(), TEXT("bFinalHitDone"))->SetPropertyValue_InContainer(RoomWeak.Get(), true);
                    UFunction* SceneEnd = RoomWeak->FindFunctionChecked(TEXT("OnSceneEnd"));
                    FStructOnScope SceneArguments(SceneEnd);
                    UObject* Sequence = FindFProperty<FObjectPropertyBase>(RoomWeak->GetClass(), TEXT("CurrentSequence"))->GetObjectPropertyValue_InContainer(RoomWeak.Get());
                    FindFProperty<FObjectPropertyBase>(SceneEnd, TEXT("Sequence"))->SetObjectPropertyValue_InContainer(SceneArguments.GetStructMemory(), Sequence);
                    FindFProperty<FBoolProperty>(SceneEnd, TEXT("bFinished"))->SetPropertyValue_InContainer(SceneArguments.GetStructMemory(), true);
                    RoomWeak->ProcessEvent(SceneEnd, SceneArguments.GetStructMemory());
                    TestFalse(TEXT("The executed elite is dead"), EliteWeak->IsAliveForCombat());
                    TestTrue(TEXT("Normal execution completion opens the door"), FindFProperty<FBoolProperty>(DoorWeak->GetClass(), TEXT("bOpenStarted"))->GetPropertyValue_InContainer(DoorWeak.Get()));
                    bCompleted = true;
                    return false;
                }
                if (MeshWeak->GetComponentLocation().Z < ClosedDoorZ + 275.0f) return false;
                TestEqual(TEXT("The completed room keeps its finished state"), Step, FName(TEXT("RoomCleared")));
                FHitResult DoorwayHit;
                const bool bBlocked = RoomWeak->GetWorld()->LineTraceSingleByChannel(DoorwayHit, FVector(-6000.0, 1125.0, 80.0), FVector(-6250.0, 1125.0, 80.0), ECC_Visibility);
                TestFalse(TEXT("The open terrarium passage is no longer blocked"), bBlocked);
                return true;
            }));
            return true;
        }();
    // 실패 경로에서도 플레이 상태를 남기지 않도록 문 확인 뒤 종료를 예약한다.
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
    }));
    return true;
}

#endif
