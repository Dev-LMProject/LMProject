#include "LMCombat/LMAbilityTaskWeaponHitTrace.h"

#include "Abilities/GameplayAbility.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LMCharacter/LMBaseCharacter.h"
#include "LMCharacter/LMBossMonsterCharacter.h"
#include "LMCharacter/LMFieldMonsterCharacter.h"
#include "LMCharacter/LMPlayerCharacter.h"
#include "LMCombat/LMAnimNotifyStateAttackHitWindow.h"
#include "LMCombat/LMAttackData.h"
#include "LMCombat/LMCombatAttributeSet.h"
#include "LMInterface/LMBreakable.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "Misc/FrameRate.h"
#include "Templates/UnrealTemplate.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

// 섹션을 건너뛰어도 이전 섹션에서 다음 공격의 이펙트를 미리 보여 주지 않는다.
void FLMWeaponHitWindowState::SetEffectTime(float SectionStart, FFrameRate FrameRate, int32 LeadFrames)
{
    const float LeadSeconds = FrameRate.IsValid() ? static_cast<float>(FrameRate.AsInterval() * FMath::Clamp(LeadFrames, 1, 12)) : 0.0f;
    // 프레임을 초로 바꿀 때의 반올림 오차로 선행 시점이 한 틱 밀리지 않게 한다.
    EffectTime = LeadSeconds > 0.0f ? FMath::Max(SectionStart, StartTime - LeadSeconds - UE_KINDA_SMALL_NUMBER) : StartTime;
}


// 선행 구간을 건너뛴 실제 Begin은 보충하고 이미 재생한 같은 타는 중복 처리하지 않는다.
bool FLMWeaponHitWindowState::TakeEffect(float Position, bool bAtWindowBegin)
{
    if (!bAtWindowBegin)
    {
        if (Position < EffectTime || Position >= EndTime)
        {
            bEffectPlayed = false;
            return false;
        }
        if (Position >= StartTime) return false;
    }
    if (bEffectPlayed) return false;
    bEffectPlayed = true;
    return true;  
}

/** 입력만 보관하고 실제 검증과 이벤트 연결은 Activate에서 수행한다. */
ULMAbilityTaskWeaponHitTrace* ULMAbilityTaskWeaponHitTrace::CreateWeaponHitTraceTask(UGameplayAbility* OwningAbility, UAnimMontage* InAttackMontage, ULMAttackData* InAttackData)
{
    if (!IsValid(OwningAbility))
    {
        return nullptr;
    }

    ULMAbilityTaskWeaponHitTrace* Task = NewAbilityTask<ULMAbilityTaskWeaponHitTrace>(OwningAbility);
    Task->AttackMontage = InAttackMontage;
    Task->AttackData = InAttackData;

    return Task;
}

/** 몽타주의 타격 구간들을 수집하고 이번 공격 실행의 알림을 구독한다. */
void ULMAbilityTaskWeaponHitTrace::Activate()
{
    Super::Activate();

    AttackerCharacter = IsValid(Ability.Get()) ? Cast<ALMBaseCharacter>(Ability->GetAvatarActorFromActorInfo()) : nullptr;
    // 타격 시점의 다른 공격에 귀속되지 않도록 시작할 때 실행 번호를 보관한다.
    if (const ALMBossMonsterCharacter* Boss = Cast<ALMBossMonsterCharacter>(AttackerCharacter.Get()))
        BossAttackRun = Boss->GetPatternRun(Ability->GetCurrentAbilitySpecHandle());
    AttackerMesh = AttackerCharacter.IsValid() ? AttackerCharacter->GetMesh() : nullptr;
    AttackerAnimInstance = AttackerMesh.IsValid() ? AttackerMesh->GetAnimInstance() : nullptr;

    if (!AttackerCharacter.IsValid() || !AttackerMesh.IsValid() || !AttackerAnimInstance.IsValid() || !IsValid(AttackMontage.Get()) || !IsValid(AttackData.Get()))
    {
        StopTraceWithWarning(TEXT("Missing attacker, mesh, animation instance, montage or default attack data."));
        return;
    }

    // 플레이어 낙하 GA는 기존 판정만 사용한다. 같은 공격 데이터를 쓰는 다른 GA에는 영향을 주지 않는다.
    bPlayAttackFeedback = !(AttackerCharacter->IsA<ALMPlayerCharacter>() && Ability->GetAssetTags().HasTag(LMGameplayTags::Ability_Attack_Plunge));
    const FFrameRate FrameRate = AttackMontage->GetSamplingFrameRate();
    for (const FAnimNotifyEvent& NotifyEvent : AttackMontage->Notifies)
    {
        ULMAnimNotifyStateAttackHitWindow* WindowNotify = Cast<ULMAnimNotifyStateAttackHitWindow>(NotifyEvent.NotifyStateClass.Get());

        if (!IsValid(WindowNotify))
        {
            continue;
        }

        // 해당 타격에 별도 데이터가 없으면 GA에 지정한 기본 데이터를 사용한다.
        ULMAttackData* WindowData = IsValid(WindowNotify->AttackDataOverride.Get()) ? WindowNotify->AttackDataOverride.Get() : AttackData.Get();

        if (!IsValid(WindowData) || !FMath::IsFinite(WindowData->BaseDamage) || WindowData->BaseDamage < 0.0f || !FMath::IsFinite(WindowData->TraceRadius) || WindowData->TraceRadius <= 0.0f || WindowData->TraceChannel >= ECC_MAX || WindowData->TraceChannel == ECC_OverlapAll_Deprecated)
        {
            StopTraceWithWarning(TEXT("Check attack data, trace channel and positive radius."));
            return;
        }

        // 새 DA처럼 아직 배열이 비어 있으면 기존 기본 소켓 쌍을 사용한다.
        const FLMTraceSocketPair DefaultPair{WindowData->TraceStartSocket, WindowData->TraceEndSocket};
        TConstArrayView<FLMTraceSocketPair> SocketPairs(WindowData->TraceSocketPairs);
        if (SocketPairs.IsEmpty()) SocketPairs = MakeArrayView(&DefaultPair, 1);

        USkeletalMeshComponent* SocketMesh = AttackerCharacter->FindTraceSocketMesh(SocketPairs);
        if (!SocketMesh)
        {
            StopTraceWithWarning(TEXT("Each socket pair needs distinct start and end sockets, and all pairs must be on the same body or pose follower mesh."));
            return;
        }

        const float StartTime = NotifyEvent.GetTriggerTime();
        const float EndTime = NotifyEvent.GetEndTriggerTime();

        if (!FMath::IsFinite(StartTime) || !FMath::IsFinite(EndTime) || EndTime <= StartTime || NotifyEvent.MontageTickType != EMontageNotifyTickType::BranchingPoint)
        {
            StopTraceWithWarning(TEXT("Each hit window needs a positive duration and Branching Point timing."));
            return;
        }

        const int32 SectionIndex = AttackMontage->GetSectionIndexFromPosition(StartTime);

        if (SectionIndex == INDEX_NONE)
        {
            StopTraceWithWarning(TEXT("A hit window is outside the montage sections."));
            return;
        }

        float SectionStart = 0.0f;
        float SectionEnd = 0.0f;
        AttackMontage->GetSectionStartAndEndTime(SectionIndex, SectionStart, SectionEnd);

        // 섹션 시작·끝에 걸친 타격창은 점프나 반복 경계와 충돌하므로 허용하지 않는다.
        if (StartTime <= SectionStart + UE_KINDA_SMALL_NUMBER || EndTime >= SectionEnd - UE_KINDA_SMALL_NUMBER)
        {
            StopTraceWithWarning(TEXT("Place each hit window strictly inside one montage section."));
            return;
        }

        for (const FLMWeaponHitWindowState& ExistingWindow : HitWindows)
        {
            // 타격창끼리 겹치거나 같은 경계 시간을 공유하지 않게 한다.
            if (ExistingWindow.Notify.Get() == WindowNotify || (StartTime <= ExistingWindow.EndTime + UE_KINDA_SMALL_NUMBER && EndTime >= ExistingWindow.StartTime - UE_KINDA_SMALL_NUMBER))
            {
                StopTraceWithWarning(TEXT("Separate hit windows and use a distinct NotifyState placement for each hit."));
                return;
            }
        }

        FLMWeaponHitWindowState& Window = HitWindows.AddDefaulted_GetRef();
        Window.Notify = WindowNotify;
        Window.AttackData = WindowData;
        Window.SocketMesh = SocketMesh;
        Window.StartTime = StartTime;
        Window.EndTime = EndTime;
        Window.SetEffectTime(SectionStart, FrameRate, WindowNotify->EffectLeadFrames);
        Window.SocketPairs.Reserve(SocketPairs.Num());
        for (const FLMTraceSocketPair& Pair : SocketPairs)
            Window.SocketPairs.AddDefaulted_GetRef().Sockets = Pair;
    }

    if (HitWindows.IsEmpty())
    {
        StopTraceWithWarning(TEXT("Add LM Attack Hit Window to this attack montage."));
        return;
    }

    FAnimMontageInstance* Instance = AttackerAnimInstance->GetActiveInstanceForMontage(AttackMontage.Get());
    MontageInstanceID = Instance ? Instance->GetInstanceID() : INDEX_NONE;

    // Notify 이벤트의 float 값에 담긴 실행 ID와 정확하게 비교할 수 있는 범위다.
    if (MontageInstanceID < 0 || MontageInstanceID > 16777216 || !GetValidAttackInstance())
    {
        StopTraceWithWarning(TEXT("The attack montage execution or attacker combat attributes are not ready."));
        return;
    }

    HitWindowEventTags.AddTag(LMGameplayTags::Event_Combat_HitWindow_Begin);
    HitWindowEventTags.AddTag(LMGameplayTags::Event_Combat_HitWindow_End);
    HitWindowEventTags.AddTag(LMGameplayTags::Event_Combat_HitWindow_Cancel);

    // Notify에서는 경계만 받고, 실제 소켓 위치는 포즈 갱신 완료 후 읽는다.
    GameplayEventHandle = AbilitySystemComponent->AddGameplayEventTagContainerDelegate(HitWindowEventTags, FGameplayEventTagMulticastDelegate::FDelegate::CreateUObject(this, &ULMAbilityTaskWeaponHitTrace::HandleHitWindowEvent));
    PoseFinalizedHandle = AttackerMesh->RegisterOnBoneTransformsFinalizedDelegate(FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &ULMAbilityTaskWeaponHitTrace::HandlePoseFinalized));

    if (!GameplayEventHandle.IsValid() || !PoseFinalizedHandle.IsValid())
    {
        StopTraceWithWarning(TEXT("Failed to register hit-window or pose callbacks."));
        return;
    }

    // 섹션 첫 프레임이 선행 구간이면 첫 포즈 콜백까지 기다리지 않는다.
    if (!bPlayAttackFeedback || !Instance->IsPlaying()) return;
    const float InitialPosition = Instance->GetPosition();
    for (FLMWeaponHitWindowState& Window : HitWindows)
    {
        if (!UpdateWindowEffect(Window, InitialPosition, false)) return;
    }
}

/** 같은 공격 실행인지 검사하되 특수 공격의 Montage Pause 상태는 유지한다. */
FAnimMontageInstance* ULMAbilityTaskWeaponHitTrace::GetValidAttackInstance() const
{
    ALMBaseCharacter* Attacker = AttackerCharacter.Get();
    UAbilitySystemComponent* AttackerASC = AbilitySystemComponent.Get();

    if (bStopped || !IsValid(Ability.Get()) || !Ability->IsActive() || !IsValid(Attacker) || Attacker->IsActorBeingDestroyed() || !Attacker->HasAuthority() || !IsValid(AttackerASC) || !AttackerMesh.IsValid() || !AttackerAnimInstance.IsValid() || !IsValid(AttackMontage.Get()) || !IsValid(AttackData.Get()))
    {
        return nullptr;
    }

    // PlayerState가 ASC를 소유해도 실제 공격 몸체인 Avatar는 일치해야 한다.
    if (Ability->GetAvatarActorFromActorInfo() != Attacker || Attacker->GetAbilitySystemComponent() != AttackerASC || AttackerASC->GetAvatarActor() != Attacker || AttackerASC->GetAnimatingAbility() != Ability.Get() || Ability->GetCurrentMontage() != AttackMontage.Get() || Attacker->GetMesh() != AttackerMesh.Get() || AttackerMesh->GetAnimInstance() != AttackerAnimInstance.Get())
    {
        return nullptr;
    }

    const ULMCombatAttributeSet* AttackerAttributes = AttackerASC->GetSet<ULMCombatAttributeSet>();

    if (!AttackerAttributes || !FMath::IsFinite(AttackerAttributes->GetHealth()) || AttackerAttributes->GetHealth() <= 0.0f || AttackerASC->HasMatchingGameplayTag(LMGameplayTags::State_Dead) || AttackerASC->HasMatchingGameplayTag(LMGameplayTags::State_Stunned))
    {
        return nullptr;
    }

    FAnimMontageInstance* Instance = AttackerAnimInstance->GetActiveInstanceForMontage(AttackMontage.Get());

    // IsPlaying은 Pause 때 false가 되므로 여기서는 종료 조건으로 사용하지 않는다.
    if (!Instance || Instance->GetInstanceID() != MontageInstanceID || Instance->IsStopped() || !FMath::IsFinite(Instance->GetPlayRate()) || Instance->GetPlayRate() <= 0.0f || !FMath::IsFinite(AttackMontage->RateScale) || AttackMontage->RateScale <= 0.0f)
    {
        return nullptr;
    }

    return Instance;
}

// 타격마다 별도로 소비하며 Cue 콜백이 공격을 바꾼 경우 이전 실행을 중단한다.
bool ULMAbilityTaskWeaponHitTrace::UpdateWindowEffect(FLMWeaponHitWindowState& Window, float Position, bool bAtWindowBegin)
{
    if (!bPlayAttackFeedback || !Window.TakeEffect(Position, bAtWindowBegin) || !Window.SocketMesh.IsValid()) return true;
    const uint32 BeforeCue = TraceRevision;
    AttackerCharacter->ExecuteAttackCue(LMGameplayTags::Cue_Combat_Attack, Window.AttackData.Get(), Window.SocketMesh.Get());
    return BeforeCue == TraceRevision && GetValidAttackInstance() != nullptr;
}

/** 이벤트의 공격자·몽타주·재생 ID·Notify 객체를 확인한 뒤 해당 타격창만 변경한다. */
void ULMAbilityTaskWeaponHitTrace::HandleHitWindowEvent(FGameplayTag EventTag, const FGameplayEventData* Payload)
{
    FAnimMontageInstance* Instance = GetValidAttackInstance();

    if (!Payload || !Instance)
    {
        return;
    }

    if (Payload->Instigator.Get() != AttackerCharacter.Get() || Payload->OptionalObject.Get() != AttackMontage.Get() || !FMath::IsFinite(Payload->EventMagnitude) || Payload->EventMagnitude != static_cast<float>(MontageInstanceID))
    {
        return;
    }

    for (FLMWeaponHitWindowState& Window : HitWindows)
    {
        if (Window.Notify.Get() != Payload->OptionalObject2.Get())
        {
            continue;
        }

        if (EventTag == LMGameplayTags::Event_Combat_HitWindow_Begin)
        {
            const float Position = Instance->GetPosition();

            // 중복 Begin으로 이미 맞힌 대상 목록이 지워지는 것을 막는다.
            if (Window.bOpen || Position < Window.StartTime - UE_KINDA_SMALL_NUMBER || Position > Window.EndTime + UE_KINDA_SMALL_NUMBER)
            {
                return;
            }

            // 한 게임 틱에 선행 시점과 Begin을 함께 넘긴 경우에도 판정을 열기 전에 한 번 재생한다.
            if (!UpdateWindowEffect(Window, Position, true)) return;
            Window.ProcessedReceivers.Reset();
            Window.bOpen = true;
            Window.bPendingLastPose = false;
            ++TraceRevision;
            if (bPlayAttackFeedback && Window.SocketMesh.IsValid())
                AttackerCharacter->ExecuteAttackCue(LMGameplayTags::Cue_Combat_AttackSound, Window.AttackData.Get(), Window.SocketMesh.Get());
        }
        else if (EventTag == LMGameplayTags::Event_Combat_HitWindow_End && Window.bOpen)
        {
            // End 알림 시점에는 뼈 갱신 전일 수 있으므로 마지막 완료 포즈를 한 번 기다린다.
            Window.bOpen = false;
            Window.bPendingLastPose = true;
            Window.bEffectPlayed = false;
            ++TraceRevision;
        }
        else if (EventTag == LMGameplayTags::Event_Combat_HitWindow_Cancel && (Window.bOpen || Window.bPendingLastPose))
        {
            // 취소된 타격은 남은 경로를 보충해서 피해를 주지 않는다.
            Window.bOpen = false;
            Window.bPendingLastPose = false;
            Window.bEffectPlayed = false;
            ++TraceRevision;
        }

        return;
    }
}

/** 연속된 포즈의 검 경로를 타격창 시간으로 자르고 일시정지·점프 구간을 제외한다. */
void ULMAbilityTaskWeaponHitTrace::HandlePoseFinalized()
{
    if (bStopped || bProcessingPose)
    {
        return;
    }

    // 피해 콜백에서 포즈 갱신이 재진입해도 같은 샘플을 중첩 처리하지 않는다.
    TGuardValue<bool> ProcessingGuard(bProcessingPose, true);

    FAnimMontageInstance* Instance = GetValidAttackInstance();
    UWorld* World = GetWorld();

    if (!Instance || !World)
    {
        EndTask();
        return;
    }

    const float Position = Instance->GetPosition();
    const double WorldTime = World->GetTimeSeconds();

    if (!FMath::IsFinite(Position) || !FMath::IsFinite(WorldTime))
    {
        StopTraceWithWarning(TEXT("Invalid montage position or world time."));
        return;
    }

    const float PositionDelta = Position - PreviousMontagePosition;
    const double TimeDelta = WorldTime - PreviousWorldTime;

    if (bHasPreviousPose && FMath::IsNearlyZero(PositionDelta) && FMath::IsNearlyZero(TimeDelta))
    {
        return;
    }

    const UCharacterMovementComponent* Movement = AttackerCharacter->GetCharacterMovement();
    const bool bMontagePositionChanged = !bHasPreviousPose || !FMath::IsNearlyZero(PositionDelta);

    // 엔진이 실제로 진행한 시간과 비교하여 섹션 점프를 정상 재생으로 오인하지 않는다.
    // shortcut: 0.1초를 넘는 포즈 공백은 연결하지 않는다. 저프레임 보상이 필요하면 별도 세분화가 필요하다.
    const bool bContinuousPose = bHasPreviousPose && TimeDelta > 0.0 && TimeDelta <= 0.1 && PositionDelta > 0.0f && FMath::IsNearlyEqual(Instance->GetPreviousPosition(), PreviousMontagePosition, 0.002f) && FMath::IsNearlyEqual(Instance->GetDeltaMoved(), PositionDelta, 0.002f) && (!Movement || !Movement->bJustTeleported);

    for (FLMWeaponHitWindowState& Window : HitWindows)
    {
        const ULMAttackData* WindowData = Window.AttackData.Get();
        const USkeletalMeshComponent* SocketMesh = Window.SocketMesh.Get();

        if (!IsValid(WindowData) || !IsValid(SocketMesh))
        {
            StopTraceWithWarning(TEXT("A hit window lost its attack data or socket mesh."));
            return;
        }

        // 현재 실제로 재생 중인 위치만 검사해 점프로 지나친 타격창의 이펙트를 배제한다.
        if (Instance->IsPlaying() && !UpdateWindowEffect(Window, Position, false)) return;

        // 피해 콜백 전에 모든 쌍의 위치를 읽고, 닫힌 타격창도 다음 Begin에 쓸 자세를 보관한다.
        for (FLMWeaponHitPairState& Pair : Window.SocketPairs)
        {
            const FVector SocketStart = SocketMesh->GetSocketLocation(Pair.Sockets.StartSocket);
            const FVector SocketEnd = SocketMesh->GetSocketLocation(Pair.Sockets.EndSocket);

            if (SocketStart.ContainsNaN() || SocketEnd.ContainsNaN())
            {
                StopTraceWithWarning(TEXT("Invalid hit window socket position."));
                return;
            }

            // 첫 자세나 점프 뒤에는 이전 위치를 연결하지 않는다.
            Pair.PreviousStart = bContinuousPose ? Pair.CurrentStart : SocketStart;
            Pair.PreviousEnd = bContinuousPose ? Pair.CurrentEnd : SocketEnd;
            Pair.CurrentStart = SocketStart;
            Pair.CurrentEnd = SocketEnd;
        }

        if (!Window.bOpen && !Window.bPendingLastPose)
            continue;

        float FromAlpha = 1.0f;
        float ToAlpha = 1.0f;
        bool bTrace = bMontagePositionChanged && Instance->IsPlaying() && Position >= Window.StartTime && Position < Window.EndTime;

        if (bContinuousPose)
        {
            const float From = FMath::Max(PreviousMontagePosition, Window.StartTime);
            const float To = FMath::Min(Position, Window.EndTime);
            bTrace = From < To;

            // 모든 소켓 쌍에 같은 타격창 경계 시간을 적용한다.
            if (bTrace)
            {
                FromAlpha = FMath::Clamp((From - PreviousMontagePosition) / PositionDelta, 0.0f, 1.0f);
                ToAlpha = FMath::Clamp((To - PreviousMontagePosition) / PositionDelta, 0.0f, 1.0f);
            }
        }

        if (bTrace)
        {
            for (const FLMWeaponHitPairState& Pair : Window.SocketPairs)
            {
                const FVector FromStart = FMath::Lerp(Pair.PreviousStart, Pair.CurrentStart, FromAlpha);
                const FVector FromEnd = FMath::Lerp(Pair.PreviousEnd, Pair.CurrentEnd, FromAlpha);
                const FVector ToStart = FMath::Lerp(Pair.PreviousStart, Pair.CurrentStart, ToAlpha);
                const FVector ToEnd = FMath::Lerp(Pair.PreviousEnd, Pair.CurrentEnd, ToAlpha);

                // 한 타격창에 속한 쌍은 피격 기록을 함께 쓴다.
                if (!TraceWeaponMovement(Window, FromStart, FromEnd, ToStart, ToEnd))
                {
                    bHasPreviousPose = false;
                    return;
                }
            }
        }

        Window.bPendingLastPose = false;
        if (Position < Window.StartTime || Position >= Window.EndTime)
            Window.bOpen = false;
    }

    PreviousMontagePosition = Position;
    PreviousWorldTime = WorldTime;
    bHasPreviousPose = true;
}

// 소켓 쌍 사이를 구체로 훑고 타격창마다 대상에 한 번 피해를 요청한다.
bool ULMAbilityTaskWeaponHitTrace::TraceWeaponMovement(FLMWeaponHitWindowState& Window, const FVector& PreviousStart, const FVector& PreviousEnd, const FVector& CurrentStart, const FVector& CurrentEnd)
{
    const ULMAttackData* WindowData = Window.AttackData.Get();
    UWorld* World = GetWorld();
    ALMBaseCharacter* Attacker = AttackerCharacter.Get();

    if (!World || !GetValidAttackInstance())
    {
        EndTask();
        return false;
    }

    if (!IsValid(WindowData) || !FMath::IsFinite(WindowData->TraceRadius) || WindowData->TraceRadius <= 0.0f)
    {
        StopTraceWithWarning(TEXT("Invalid trace radius or attack data."));
        return false;
    }

    const uint32 InvocationRevision = TraceRevision;
    const float Radius = WindowData->TraceRadius;
    const double BladeLength = FMath::Max(FVector::Dist(PreviousStart, PreviousEnd), FVector::Dist(CurrentStart, CurrentEnd));
    const double RequiredSegments = BladeLength / Radius;

    // 정수 변환과 마지막 인덱스 증가가 유효한 범위인지 확인한다.
    if (!FMath::IsFinite(RequiredSegments) || RequiredSegments > MAX_int32 - 1)
    {
        UE_LOG(LogTemp, Warning, TEXT("[LMWeaponHitTrace] %s: Invalid sweep segment count."), *GetNameSafe(Attacker));
        return true;
    }

    const int32 Segments = FMath::Max(1, FMath::CeilToInt32(RequiredSegments));

    FCollisionQueryParams Query(SCENE_QUERY_STAT(LMWeaponHitTrace), false, Attacker);
    Query.bFindInitialOverlaps = true;

    // 공격자에게 붙은 별도 Actor도 자신의 공격을 막지 않도록 제외한다.
    TArray<AActor*> AttachedActors;
    Attacker->GetAttachedActors(AttachedActors, true, true);
    Query.AddIgnoredActors(AttachedActors);

    for (int32 Index = 0; Index <= Segments; ++Index)
    {
        // 피해 콜백에서 섹션이 바뀌었다면 이전 구간의 나머지 후보를 처리하지 않는다.
        if (TraceRevision != InvocationRevision)
        {
            return false;
        }

        if (!GetValidAttackInstance())
        {
            EndTask();
            return false;
        }

        const double Alpha = static_cast<double>(Index) / Segments;
        const FVector SweepStart = FMath::Lerp(PreviousStart, PreviousEnd, Alpha);
        const FVector SweepEnd = FMath::Lerp(CurrentStart, CurrentEnd, Alpha);

        TArray<FHitResult> Hits;

        // 반환 bool은 Block 여부다. Overlap 대상도 결과 배열에서 확인한다.
        World->SweepMultiByChannel(Hits, SweepStart, SweepEnd, FQuat::Identity, WindowData->TraceChannel, FCollisionShape::MakeSphere(Radius), Query);

        if (WindowData->bDrawDebug)
        {
            DrawDebugLine(World, SweepStart, SweepEnd, FColor::Cyan, false, 0.1f, 0, 1.0f);
            DrawDebugSphere(World, SweepEnd, Radius, 12, FColor::Cyan, false, 0.1f);
        }

        for (const FHitResult& Hit : Hits)
        {
            // 직전 대상의 피격 처리에서 섹션 이동이나 공격 종료가 발생했을 수 있다.
            if (TraceRevision != InvocationRevision)
            {
                return false;
            }

            if (!GetValidAttackInstance())
            {
                EndTask();
                return false;
            }

            // 이번 검 검사에서 닿은 액터와 그 액터의 충돌 부품을 가져온다.
            AActor* HitActor = Hit.GetActor();
            UPrimitiveComponent* HitBody = Hit.GetComponent();

            // 플레이어의 검이 파괴 가능한 물체의 피격 상자에 닿았다면 먼저 처리한다.
            if (Attacker->IsPlayerControlled() && ILMBreakable::IsHitBody(HitActor, HitBody, WindowData->TraceChannel))
            {
                // 같은 물체인지 비교할 수 있도록 액터를 기록용 키로 만든다.
                const TWeakObjectPtr<AActor> HitKey(HitActor);

                // 같은 베기에서 이미 맞힌 물체라면 다음 검사 결과로 넘어간다.
                if (Window.ProcessedReceivers.Contains(HitKey))
                    continue;

                // 공격자 위치는 눌릴 방향을, 접점은 자국이 남을 위치를 정하는 데 사용한다.
                const FVector SourcePoint = Attacker->GetActorLocation();
                FVector HitPoint = Hit.ImpactPoint;

                /*
                 * 검을 검사하는 구체가 처음부터 물체와 겹쳐 있으면 접점이 명확하지 않을 수 있다.
                 * 그 구체의 중심에서 실제로 닿을 수 있는 표면을 다시 찾는다.
                 */
                if (Hit.bStartPenetrating)
                {
                    const float BladeGap = HitBody->GetClosestPointOnCollision(SweepStart, HitPoint);

                    // 표면을 구하지 못했거나 구체의 반경 밖이라면 이번 결과는 사용하지 않는다.
                    if (BladeGap <= 0.0f || BladeGap > Radius)
                        continue;
                }

                /*
                 * 공격자와 접점 사이에 다른 장애물이 있는지 검사한다.
                 * 목표 상자 하나만 제외하므로 같은 액터의 문틀이나 다른 벽은 계속 공격을 막는다.
                 */
                FCollisionQueryParams CoverQuery = Query;
                CoverQuery.AddIgnoredComponent(HitBody);

                if (World->LineTraceTestByChannel(SourcePoint, HitPoint, WindowData->TraceChannel, CoverQuery))
                    continue;

                // 물체가 반응하기 전에 먼저 기록해 같은 베기에서 타수가 다시 오르지 않게 한다.
                Window.ProcessedReceivers.Add(HitKey);

                // 맞은 물체의 공통 피격 함수를 호출한다. 철문이면 철문 코드, 유리면 유리 코드가 실행된다.
                ILMBreakable::Execute_ReceiveBreakHit(HitActor, SourcePoint, HitPoint);

                // 이 결과는 처리했으므로 아래 캐릭터 검사 대신 다음 Hit로 넘어간다.
                continue;
            }

            // 파괴 가능한 환경 물체로 처리되지 않은 대상은 기존 캐릭터 피해 경로로 검사한다.
            ALMBaseCharacter* Receiver = Cast<ALMBaseCharacter>(Hit.GetActor());

            // 사용할 수 없는 대상, 자기 자신, 이미 처리한 대상은 제외한다.
            if (!IsValid(Receiver) || Receiver == Attacker || Receiver->IsActorBeingDestroyed() || Window.ProcessedReceivers.Contains(TWeakObjectPtr<AActor>(Receiver)))
            {
                continue;
            }

            // 대상의 유효성을 확인한 뒤, 적대 관계·생존·피해 허용 조건을 검사한다.
            if (!Receiver->CanReceiveAttackFrom(Attacker))
            {
                continue;
            }

            // 기존 ASC 연결 및 체력 검사를 유지한다.
            UAbilitySystemComponent* ReceiverASC = Receiver->GetAbilitySystemComponent();
            const ULMCombatAttributeSet* ReceiverAttributes = IsValid(ReceiverASC) ? ReceiverASC->GetSet<ULMCombatAttributeSet>() : nullptr;

            if (!ReceiverAttributes || ReceiverASC->GetAvatarActor() != Receiver || !FMath::IsFinite(ReceiverAttributes->GetHealth()) || ReceiverAttributes->GetHealth() <= 0.0f || ReceiverASC->HasMatchingGameplayTag(LMGameplayTags::State_Dead))
            {
                continue;
            }

            // 검 궤적 검사와 별도로 두 몸체 사이의 벽을 확인하여 벽 너머 피해를 막는다.
            FCollisionQueryParams WallQuery = Query;
            WallQuery.AddIgnoredActor(Receiver);

            AttachedActors.Reset();
            Receiver->GetAttachedActors(AttachedActors, true, true);
            WallQuery.AddIgnoredActors(AttachedActors);

            if (World->LineTraceTestByChannel(Attacker->GetActorLocation(), Receiver->GetActorLocation(), WindowData->TraceChannel, WallQuery))
            {
                continue;
            }

            // 피격 콜백이 재진입해도 같은 대상을 다시 처리하지 않도록 먼저 기록한다.
            Window.ProcessedReceivers.Add(TWeakObjectPtr<AActor>(Receiver));

            // HP를 직접 변경하지 않고 피격자의 공통 GAS 피해 처리에 맡긴다.
            if (BossAttackRun > 0)
                CastChecked<ALMBossMonsterCharacter>(Attacker)->ApplyPatternHit(BossAttackRun, Receiver, WindowData, Hit);
            else
                Receiver->ReceiveCombatDamage(Attacker, WindowData, Hit);
        }
    }

    // 마지막 피해 콜백에서도 공격 상태가 바뀔 수 있으므로 반환 전에 다시 확인한다.
    return TraceRevision == InvocationRevision && GetValidAttackInstance() != nullptr;
}

/** 섹션 점프 전에 이전 타격창과 검 위치 기록을 버려 허공을 연결하는 판정을 막는다. */
void ULMAbilityTaskWeaponHitTrace::ResetForMontageJump()
{
    // 실행 중인 Trace가 이전 구간의 나머지 대상을 처리하지 못하게 변경 번호부터 갱신한다.
    ++TraceRevision;
    bHasPreviousPose = false;

    for (FLMWeaponHitWindowState& Window : HitWindows)
    {
        Window.bOpen = false;
        Window.bPendingLastPose = false;
        Window.bEffectPlayed = false;
        Window.ProcessedReceivers.Reset();
    }
}

/** 잘못된 설정이나 복원할 수 없는 상태를 알리고 이번 판정 Task를 종료한다. */
void ULMAbilityTaskWeaponHitTrace::StopTraceWithWarning(const TCHAR* Reason)
{
    UE_LOG(LogTemp, Warning, TEXT("[LMWeaponHitTrace] %s: %s"), *GetNameSafe(AttackerCharacter.Get()), Reason);
    EndTask();
}

/** 종료 상태를 먼저 확정하고 판정 기록과 직접 등록한 알림을 정리한다. */
void ULMAbilityTaskWeaponHitTrace::OnDestroy(bool bInOwnerFinished)
{
    // 구독 해제 중 다른 콜백이 발생해도 종료된 공격에서 피해가 나가지 않게 한다.
    bStopped = true;
    ResetForMontageJump();

    // 같은 핸들을 중복 해제하지 않도록 보관 중인 핸들을 먼저 비운다.
    const FDelegateHandle PreviousEventHandle = GameplayEventHandle;
    const FDelegateHandle PreviousPoseHandle = PoseFinalizedHandle;
    GameplayEventHandle.Reset();
    PoseFinalizedHandle.Reset();

    if (AbilitySystemComponent.IsValid() && PreviousEventHandle.IsValid())
    {
        AbilitySystemComponent->RemoveGameplayEventTagContainerDelegate(HitWindowEventTags, PreviousEventHandle);
    }

    if (AttackerMesh.IsValid() && PreviousPoseHandle.IsValid())
    {
        AttackerMesh->UnregisterOnBoneTransformsFinalizedDelegate(PreviousPoseHandle);
    }

    // 피해 콜백에서 종료될 수 있으므로 현재 참조 중일 수 있는 HitWindows 배열은 여기서 제거하지 않는다.
    Super::OnDestroy(bInOwnerFinished);
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLMAttackEffectTimingTest, "Lumia.Combat.Feedback.HitWindowTiming", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 같은 타의 중복, 연타, 섹션 점프, 반복과 낮은 FPS에서 Begin 보충을 검사한다.
bool FLMAttackEffectTimingTest::RunTest(const FString& Parameters)
{
    for (int32 Rate : {24, 30, 60})
    {
        for (int32 Lead : {1, 2})
        {
            FLMWeaponHitWindowState Window;
            Window.StartTime = 32.0f / Rate;
            Window.EndTime = 36.0f / Rate;
            Window.SetEffectTime(0.0f, FFrameRate(Rate, 1), Lead);
            const float CuePosition = static_cast<float>(32 - Lead) / Rate;
            TestFalse(TEXT("The preceding frame stays silent"), Window.TakeEffect(CuePosition - 1.0f / Rate, false));
            TestTrue(TEXT("The requested montage frame plays"), Window.TakeEffect(CuePosition, false));
            TestFalse(TEXT("A second pose does not repeat"), Window.TakeEffect(CuePosition, false));
            TestFalse(TEXT("Begin does not repeat the preview"), Window.TakeEffect(Window.StartTime, true));
            TestFalse(TEXT("A skipped section does not play late"), Window.TakeEffect(Window.EndTime + 1.0f, false));
            TestTrue(TEXT("A new traversal can play again"), Window.TakeEffect(CuePosition, false));
        }
    }

    FLMWeaponHitWindowState FirstHit;
    FirstHit.StartTime = 1.01f;
    FirstHit.EndTime = 1.2f;
    FirstHit.SetEffectTime(1.0f, FFrameRate(30, 1), 2);
    FLMWeaponHitWindowState NextHit;
    NextHit.StartTime = 1.4f;
    NextHit.EndTime = 1.6f;
    NextHit.SetEffectTime(1.0f, FFrameRate(30, 1), 1);
    TestFalse(TEXT("A different section cannot preview the hit"), FirstHit.TakeEffect(0.99999f, false));
    TestTrue(TEXT("The first frame of the section can play"), FirstHit.TakeEffect(1.0f, false));
    TestFalse(TEXT("The next hit waits for its own timing"), NextHit.TakeEffect(1.0f, false));
    TestTrue(TEXT("The next hit catches up on its own Begin"), NextHit.TakeEffect(NextHit.StartTime, true));
    TestFalse(TEXT("The catch-up is also consumed once"), NextHit.TakeEffect(NextHit.StartTime, true));
    return true;
}
#endif
