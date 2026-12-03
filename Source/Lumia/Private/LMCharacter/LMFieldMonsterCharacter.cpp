#include "LMCharacter/LMFieldMonsterCharacter.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "CollisionShape.h"
#include "Engine/World.h"
#include "Engine/LatentActionManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/RootMotionSource.h"
#include "LMAbilitySystem/LMAbilitySystemComponent.h"
#include "LMCombat/LMCombatAttributeSet.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "LMUI/LMMonsterHealthWidget.h"
#include "TimerManager.h"
#include "LMCharacter/LMPlayerCharacter.h"
#include "LMCombat/LMCombatArea.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "GameplayAbilitySpec.h"
#include "LMCombat/LMAttackAbility.h"
#include "LMCombat/LMAttackData.h"
#include "GameplayEffect.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

/** 몬스터의 실제 체력과 표시 객체를 각 인스턴스에 독립적으로 생성한다. */
ALMFieldMonsterCharacter::ALMFieldMonsterCharacter()
{
    // 모든 일반 몬스터가 플레이어의 공통 적대·접근·피해 판정에 포함되도록 한다.
    CombatTeam = ELMCombatTeam::Enemy;
    
    // 첫 전투 연결에서는 고정 표적으로 사용한다.
    AutoPossessAI = EAutoPossessAI::Disabled;

    AbilitySystemComponent = CreateDefaultSubobject<ULMAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
    AbilitySystemComponent->SetIsReplicated(false);
    CombatAttributes = CreateDefaultSubobject<ULMCombatAttributeSet>(TEXT("CombatAttributes"));

    HealthWidgetComponent = CreateDefaultSubobject<UWidgetComponent>(TEXT("HealthWidgetComponent"));
    HealthWidgetComponent->SetupAttachment(GetRootComponent());
    HealthWidgetComponent->SetVisibility(false);

    // shortcut: 화면 공간 HP바는 벽에 가려지지 않는다. 최종 표시 정책에서 조정한다.
    HealthWidgetComponent->SetWidgetSpace(EWidgetSpace::Screen);
    HealthWidgetComponent->SetDrawSize(FVector2D(200.0f, 32.0f));
    HealthWidgetComponent->SetPivot(FVector2D(0.5f, 1.0f));
    HealthWidgetComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 160.0f));

    // 표시 컴포넌트가 무기 판정의 표적이나 장애물이 되지 않도록 한다.
    HealthWidgetComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

// 한 몬스터가 서로 다른 두 영역에 동시에 등록되지 않도록 한다.
bool ALMFieldMonsterCharacter::RegisterCombatArea(ALMCombatArea* _CombatArea)
{
    if (!IsValid(_CombatArea)||bIsDead||bEndingPlay||IsActorBeingDestroyed())
    {
        return false;
    }
    if (IsValid(CombatArea)&&CombatArea!=_CombatArea)return false;
    //파괴된 이전 영역의 대상이 새 영역등록에 남지 않도록 함
    if (CombatArea!=_CombatArea)
    {
        SetSlowFollow(false);
        TargetPlayer.Reset();
        UpdateCombatFocus();
    }

    CombatArea=_CombatArea;
    return true;
}

// 종료 중인 영역도 실제 발신자가 맞으면 자신의 참조를 정리할 수 있다.
void ALMFieldMonsterCharacter::UnregisterCombatArea(ALMCombatArea* _CombatArea)
{
    if (CombatArea!=_CombatArea) return;

    // 영역 종료도 일반 대상 해제와 동일한 복귀 규칙을 사용한다.
    SetTargetPlayer(_CombatArea, nullptr);
    CombatArea = nullptr;
    SetHealthVisible(false);
}
void ALMFieldMonsterCharacter::UpdateCombatFocus()
{
    // 패링 후퇴 중에는 발이 뒤로 움직이도록 시작 시점의 시선을 유지한다.
    if (ParryRetreatSourceId != 0 && !bIsDead && !bEndingPlay)
        return;

    AAIController* LMAIController = Cast<AAIController>(GetController());
    if (!IsValid(LMAIController)) return;

    ALMPlayerCharacter* FocusPlayer = GetTargetPlayer();
    if (IsValid(FocusPlayer) && !FocusPlayer->IsActorBeingDestroyed() && !bIsDead && !bEndingPlay)
    {
        LMAIController->SetFocus(FocusPlayer, EAIFocusPriority::Gameplay);
        return;
    }

    LMAIController->ClearFocus(EAIFocusPriority::Gameplay);
}
// 소속 영역의 대상 변경을 추격 또는 복귀 상태에 반영한다.
bool ALMFieldMonsterCharacter::SetTargetPlayer(ALMCombatArea* SourceArea, ALMPlayerCharacter* _TargetPlayer)
{
    if (!SourceArea || CombatArea != SourceArea) return false;

    // 중복 해제는 최초 대기를 복귀로 바꾸지 않는다.
    if (!_TargetPlayer)
    {
        if (!TargetPlayer.IsExplicitlyNull() && !bIsDead && !bEndingPlay)
            bReturning = true;

        TargetPlayer.Reset();
        UpdateCombatFocus();
        StopAttack();
        return true;
    }

    if (!IsValid(_TargetPlayer) || !_TargetPlayer->IsPlayerControlled() || bIsDead || bEndingPlay || IsActorBeingDestroyed())
    {
        return false;
    }

    // 새 대상에게는 이전 추적 속도를 이어받지 않는다.
    if (TargetPlayer.Get() != _TargetPlayer)
        SetSlowFollow(false);

    // 복귀 중이라도 새 대상을 전달받으면 추격 상태로 전환한다.
    TargetPlayer = _TargetPlayer;
    UpdateCombatFocus();
    bReturning = false;
    return true;
}

/** 기존 Base 초기화 후 피해 결과를 연결하고 초기 체력을 표시한다. */
void ALMFieldMonsterCharacter::BeginPlay()
{
    // BP 시작 이벤트에서 이동을 요청하기 전에 최초 위치와 방향을 확정한다.
    StartLocation = GetActorLocation();
    StartRotation = GetActorRotation();

    // 부모 BP가 천장에 올리거나 엘리트를 숨기기 전의 몸체 설정을 보존한다.
    RetryPose = GetActorTransform();
    AliveMeshPose = GetMesh()->GetRelativeTransform();
    AliveCapsuleCollision = GetCapsuleComponent()->GetCollisionEnabled();
    AliveMeshCollision = GetMesh()->GetCollisionEnabled();
    AliveCapsuleResponses = GetCapsuleComponent()->GetCollisionResponseToChannels();
    AliveMeshResponses = GetMesh()->GetCollisionResponseToChannels();
    AliveCapsuleType = GetCapsuleComponent()->GetCollisionObjectType();
    AliveMeshType = GetMesh()->GetCollisionObjectType();
    bAliveCapsuleOverlap = GetCapsuleComponent()->GetGenerateOverlapEvents();
    bAliveMeshOverlap = GetMesh()->GetGenerateOverlapEvents();
    bAliveCapsuleNavigation = GetCapsuleComponent()->CanEverAffectNavigation();
    bAliveMeshNavigation = GetMesh()->CanEverAffectNavigation();
    bAliveMeshTick = GetMesh()->IsComponentTickEnabled();
    bAliveActorTick = IsActorTickEnabled();
    bAliveTarget = bCanBeAttackTarget;
    bAliveDamage = bCanReceiveCombatDamage;
    AliveAnimTick = GetMesh()->VisibilityBasedAnimTickOption;
    AlivePhysicsMode = GetMesh()->PhysicsTransformUpdateMode;
    bRetryStateSaved = true;
    Super::BeginPlay();
    InitializeAbilitySystem(this, AbilitySystemComponent.Get());

    const bool bReady = IsValid(AbilitySystemComponent.Get()) && IsValid(CombatAttributes.Get()) && GetAbilitySystemComponent() == AbilitySystemComponent.Get() && AbilitySystemComponent->GetSet<ULMCombatAttributeSet>() == CombatAttributes.Get();

    if (!ensureMsgf(bReady, TEXT("%s: Combat ASC or AttributeSet initialization failed."), *GetName()))
    {
        return;
    }

    // ASC 초기화 뒤 이 몬스터가 소유할 기본공격을 한 번 부여한다.
    if (HasAuthority() && AttackAbilityClass)
        AttackAbilityHandle = AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(AttackAbilityClass, 1, INDEX_NONE, this));
    
    UE_LOG(LogTemp, Display, TEXT("[LMCombat] %s Health=%.1f MaxHealth=%.1f"), *GetName(), CombatAttributes->GetHealth(), CombatAttributes->GetMaxHealth());

    // UI 설정이 빠져도 피해 반응 경로는 별도로 준비한다.
    DamageAppliedHandle = CombatAttributes->OnDamageApplied.AddUObject(this, &ALMFieldMonsterCharacter::HandleDamageApplied);

    // 전투 영역이 먼저 대상을 전달했다면 ASC 준비가 끝난 지금 빈 정원을 다시 채운다.
    if (!bEndingPlay && !bIsDead && IsValid(CombatArea.Get()))
        CombatArea->FillAttackSlots();

    HealthWidgetComponent->InitWidget();

    if (!ensureMsgf(Cast<ULMMonsterHealthWidget>(HealthWidgetComponent->GetUserWidgetObject()) != nullptr, TEXT("%s: Assign WBP_LM_MonsterHealth."), *GetName()))
    {
        return;
    }

    // 자신의 수치만 구독하고 시작 체력도 즉시 한 번 표시한다.
    HealthChangedHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(ULMCombatAttributeSet::GetHealthAttribute()).AddUObject(this, &ALMFieldMonsterCharacter::HandleHealthChanged);
    MaxHealthChangedHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(ULMCombatAttributeSet::GetMaxHealthAttribute()).AddUObject(this, &ALMFieldMonsterCharacter::HandleHealthChanged);

    RefreshHealthWidget();
}


/** 체력 관련 변경을 받으면 두 표시값을 함께 갱신한다. */
void ALMFieldMonsterCharacter::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
    RefreshHealthWidget();
}

// 영역의 표시 요청을 보관하여 이후 체력 변경에도 같은 표시 정책을 유지한다.
void ALMFieldMonsterCharacter::SetHealthVisible(bool _bShowHealth)
{
    bShowHealth = _bShowHealth;
    RefreshHealthWidget();
}

// 현재 수치와 생존 상태를 함께 반영하여 사망한 몬스터의 체력바를 숨긴다.
void ALMFieldMonsterCharacter::RefreshHealthWidget()
{
    if (bEndingPlay || !IsValid(CombatAttributes.Get()) || !IsValid(HealthWidgetComponent.Get()))
    {
        return;
    }

    // 사망 태그보다 체력 변경 알림이 먼저 와도 0 HP 프레임부터 숨긴다.
    HealthWidgetComponent->SetVisibility(bShowHealth && CombatAttributes->GetHealth() > 0.0f);

    if (ULMMonsterHealthWidget* Widget = Cast<ULMMonsterHealthWidget>(HealthWidgetComponent->GetUserWidgetObject()))
    {
        Widget->UpdateHealth(CombatAttributes->GetHealth(), CombatAttributes->GetMaxHealth());
    }
}

// 체력이 소진되면 공격과 이동을 끝내고 사망 상태로 전환한다.
void ALMFieldMonsterCharacter::HandleDamageApplied(float ActualDamage, bool _bIsDead)
{
    if (!_bIsDead || bEndingPlay || bIsDead || !FMath::IsFinite(ActualDamage) || ActualDamage <= 0.0f)
    {
        return;
    }

    // 공격 종료 콜백도 사망한 상태를 보도록 먼저 확정한다.
    bIsDead = true;
    if (IsValid(CombatArea.Get()))
        CombatArea->RefreshPlayerCombat();
    StopAttack();

    // 피격 제한을 풀기 전에 사망 태그를 적용한다.
    UpdateCombatFocus();
    bOwnsDeadTag = true;
    AbilitySystemComponent->AddLooseGameplayTag(LMGameplayTags::State_Dead);

    FinishHitReaction();

    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->DisableMovement();
    AbilitySystemComponent->ClearAbilityInput(this);
    AbilitySystemComponent->CancelAbilities();

    // 사망 모션 중에도 캡슐과 몸체가 이동이나 공격 판정을 막지 않게 한다.
    bCanBeAttackTarget = false;
    bCanReceiveCombatDamage = false;
    SetHealthVisible(false);
    GetCapsuleComponent()->SetGenerateOverlapEvents(false);
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetCapsuleComponent()->SetCanEverAffectNavigation(false);

    if (USkeletalMeshComponent* DeathMesh = GetMesh())
    {
        DeathMesh->SetGenerateOverlapEvents(false);
        DeathMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        DeathMesh->SetCanEverAffectNavigation(false);
        // 화면 밖에서도 사망 모션의 마지막 자세를 갱신한다.
        DeathMesh->SetComponentTickEnabled(true);
        DeathMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    }

    if (AAIController* DeadController = Cast<AAIController>(GetController()))
    {
        DeadController->StopMovement();
        if (UBrainComponent* DeadBrain = DeadController->GetBrainComponent())
            DeadBrain->StopLogic(TEXT("Monster dead"));
    }

    /* 기존 사망 가드를 통과한 한 생명당 한 번만 요청한다.
     * BP가 사망 자세를 바꾸기 전에 위치를 확정해 QTE 결정타와 일반 사망을 같이 처리한다. */
    // BP 전용 설정은 클래스에서 읽어 맵에 남은 이전 인스턴스 값이 기본값을 덮지 않게 한다.
    const ALMFieldMonsterCharacter* DeathSettings = GetClass()->GetDefaultObject<ALMFieldMonsterCharacter>();
    if (DeathSettings->DeathEffect != ELMDeathEffect::None)
    {
        FTransform DeathTransform = GetActorTransform();
        const USkeletalMeshComponent* EffectMesh = GetMesh();
        if (EffectMesh && !DeathSettings->DeathEffectSocket.IsNone() && EffectMesh->DoesSocketExist(DeathSettings->DeathEffectSocket))
            DeathTransform = EffectMesh->GetSocketTransform(DeathSettings->DeathEffectSocket);

        FGameplayCueParameters DeathCue;
        DeathCue.Instigator = this;
        DeathCue.EffectCauser = this;
        DeathCue.SourceObject = this;
        DeathCue.Location = DeathTransform.TransformPositionNoScale(DeathSettings->DeathEffectOffset);
        DeathCue.RawMagnitude = DeathSettings->DeathEffectScale;
        AbilitySystemComponent->ExecuteGameplayCue(LMGameplayTags::Cue_Combat_Death, DeathCue);
    }

    // 각 몬스터 BP가 기존 사망 모션을 기다린 뒤 물리를 시작하도록 알린다.
    OnDeathStarted();
}

// 사망 연출이 끝난 몸체를 지형에 막히고 플레이어에게 밀리는 레그돌로 한 번 전환한다.
void ALMFieldMonsterCharacter::StartDeathPhysics()
{
    if (bDeathPhysicsStarted || !bIsDead || bSceneFight || bEndingPlay || bResettingForRetry)
        return;

    USkeletalMeshComponent* DeathMesh = GetMesh();
    if (!IsValid(DeathMesh) || !DeathMesh->GetPhysicsAsset())
        return;

    // 반복 요청에도 이미 움직이는 시체의 상태를 다시 초기화하지 않는다.
    bDeathPhysicsStarted = true;
    DeathMesh->PhysicsTransformUpdateMode = EPhysicsTransformUpdateMode::SimulationUpatesComponentTransform;
    // BP Mesh의 채널별 응답과 물리값을 유지하고 사망할 때만 시뮬레이션을 허용한다.
    DeathMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    DeathMesh->SetSimulatePhysics(true);
    // 바닥이 회전하거나 높은 곳에서 떨어질 때 얇은 지형을 관통할 가능성을 줄인다.
    DeathMesh->SetAllUseCCD(true);
    DeathMesh->SetAllBodiesPhysicsBlendWeight(1.0f);
    DeathMesh->WakeAllRigidBodies();
    // 겹침 이벤트 없이 실제 바디를 조회하므로 엔진의 기본 접촉 힘이 중복되지 않는다.
    SetActorTickEnabled(true);
}

// 복구 도중 사라진 몸체나 아직 시작하지 않은 몬스터는 변경하지 않는다.
bool ALMFieldMonsterCharacter::CanResetForRetry() const
{
    return bRetryStateSaved && !bEndingPlay && !bResettingForRetry && !IsActorBeingDestroyed() && GetWorld() && IsValid(AbilitySystemComponent.Get()) && IsValid(CombatAttributes.Get()) && AbilitySystemComponent->GetAvatarActor() == this && !RetryPose.ContainsNaN();
}

// 사망한 적과 살아남은 적 모두 같은 생존 설정과 지상 배치로 복구한다.
bool ALMFieldMonsterCharacter::ResetForRetry()
{
    if (!CanResetForRetry()) return false;
    TGuardValue<bool> RetryGuard(bResettingForRetry, true);

    // 동기 종료 알림이 새 공격을 만들지 못하도록 판정부터 닫는다.
    bCanBeAttackTarget = false;
    bCanReceiveCombatDamage = false;
    TargetPlayer.Reset();
    bReturning = false;
    UpdateCombatFocus();
    AAIController* RetryController = Cast<AAIController>(GetController());
    if (RetryController)
    {
        RetryController->StopMovement();
        if (UBrainComponent* RetryBrain = RetryController->GetBrainComponent())
            RetryBrain->StopLogic(TEXT("Room retry"));
    }

    // 이전 사망 Delay와 패링 후퇴가 새 생명에 적용되지 않도록 먼저 취소한다.
    GetWorld()->GetLatentActionManager().RemoveActionsForObject(this);
    FinishHitReaction();
    StopAttack();
    AbilitySystemComponent->ClearAbilityInput(this);
    AbilitySystemComponent->CancelAbilities();
    if (!ensureMsgf(!bAttackRunning, TEXT("%s: Attack must finish before retry."), *GetName()))
        return false;
    SetSlowFollow(false);
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->DisableMovement();

    USkeletalMeshComponent* RetryMesh = GetMesh();
    UCapsuleComponent* RetryCapsule = GetCapsuleComponent();
    RetryCapsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RetryMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RetryMesh->SetAllPhysicsLinearVelocity(FVector::ZeroVector);
    RetryMesh->SetAllPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    RetryMesh->SetAllBodiesSimulatePhysics(false);
    RetryMesh->SetSimulatePhysics(false);
    RetryMesh->SetAllBodiesPhysicsBlendWeight(0.0f);
    RetryMesh->AttachToComponent(RetryCapsule, FAttachmentTransformRules::KeepRelativeTransform);
    RetryMesh->PhysicsTransformUpdateMode = AlivePhysicsMode;
    SetActorTransform(RetryPose, false, nullptr, ETeleportType::TeleportPhysics);
    RetryMesh->SetRelativeTransform(AliveMeshPose, false, nullptr, ETeleportType::TeleportPhysics);

    // 태그와 HP 변경을 받는 ABP도 처음부터 살아 있는 상태를 읽도록 한다.
    bIsDead = false;
    bDeathPhysicsStarted = false;
    bSceneFight = false;
    bEliteFightRules = false;
    bSceneFirstHitDone = false;
    bSceneFinalHitDone = false;
    ScenePlayer.Reset();
    if (bOwnsDeadTag)
    {
        bOwnsDeadTag = false;
        AbilitySystemComponent->RemoveLooseGameplayTag(LMGameplayTags::State_Dead);
    }
    CombatAttributes->StartNewLife(StartHealth);
    StartLocation = RetryPose.GetLocation();
    StartRotation = RetryPose.Rotator();
    bHasAttackTurn = false;
    bAttackAllowed = false;
    bAttackStopping = false;
    bCanWork = false;
    AttackCombatId = 0;
    AttackId = 0;
    WaitId = 0;

    // BP 인스턴스의 채널 설정을 복원하며 시체용 고정 프로필을 강제하지 않는다.
    RetryCapsule->SetCollisionObjectType(AliveCapsuleType);
    RetryCapsule->SetCollisionResponseToChannels(AliveCapsuleResponses);
    RetryCapsule->SetGenerateOverlapEvents(bAliveCapsuleOverlap);
    RetryCapsule->SetCanEverAffectNavigation(bAliveCapsuleNavigation);
    RetryCapsule->SetCollisionEnabled(AliveCapsuleCollision);
    RetryMesh->SetCollisionObjectType(AliveMeshType);
    RetryMesh->SetCollisionResponseToChannels(AliveMeshResponses);
    RetryMesh->SetGenerateOverlapEvents(bAliveMeshOverlap);
    RetryMesh->SetCanEverAffectNavigation(bAliveMeshNavigation);
    RetryMesh->SetCollisionEnabled(AliveMeshCollision);
    RetryMesh->bPauseAnims = false;
    RetryMesh->VisibilityBasedAnimTickOption = AliveAnimTick;
    RetryMesh->SetComponentTickEnabled(bAliveMeshTick);
    RetryMesh->SetAnimationMode(EAnimationMode::AnimationBlueprint, true);
    SetActorTickEnabled(bAliveActorTick);
    bCanBeAttackTarget = bAliveTarget;
    bCanReceiveCombatDamage = bAliveDamage;
    GetCharacterMovement()->bRunPhysicsWithNoController = false;
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    SetHealthVisible(false);

    // 최초 낙하 전에 죽은 경우에도 지상 대기용 AI를 만들고 기존 AI는 재시작한다.
    const bool bHadController = IsValid(RetryController);
    SpawnDefaultController();
    RetryController = Cast<AAIController>(GetController());
    if (RetryController)
    {
        RetryController->SetControlRotation(StartRotation);
        if (bHadController)
            if (UBrainComponent* RetryBrain = RetryController->GetBrainComponent())
                RetryBrain->RestartLogic();
    }
    return true;
}

// 플레이어를 막지 않고 실제로 닿은 시체 부위에만 제한된 수평 속도를 더한다.
void ALMFieldMonsterCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bDeathPhysicsStarted || bSceneFight || bEndingPlay || DeltaSeconds <= 0.0f)
        return;

    // 편집한 강도나 시간이 유효하지 않으면 물리 계산으로 전달하지 않는다.
    if (!ensureMsgf(FMath::IsFinite(DeltaSeconds) && FMath::IsFinite(DeadBodyPushForce) && DeadBodyPushForce >= 0.0f, TEXT("[LMCombat] Corpse push time and force must be finite and non-negative.")))
        return;
    if (DeadBodyPushForce == 0.0f) return;

    const APlayerController* LocalPlayerController = GetWorld()->GetFirstPlayerController();
    const ALMPlayerCharacter* TouchPlayer = LocalPlayerController ? Cast<ALMPlayerCharacter>(LocalPlayerController->GetCharacter()) : nullptr;
    USkeletalMeshComponent* DeathMesh = GetMesh();
    if (!IsValid(TouchPlayer) || !IsValid(DeathMesh) || !TouchPlayer->GetCharacterMovement()->IsMovingOnGround())
        return;

    const UCapsuleComponent* TouchCapsule = TouchPlayer->GetCapsuleComponent();
    const FVector PlayerSpeed = TouchPlayer->GetVelocity();
    // 멀리 떨어진 시체는 범위 비교만 하고 개별 물리 바디를 검사하지 않는다.
    if (!TouchCapsule->IsQueryCollisionEnabled() || PlayerSpeed.ContainsNaN() || PlayerSpeed.IsNearlyZero() || !DeathMesh->Bounds.GetBox().Intersect(TouchCapsule->Bounds.GetBox()))
        return;

    const UPhysicsAsset* DeathAsset = DeathMesh->GetPhysicsAsset();
    const FVector PushDirection = PlayerSpeed.GetSafeNormal2D();
    if (!DeathAsset || PushDirection.IsNearlyZero()) return;
    const FCollisionShape TouchShape = FCollisionShape::MakeCapsule(TouchCapsule->GetScaledCapsuleRadius(), TouchCapsule->GetScaledCapsuleHalfHeight());
    const float PushGoal = FMath::Min(static_cast<float>(PlayerSpeed.Size2D()) * 0.35f, 120.0f);
    const float PushStep = DeadBodyPushForce * FMath::Min(DeltaSeconds, 0.05f);

    for (const USkeletalBodySetup* DeathBodySetup : DeathAsset->SkeletalBodySetups)
    {
        if (!IsValid(DeathBodySetup)) continue;
        // 바디 번호를 스켈레톤 번호로 해석하지 않고 해당 바디의 뼈 이름을 사용한다.
        const FName BodyBone = DeathBodySetup->BoneName;
        const FBodyInstance* DeathBody = DeathMesh->GetBodyInstance(BodyBone);
        if (!DeathBody || !DeathMesh->IsSimulatingPhysics(BodyBone)) continue;
        /* 애니메이션 자세가 아닌 현재 시뮬레이션 위치로 접촉을 판정한다.
         * shortcut: 현재 캡슐 기준이다. 고속 돌진 경로까지 밀어야 하면 Sweep으로 확장한다. */
        if (!DeathBody->OverlapTest(TouchCapsule->GetComponentLocation(), TouchCapsule->GetComponentQuat(), TouchShape))
            continue;

        const FVector BodyVelocity = DeathMesh->GetPhysicsLinearVelocity(BodyBone);
        if (BodyVelocity.ContainsNaN()) continue;
        const float BodySpeed = static_cast<float>(FVector::DotProduct(BodyVelocity, PushDirection));
        const float SpeedStep = FMath::Clamp(PushGoal - BodySpeed, 0.0f, PushStep);
        // 질량이 큰 Crunch도 반응하되 이미 충분히 밀린 부위는 더 가속하지 않는다.
        if (SpeedStep > 0.0f)
            DeathMesh->AddImpulse(PushDirection * SpeedStep, BodyBone, true);
    }
}

// 패링 경직을 시작하고 피격 애니메이션 길이만큼 기다린 뒤 그로기로 전환한다.
bool ALMFieldMonsterCharacter::BeginParryHitReaction()
{
    if (bEndingPlay || bIsDead || bIsHitReacting || bIsGroggy || !IsAliveForCombat())
        return false;

    if (!IsValid(HitReactionAnimation.Get()) || !IsValid(GetMesh()->GetAnimInstance()) || !FMath::IsFinite(HitReactionAnimation->RateScale) || HitReactionAnimation->RateScale <= 0.0f)
    {
        UE_LOG(LogTemp, Warning, TEXT("[LMCombat] %s: Check HitReactionAnimation and Crunch AnimBP."), *GetName());
        return false;
    }

    const float Duration = HitReactionAnimation->GetPlayLength() / HitReactionAnimation->RateScale;
    if (!FMath::IsFinite(Duration) || Duration <= 0.0f)
    {
        return false;
    }

    bIsHitReacting = true;
    GetWorldTimerManager().SetTimer(HitReactionTimer, this, &ALMFieldMonsterCharacter::BeginParryGroggy, Duration / FMath::Max(CustomTimeDilation, 0.0001f), false);

    bOwnsStunTag = true;
    AbilitySystemComponent->AddLooseGameplayTag(LMGameplayTags::State_Stunned);

    return !bEndingPlay && !bIsDead && bIsHitReacting && IsAliveForCombat();
}

// 다음 공격권이 배정되기 전에 패링 경직을 걸고 현재 공격을 중단한다.
void ALMFieldMonsterCharacter::ReceiveParryReaction(ALMBaseCharacter* Parrier)
{
    if (!HasAuthority() || !IsValid(Parrier)) return;

    // 실제 패링 성공은 반응 애니메이션이 없거나 이미 경직 중이어도 각성 조건에 전달한다.
    if (ALMPlayerCharacter* ParryPlayer = Cast<ALMPlayerCharacter>(Parrier))
        ParryPlayer->RecordAwakeningParry(this);

    FVector BackDirection = (GetActorLocation() - Parrier->GetActorLocation()).GetSafeNormal2D();
    if (BackDirection.IsNearlyZero())
        BackDirection = Parrier->GetActorForwardVector().GetSafeNormal2D();

    if (!BeginParryHitReaction()) return;

    StopAttack();
    if (AAIController* AIController = Cast<AAIController>(GetController()))
        AIController->StopMovement();

    if (bEndingPlay || !bIsHitReacting || !IsAliveForCombat())
        return;

    GetCharacterMovement()->StopMovementImmediately();
    AbilitySystemComponent->ClearAbilityInput(this);

    // 동기 공격 종료가 여기까지 끝났으면 즉시, 지연됐으면 FinishAttack에서 시작한다.
    PendingParryRetreatDirection = BackDirection;
    TryStartParryRetreat();
}

// 남은 경직 시간과 지정 거리로 이 몬스터의 후퇴 이동을 한 번 적용한다.
void ALMFieldMonsterCharacter::TryStartParryRetreat()
{
    if (bAttackRunning || PendingParryRetreatDirection.IsNearlyZero())
        return;

    // 같은 요청을 공격 종료 분기와 직접 호출 양쪽에서 적용하지 않도록 소비한다.
    const FVector BackDirection = PendingParryRetreatDirection;
    PendingParryRetreatDirection = FVector::ZeroVector;
    if (bEndingPlay || !bIsHitReacting || ParryRetreatSourceId != 0 || !IsAliveForCombat())
        return;

    UCharacterMovementComponent* MoveComponent = GetCharacterMovement();
    if (!MoveComponent->IsMovingOnGround() || IsMovementControlledByAbilities() || MoveComponent->HasRootMotionSources())
        return;

    const float TimeLeft = GetWorldTimerManager().GetTimerRemaining(HitReactionTimer) * CustomTimeDilation;
    const float WalkSpeed = MoveComponent->MaxWalkSpeed;
    if (!FMath::IsFinite(TimeLeft) || TimeLeft <= 0.0f || !FMath::IsFinite(ParryRetreatDistance) || ParryRetreatDistance <= 0.0f || !FMath::IsFinite(WalkSpeed) || WalkSpeed <= 0.0f)
        return;

    // 공격 종료가 늦어져도 보행 속도 안에서 발을 디디며 물러난다.
    const float BackSpeed = FMath::Min(ParryRetreatDistance / TimeLeft, WalkSpeed);
    const TSharedPtr<FRootMotionSource_ConstantForce> Retreat = MakeShared<FRootMotionSource_ConstantForce>();
    Retreat->InstanceName = FName(TEXT("ParryRetreat"));
    Retreat->AccumulateMode = ERootMotionAccumulateMode::Additive;
    Retreat->Force = BackDirection * BackSpeed;
    Retreat->Duration = TimeLeft;

    // 마지막 틱은 남은 시간만 적용하고 종료 시 수평 잔속도를 없앤다.
    Retreat->Settings.UnSetFlag(ERootMotionSourceSettingsFlags::DisablePartialEndTick);
    Retreat->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
    Retreat->FinishVelocityParams.ClampVelocity = 0.0f;
    ParryRetreatSourceId = MoveComponent->ApplyRootMotionSource(Retreat);
    if (ParryRetreatSourceId == 0) return;

    // 몸체 기준 이동 방향이 뒤쪽으로 계산되도록 패링한 쪽을 바라본다.
    SetActorRotation((-BackDirection).Rotation());
    if (AAIController* AIController = Cast<AAIController>(GetController()))
        AIController->SetFocalPoint(GetActorLocation() - BackDirection * 100.0f, EAIFocusPriority::Gameplay);
}

// 이 반응이 등록한 이동 소스의 수명이 남아 있는 동안만 뒷걸음 자세를 사용한다.
bool ALMFieldMonsterCharacter::IsParryRetreating() const
{
    if (ParryRetreatSourceId == 0) return false;

    const TSharedPtr<FRootMotionSource> Retreat = GetCharacterMovement()->GetRootMotionSourceByID(ParryRetreatSourceId);
    return Retreat.IsValid() && !Retreat->Status.HasFlag(ERootMotionSourceStatusFlags::Finished) && !Retreat->Status.HasFlag(ERootMotionSourceStatusFlags::MarkedForRemoval);
}

// AnimBP에 그로기 모션을 선택할 상태를 제공한다.
bool ALMFieldMonsterCharacter::IsGroggy() const
{
    return bIsGroggy;
}

// 후퇴 요청과 이 반응이 등록한 이동만 제거하고 원래 시선을 복구한다.
void ALMFieldMonsterCharacter::StopParryRetreat()
{
    // 남은 공격 종료 알림이 지난 패링의 이동을 시작하지 않도록 요청부터 비운다.
    PendingParryRetreatDirection = FVector::ZeroVector;
    const uint16 RetreatSourceId = ParryRetreatSourceId;
    ParryRetreatSourceId = 0;
    if (RetreatSourceId != 0)
    {
        GetCharacterMovement()->RemoveRootMotionSourceByID(RetreatSourceId);
        UpdateCombatFocus();
    }
}

// 피격 모션에서 그로기로 전환하고 같은 핸들로 최종 경직 해제를 예약한다.
void ALMFieldMonsterCharacter::BeginParryGroggy()
{
    if (bEndingPlay || bIsDead || !bIsHitReacting || !IsAliveForCombat() || !FMath::IsFinite(ParryGroggyDuration) || ParryGroggyDuration <= 0.0f)
    {
        FinishHitReaction();
        return;
    }

    bIsHitReacting = false;
    bIsGroggy = true;

    // 새 공격권이 열리지 않도록 지금 소유한 기절 태그를 그로기 끝까지 유지한다.
    GetWorldTimerManager().SetTimer(HitReactionTimer, this, &ALMFieldMonsterCharacter::FinishHitReaction, ParryGroggyDuration / FMath::Max(CustomTimeDilation, 0.0001f), false);
    StopParryRetreat();
}

// 월드 타이머의 남은 시간을 모션 시간으로 환산한 뒤 새 배율로 다시 예약한다.
void ALMFieldMonsterCharacter::SetParryTimeScale(float TimeScale)
{
    if (!FMath::IsFinite(TimeScale) || TimeScale <= 0.0f) return;
    const float Remaining = GetWorldTimerManager().GetTimerRemaining(HitReactionTimer);
    const float PreviousRate = CustomTimeDilation;
    Super::SetParryTimeScale(TimeScale);
    if (Remaining > 0.0f && FMath::IsFinite(PreviousRate) && PreviousRate > 0.0f && !bEndingPlay && !bIsDead)
    {
        const float Delay = FMath::Max(Remaining * PreviousRate / TimeScale, 0.0001f);
        if (bIsGroggy)
            GetWorldTimerManager().SetTimer(HitReactionTimer, this, &ThisClass::FinishHitReaction, Delay, false);
        else if (bIsHitReacting)
            GetWorldTimerManager().SetTimer(HitReactionTimer, this, &ThisClass::BeginParryGroggy, Delay, false);
    }
}

// 반응 종료나 사망 때 후퇴와 그로기 상태를 정리하고 소유한 경직만 해제한다.
void ALMFieldMonsterCharacter::FinishHitReaction()
{
    StopParryRetreat();
    GetWorldTimerManager().ClearTimer(HitReactionTimer);
    bIsHitReacting = false;
    bIsGroggy = false;

    if (bOwnsStunTag)
    {
        // 외부 알림이 재진입하더라도 중복 제거하지 않도록 소유 기록부터 비운다.
        bOwnsStunTag = false;

        if (IsValid(AbilitySystemComponent.Get()))
        {
            AbilitySystemComponent->RemoveLooseGameplayTag(LMGameplayTags::State_Stunned);
        }
    }

    // 피격 제한이 모두 해제된 뒤 현재 준비 상태로 다음 공격 차례를 판단한다.
    if (!bEndingPlay && !bIsDead && IsValid(CombatArea.Get()))
        CombatArea->FillAttackSlots();
}

// 공격을 허용하는 수평 반경을 실제로 벗어났는지 확인한다.
bool ALMFieldMonsterCharacter::IsOutsideAttackDistance() const
{
    const ALMPlayerCharacter* Player = GetTargetPlayer();
    if (!IsValid(Player) || Player->IsActorBeingDestroyed() || !FMath::IsFinite(AttackDistance) || AttackDistance <= 0.0f)
        return false;

    const FVector SelfCenter = GetCapsuleComponent()->GetComponentLocation();
    const FVector PlayerCenter = Player->GetCapsuleComponent()->GetComponentLocation();
    return FVector::DistSquared2D(SelfCenter, PlayerCenter) > FMath::Square(AttackDistance);
}

// 실제 스케일이 적용된 캡슐 반경으로 반납 후 최소 이동 거리를 정한다.
float ALMFieldMonsterCharacter::GetAttackRetreatDistance() const
{
    return GetCapsuleComponent()->GetScaledCapsuleRadius() * FMath::Max(RetreatRadiusScale, 0.01f);
}

// 대기 이동에 들어갈 때의 속도를 기억해 이후 공격이나 복귀에 남기지 않는다.
void ALMFieldMonsterCharacter::SetSlowFollow(bool _bSlowFollowing)
{
    if (!_bSlowFollowing)
    {
        // 다음 대기에서 이전 교전이나 공격 직전의 원호를 이어 쓰지 않는다.
        bClosingWaitDistance = false;
        bWaitArcRight = true;
        WaitArcOffset = FVector::ZeroVector;
    }

    if (bSlowFollowing == _bSlowFollowing) return;

    UCharacterMovementComponent* Movement = GetCharacterMovement();
    if (!IsValid(Movement)) return;

    if (_bSlowFollowing)
    {
        // 대기 이동 진입 시의 속도 상한을 저장해 Reader가 속도 배율을 누적하지 않게 한다.
        SavedWalkSpeed = Movement->MaxWalkSpeed;
        Movement->MaxWalkSpeed = SavedWalkSpeed * FMath::Clamp(FollowSpeedScale, 0.01f, 1.0f);
    }
    else
        Movement->MaxWalkSpeed = SavedWalkSpeed;

    bSlowFollowing = _bSlowFollowing;
}

// 멀어지면 저속 추적하고 가까워지면 플레이어를 중심으로 원호를 왕복한다.
bool ALMFieldMonsterCharacter::ReadWaitMoveLocation(const ALMCombatArea& QueueArea, const ALMPlayerCharacter& CombatPlayer, FVector& Location)
{
    const FVector PlayerCenter = CombatPlayer.GetCapsuleComponent()->GetComponentLocation();
    const FVector Offset = GetCapsuleComponent()->GetComponentLocation() - PlayerCenter;
    const double Distance = Offset.Size2D();
    const float MinimumRadius = AttackDistance + RetreatClearance;
    const float StopDistance = FMath::Max(QueueArea.WaitDistance, MinimumRadius);
    const float StartDistance = FMath::Max(QueueArea.FollowDistance, StopDistance);

    // 거리 보정과 원호 이동이 서로 다른 두 임계값을 사용해 경계에서 반복 전환하지 않는다.
    bClosingWaitDistance = Distance > (bClosingWaitDistance ? StopDistance : StartDistance);
    if (bClosingWaitDistance)
    {
        WaitArcOffset = FVector::ZeroVector;
        Location = CombatPlayer.GetNavAgentLocation();
        return true;
    }

    // 플레이어가 접근해 원호를 유지할 수 없으면 공격 반경 바깥부터 확보한다.
    if (Distance <= AttackDistance)
    {
        WaitArcOffset = FVector::ZeroVector;
        return QueueArea.ReadRetreatLocation(*this, CombatPlayer, AttackDistance, RetreatClearance, Location);
    }

    // 반경과 기준 방향을 저장해 옆걸음마다 안쪽으로 말려들거나 무한히 한 바퀴 돌지 않게 한다.
    if (WaitArcOffset.IsNearlyZero())
    {
        const double Radius = FMath::Clamp(Distance, static_cast<double>(MinimumRadius), static_cast<double>(StopDistance));
        WaitArcOffset = Offset.GetSafeNormal2D() * Radius;
    }

    if (QueueArea.ReadWaitArcLocation(*this, PlayerCenter, WaitArcOffset, AttackDistance, bWaitArcRight, Location))
        return true;

    return Distance < MinimumRadius && QueueArea.ReadRetreatLocation(*this, CombatPlayer, AttackDistance, RetreatClearance, Location);
}

// 발 높이와 차폐를 검사하고 공격 시작 시에는 캡슐 중심 거리도 확인한다.
bool ALMFieldMonsterCharacter::CanStartAttack(bool bCheckDistance) const
{
    const ALMPlayerCharacter* AttackPlayer = GetTargetPlayer();
    const UWorld* AttackWorld = GetWorld();
    if (!IsValid(AttackPlayer) || AttackPlayer->IsActorBeingDestroyed() || !AttackPlayer->IsAliveForCombat() || !AttackWorld)
        return false;
    if (!FMath::IsFinite(AttackDistance) || AttackDistance <= 0.0f || !FMath::IsFinite(AttackHeight) || AttackHeight < 0.0f)
        return false;

    const UCapsuleComponent* SelfCapsule = GetCapsuleComponent();
    const UCapsuleComponent* PlayerCapsule = AttackPlayer->GetCapsuleComponent();
    if (!IsValid(SelfCapsule) || !IsValid(PlayerCapsule))
        return false;

    const FVector SelfCenter = SelfCapsule->GetComponentLocation();
    const FVector PlayerCenter = PlayerCapsule->GetComponentLocation();

    // 공격 거리는 수평으로 비교하고 키가 다른 캐릭터의 높이는 발 위치로 비교한다.
    if (bCheckDistance && FVector::DistSquared2D(SelfCenter, PlayerCenter) > FMath::Square(AttackDistance))
        return false;

    const double SelfFoot = SelfCenter.Z - SelfCapsule->GetScaledCapsuleHalfHeight();
    const double PlayerFoot = PlayerCenter.Z - PlayerCapsule->GetScaledCapsuleHalfHeight();
    if (FMath::Abs(SelfFoot - PlayerFoot) > AttackHeight)
        return false;

    // 기존 지상 평타와 같은 LMCombatHit 채널로 검사하고 양쪽 무기·첨부물은 무시한다.
    FCollisionQueryParams WallQuery(SCENE_QUERY_STAT(LMMonsterAttackStart), false, this);
    WallQuery.AddIgnoredActor(AttackPlayer);

    TArray<AActor*> AttachedActors;
    GetAttachedActors(AttachedActors, true, true);
    WallQuery.AddIgnoredActors(AttachedActors);
    AttachedActors.Reset();
    AttackPlayer->GetAttachedActors(AttachedActors, true, true);
    WallQuery.AddIgnoredActors(AttachedActors);

    return !AttackWorld->LineTraceTestByChannel(SelfCenter, PlayerCenter, ECC_GameTraceChannel3, WallQuery);
}

// 이동을 멈추고 현재 공격권으로 기본공격 GA의 실행을 요청한다.
bool ALMFieldMonsterCharacter::TryStartBasicAttack()
{
    // 이미 실행 중인 공격은 그대로 이어간다.
    if (bAttackRunning) return true;

    ALMPlayerCharacter* AttackTarget = nullptr;
    FVector HomeLocation = FVector::ZeroVector;
    bool bGoingHome = false;
    bool bCanMove = false;
    const bool bHasTarget = ReadMoveData(AttackTarget, HomeLocation, bGoingHome, bCanMove);
    AAIController* AttackController = Cast<AAIController>(GetController());

    // 시작할 수 없으면 접근 중에 받은 공격권을 정리한다.
    if (!bHasTarget || bGoingHome || !bCanMove || !bAttackAllowed || !IsValid(AttackController))
    {
        StopAttack();
        return false;
    }

    // 이동 종료 콜백이 먼저 공격을 시작했다면 해당 실행을 이어간다.
    AttackController->StopMovement();
    if (bAttackRunning) return true;

    // 준비 단계에서 결정한 정리 또는 재접근을 그대로 따른다.
    if (!PrepareAttack()) return false;

    // 자신에게 부여된 GA를 실행하고, 시작이 거절되면 이번 공격권을 정리한다.
    if (AbilitySystemComponent->TryActivateAbility(AttackAbilityHandle, false))
        return true;

    StopAttack();
    return false;
}

// 현재 공격권과 사거리를 확인하고 정확한 GA 종료 관찰을 연결한다.
bool ALMFieldMonsterCharacter::PrepareAttack()
{
    // 이미 실행 중인 공격은 기존 종료 콜백이 정리한다.
    if (bAttackRunning) return false;

    // 실행을 준비할 수 없으면 접근 중에 받은 공격권도 정리한다.
    if (bEndingPlay || !IsValid(AbilitySystemComponent.Get()))
    {
        StopAttack();
        return false;
    }
    
    ALMCombatArea* Area = GetCombatArea();
    int64 Combat = 0;
    int64 Turn = 0;
    int64 Wait = 0;
    bool bStop = false;

    if (!IsValid(Area) || !Area->ReadAttackTurn(this, Combat, Turn, bStop, Wait))
        return false;

    const FGameplayAbilitySpecHandle SavedHandle = AttackAbilityHandle;
    const ALMPlayerCharacter* Player = GetTargetPlayer();
    const FGameplayAbilitySpec* Spec = AbilitySystemComponent->FindAbilitySpecFromHandle(SavedHandle);
    const bool bReady = !bResettingForRetry && !bIsDead && !bIsHitReacting && !bReturning && !bSceneFight && IsAliveForCombat()
        && !IsMovementBlockedByAbilities() && !IsMovementControlledByAbilities();
    const bool bCanPrepare = !bStop && Combat == Area->GetCombatId() && bReady
        && IsValid(Player) && Player->IsAliveForCombat() && Spec && !Spec->IsActive();

    // 시전 직전에 사거리가 벌어지면 현재 공격권으로 다시 접근한다.
    if (bCanPrepare && IsOutsideAttackDistance())
        return false;

    // BP가 실행할 능력과 이번 공격권을 종료 알림보다 먼저 확정한다.
    SetSlowFollow(false);
    const TWeakObjectPtr<ALMCombatArea> SavedArea(Area);

    RunArea = SavedArea;
    RunCombatId = Combat;
    RunAttackId = Turn;
    bAttackRunning = true;

    const auto OnEnded = [this, SavedArea, SavedHandle, Combat, Turn](const FAbilityEndedData& Data)
    {
        if (Data.AbilitySpecHandle == SavedHandle)
            FinishAttack(SavedArea, Combat, Turn, !Data.bWasCancelled);
    };

    AttackEndedHandle = AbilitySystemComponent->OnAbilityEnded.AddWeakLambda(this, OnEnded);

    // 나머지 시작 조건을 만족하지 못하면 기록해 둔 실행과 공격권을 정리한다.
    if (!bCanPrepare || !CanStartAttack())
    {
        StopAttack();
        return false;
    }

    // 기본 몽타주 Notify가 전달되는 메시의 주 애님 인스턴스를 기억한다.
    const FGameplayAbilityActorInfo* AttackActorInfo = AbilitySystemComponent->AbilityActorInfo.Get();
    USkeletalMeshComponent* AttackMesh = AttackActorInfo ? AttackActorInfo->SkeletalMeshComponent.Get() : nullptr;
    UAnimInstance* Anim = AttackMesh ? AttackMesh->GetAnimInstance() : nullptr;
    if (IsValid(Anim))
    {
        AttackNotifyAnim = Anim;
        Anim->OnPlayMontageNotifyBegin.AddUniqueDynamic(this, &ThisClass::HandleAttackSectionNotify);
    }

    return true;
}

// 이번 평타 몽타주의 섹션 종료 직전에 다음 타를 이어갈 수 있는지 확인한다.
void ALMFieldMonsterCharacter::HandleAttackSectionNotify(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
{
    static const FName CheckNextAttack(TEXT("LM_CheckNextAttack"));
    if (NotifyName != CheckNextAttack || !bAttackRunning || !IsValid(AbilitySystemComponent.Get()))
        return;

    const UGameplayAbility* Ability = AbilitySystemComponent->GetAnimatingAbility();
    if (!IsValid(Ability) || !Ability->IsActive() || Ability->GetCurrentAbilitySpecHandle() != AttackAbilityHandle)
        return;

    // 현재 몽타주를 재생한 애님 인스턴스와 이번 재생 ID가 모두 일치해야 한다.
    const FGameplayAbilityActorInfo* AttackActorInfo = AbilitySystemComponent->AbilityActorInfo.Get();
    const UAnimInstance* Anim = AttackActorInfo ? AttackActorInfo->GetAnimInstance() : nullptr;
    const UAnimMontage* Montage = AbilitySystemComponent->GetCurrentMontage();
    if (!IsValid(Anim) || !IsValid(Montage) || Payload.SkelMeshComponent != Anim->GetSkelMeshComponent() || Payload.SequenceAsset != Montage)
        return;

    const FAnimMontageInstance* Instance = Anim->GetActiveInstanceForMontage(Montage);
    if (!Instance || !Instance->IsActive() || Instance->GetInstanceID() != Payload.MontageInstanceID)
        return;

    const ALMPlayerCharacter* Player = GetTargetPlayer();
    if (IsValid(Player) && Player->IsAliveForCombat() && !IsOutsideAttackDistance())
        return;

    // 현재 섹션의 남은 동작을 재생한 뒤 몽타주를 끝낸다.
    const FName Section = Instance->GetCurrentSection();
    if (!Section.IsNone())
        AbilitySystemComponent->CurrentMontageSetNextSectionName(Section, NAME_None);
}

// 중단 의도를 기록하고 이동을 멈춘 뒤 실제 GA 종료를 기다린다.
void ALMFieldMonsterCharacter::StopAttack()
{
    SetSlowFollow(false);
    const bool bHadRun = bAttackRunning;
    const TWeakObjectPtr<ALMCombatArea> SavedArea = bHadRun ? RunArea : TWeakObjectPtr<ALMCombatArea>(GetCombatArea());

    int64 Combat = bHadRun ? RunCombatId : 0;
    int64 Turn = bHadRun ? RunAttackId : 0;
    int64 Wait = 0;
    bool bStop = false;

    if (!bHadRun && (!SavedArea.IsValid() || !SavedArea->ReadAttackTurn(this, Combat, Turn, bStop, Wait)))
        return;

    if (SavedArea.IsValid())
        SavedArea->RequestStopAttackTurn(this, Combat, Turn);

    if (AAIController* LMAIController = Cast<AAIController>(GetController()))
        LMAIController->StopMovement();

    GetCharacterMovement()->StopMovementImmediately();

    // GA 실행 전의 접근만 진행 중이었다면 이동 중단 후 반납한다.
    if (!bHadRun)
    {
        if (SavedArea.IsValid())
            SavedArea->FinishAttackTurn(this, Combat, Turn, !bEndingPlay && !bIsDead && IsAliveForCombat());

        return;
    }

    // 이동 종료 이벤트에서 이미 정리된 실행을 다시 취소하지 않는다.
    if (!bAttackRunning || RunArea != SavedArea || RunCombatId != Combat || RunAttackId != Turn)
        return;

    const FGameplayAbilitySpec* Spec = IsValid(AbilitySystemComponent.Get()) ? AbilitySystemComponent->FindAbilitySpecFromHandle(AttackAbilityHandle) : nullptr;

    if (Spec && Spec->IsActive())
    {
        // 취소 요청만으로 반납하지 않고 실제 종료 알림을 기다린다.
        AbilitySystemComponent->CancelAbilityHandle(AttackAbilityHandle);
        return;
    }

    FinishAttack(SavedArea, Combat, Turn, false);
}

// 같은 실행의 종료만 반영하고 기본공격의 정상 완료 여부를 영역에 전달한다.
void ALMFieldMonsterCharacter::FinishAttack(TWeakObjectPtr<ALMCombatArea> _RunArea, int64 _RunCombatId, int64 _RunAttackId, bool bAttackCompleted)
{
    if (!bAttackRunning || !RunArea.HasSameIndexAndSerialNumber(_RunArea) || RunCombatId != _RunCombatId || RunAttackId != _RunAttackId)
        return;

    // 다음 공격이 이전 평타의 Notify를 받지 않도록 먼저 해제한다.
    if (UAnimInstance* Anim = AttackNotifyAnim.Get())
        Anim->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::HandleAttackSectionNotify);
    AttackNotifyAnim.Reset();

    if (IsValid(AbilitySystemComponent.Get()))
        AbilitySystemComponent->OnAbilityEnded.Remove(AttackEndedHandle);

    AttackEndedHandle.Reset();

    // 영역이 다음 공격권을 배정하기 전에 이전 실행 기록부터 비운다.
    bAttackRunning = false;
    RunArea.Reset();
    RunCombatId = 0;
    RunAttackId = 0;

    if (ALMCombatArea* Area = _RunArea.Get())
        Area->FinishAttackTurn(this, _RunCombatId, _RunAttackId, !bEndingPlay && !bIsDead && IsAliveForCombat(), bAttackCompleted);

    // 실제 공격 종료 알림을 받은 시점에 기다리던 패링 후퇴를 시작한다.
    TryStartParryRetreat();

    // 공격권을 처리한 뒤 태스크가 다음 행동을 선택할 수 있도록 알린다.
    OnBasicAttackFinished.Broadcast();
}
// 이동과 행동 유지 판정을 함께 제공하고 대상의 자연 소멸도 복귀로 처리한다.
bool ALMFieldMonsterCharacter::ReadMoveData(ALMPlayerCharacter*& _TargetPlayer, FVector& _StartLocation, bool& _bReturning, bool& _bCanMove)
{
    // 명시적으로 해제되기 전에 대상이 파괴되어도 복귀를 시작한다.
    if (!TargetPlayer.IsExplicitlyNull() && (!IsValid(TargetPlayer.Get()) || TargetPlayer->IsActorBeingDestroyed()))
    {
        TargetPlayer.Reset();
        bReturning = !bIsDead && !bEndingPlay;
        UpdateCombatFocus();
        StopAttack();
    }

    // BP와 StateTree가 몬스터의 같은 대상 저장소를 읽도록 한다.
    _TargetPlayer = GetTargetPlayer();
    _StartLocation = StartLocation;
    _bReturning = bReturning;

    // ASC 준비 전이나 사망·경직·능력의 이동 제어 중에는 경로 이동을 막는다.
    _bCanMove = !bEndingPlay && !bResettingForRetry && !bIsDead && !bIsHitReacting && !bSceneFight && IsAliveForCombat() && !IsMovementBlockedByAbilities() && !IsMovementControlledByAbilities();

    // 기존 데이터 갱신 한 번으로 허가 정보도 읽으며 소속이 없으면 이전 값을 남기지 않는다.
    AttackCombatId = 0;
    AttackId = 0;
    bAttackStopping = false;
    WaitId = 0;
    bHasAttackTurn = IsValid(CombatArea.Get()) && CombatArea->ReadAttackTurn(this, AttackCombatId, AttackId, bAttackStopping, WaitId);

    // Reader가 이동 출력을 읽기 전에 공격이나 복귀에는 이전 추적 속도를 복원한다.
    if (bHasAttackTurn || !_bCanMove || bReturning || !IsValid(_TargetPlayer))
        SetSlowFollow(false);

    // BP에서는 여러 조건을 다시 조합하지 않고 현재 판정 결과만 읽는다.
    bAttackAllowed = bHasAttackTurn && !bAttackStopping && AttackCombatId == CombatArea->GetCombatId();

    bCanWork = (!bAttackRunning && _bCanMove)
        || (bAttackRunning && bAttackAllowed && IsValid(_TargetPlayer)
            && !bReturning && !bIsDead && !bIsHitReacting && !bSceneFight
            && _TargetPlayer->IsAliveForCombat());

    return IsValid(_TargetPlayer);
}

// 공격 접근, 반납 직후의 이격, 저속 추적과 원호 이동을 기존 Reader 출력으로 전달한다.
bool ALMFieldMonsterCharacter::ReadCombatMoveData(FVector& CombatLocation, double& CombatDistance, bool& bAtCombatLocation, bool& bNeedMove)
{
    // 조회 실패 시 이전 위치와 도착 결과가 남지 않도록 초기화한다.
    CombatLocation = FVector::ZeroVector;
    CombatDistance = 0.0;
    bAtCombatLocation = false;
    bNeedMove = false;
    CombatMoveReach = 0.0f;

    ALMCombatArea* QueueArea = GetCombatArea();
    if (!IsValid(QueueArea))
    {
        SetSlowFollow(false);
        return false;
    }

    // 보고 중 새 공격권이 배정되어도 이번 조회의 판정과 번호는 유지한다.
    const int64 SavedCombat = QueueArea->GetCombatId();
    const int64 SavedWait = WaitId;
    const bool bHasTurn = bHasAttackTurn;
    const bool bAllowed = bAttackAllowed;
    const bool bMoveReady = !bAttackRunning && bCanWork;
    const ALMPlayerCharacter* CombatPlayer = GetTargetPlayer();
    const bool bHasTarget = IsValid(CombatPlayer) && !CombatPlayer->IsActorBeingDestroyed();

    // 공격 실행 중이거나 중단 중인 공격권을 가진 경우에는 이동 위치를 요청하지 않는다.
    const bool bCanReadPlace = bMoveReady && bHasTarget && !bReturning && !IsActorBeingDestroyed() && (!bHasTurn || bAllowed);
    if (!bCanReadPlace)
    {
        SetSlowFollow(false);
        return false;
    }

    FVector MoveLocation = FVector::ZeroVector;
    if (!QueueArea->ReadCombatLocation(this, bAllowed, MoveLocation))
    {
        SetSlowFollow(false);
        // 접근할 대상을 잃은 공격권은 기존 공격 종료 경로로 반납한다.
        if (bAllowed)
            StopAttack();
        return false;
    }

    const FVector SelfLocation = GetNavAgentLocation();
    CombatMoveReach = QueueArea->GetMoveReach();
    bool bWaiting = false;
    bool bRetreated = false;
    if (bAllowed)
    {
        // 높이 차나 벽에 막혔을 때 넓은 도착 반경으로 이동이 끝나지 않게 한다.
        constexpr float ApproachMargin = 10.0f;
        const bool bClearToAttack = CanStartAttack(false);
        bAtCombatLocation = bClearToAttack && !IsOutsideAttackDistance();
        CombatMoveReach = bClearToAttack ? FMath::Max(0.0f, AttackDistance - ApproachMargin) : 0.0f;
    }
    else if (QueueArea->NeedsRetreat(this, SavedWait))
    {
        // 공격권을 반납한 위치에서 실제로 이동하고 간격을 확보했는지 확인한다.
        bRetreated = QueueArea->CanFinishRetreat(*this, SavedWait);
        if (bRetreated)
        {
            // 실제 후퇴가 끝나면 도착 오차를 보정하려고 잡았던 목표를 해제한다.
            MoveLocation = SelfLocation;
            bAtCombatLocation = true;
        }
        else if (!QueueArea->ReadAttackRetreatLocation(*this, *CombatPlayer, AttackDistance, RetreatClearance, SavedWait, MoveLocation))
        {
            SetSlowFollow(false);
            return false;
        }
    }
    else
    {
        bWaiting = true;
        if (!ReadWaitMoveLocation(*QueueArea, *CombatPlayer, MoveLocation))
        {
            // 양옆이 막히면 기존 이동을 끝내고 다음 Reader 갱신에서 다시 길을 읽는다.
            MoveLocation = SelfLocation;
            bAtCombatLocation = true;
        }
    }

    SetSlowFollow(bWaiting);
    CombatLocation = MoveLocation;
    CombatDistance = FVector::Dist2D(SelfLocation, MoveLocation);
    bNeedMove = !bAtCombatLocation;

    // 출력 확정 뒤 이격을 보고해 재발급된 공격권이 이번 대기 출력에 섞이지 않게 한다.
    if (bRetreated)
        QueueArea->ReportWaitReady(this, SavedCombat, SavedWait, true);
    else
        QueueArea->FillAttackSlots();

    return true;
}

// 복귀 이동에 성공했고 여전히 대상이 없을 때만 최초 방향과 대기를 복원한다.
void ALMFieldMonsterCharacter::FinishReturn()
{
    if (bEndingPlay || bIsDead || !bReturning) return;

    // 복귀 성공 직후 새 대상이 전달되었다면 새 추격 상태를 보존한다.
    if (IsValid(GetTargetPlayer())) return;

    // Controller의 Yaw가 다음 프레임에 복원한 몸체 방향을 덮지 않도록 함께 맞춘다.
    if (AController* MonsterController = GetController())
        MonsterController->SetControlRotation(StartRotation);

    SetActorRotation(StartRotation);
    bReturning = false;
}

/** 자신의 구독과 태그를 정리하고 기존 Base의 GAS 연결 해제를 실행한다. */
void ALMFieldMonsterCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bEndingPlay = true;
    // 사망 없이 제거된 몬스터도 방의 생존 명단에서는 제외한다.
    if (ALMCombatArea* LeavingArea = CombatArea.Get())
    {
        UnregisterCombatArea(LeavingArea);
        LeavingArea->RefreshPlayerCombat();
    }
    bSceneFight = false;
    bEliteFightRules = false;
    ScenePlayer.Reset();
    UpdateCombatFocus();
    StopAttack();
    
    if (IsValid(CombatAttributes.Get()))
    {
        CombatAttributes->OnDamageApplied.Remove(DamageAppliedHandle);
    }

    if (IsValid(AbilitySystemComponent.Get()))
    {
        AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(ULMCombatAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
        AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(ULMCombatAttributeSet::GetMaxHealthAttribute()).Remove(MaxHealthChangedHandle);
    }

    DamageAppliedHandle.Reset();
    HealthChangedHandle.Reset();
    MaxHealthChangedHandle.Reset();

    FinishHitReaction();

    // Base가 능력을 취소하는 동안 종료 관찰을 유지한다.
    const TWeakObjectPtr<ALMCombatArea> SavedArea = RunArea;
    const int64 SavedCombat = RunCombatId;
    const int64 SavedTurn = RunAttackId;

    Super::EndPlay(EndPlayReason);

    // Avatar 연결 해제 이후 남은 실행 기록을 정리한다.
    FinishAttack(SavedArea, SavedCombat, SavedTurn, false);

    if (IsValid(AbilitySystemComponent.Get()))
    {
        AbilitySystemComponent->OnAbilityEnded.Remove(AttackEndedHandle);

        if (AttackAbilityHandle.IsValid())
            AbilitySystemComponent->ClearAbility(AttackAbilityHandle);
    }

    AttackEndedHandle.Reset();
    AttackAbilityHandle = FGameplayAbilitySpecHandle();
    
    if (bOwnsDeadTag)
    {
        bOwnsDeadTag = false;

        if (IsValid(AbilitySystemComponent.Get()))
        {
            AbilitySystemComponent->RemoveLooseGameplayTag(LMGameplayTags::State_Dead);
        }
    }
}

// 기본 몬스터는 기존 피해를 유지하고 지정한 엘리트만 별도 규칙을 사용한다.
void ALMFieldMonsterCharacter::SetEliteFightRules(bool _bEliteFightRules)
{
    if (bEndingPlay) return;
    bEliteFightRules = _bEliteFightRules;
}

// 같은 타격 데이터와 몽타주를 공유해도 몬스터별 기본 피해와 이벤트 피해를 구분한다.
float ALMFieldMonsterCharacter::GetAttackDamage(const ULMAttackData* AttackData) const
{
    // 목록 밖의 공격까지 바꾸지 않아 소형 몬스터와 기존 전용 공격을 보존한다.
    if (IsValid(AttackData) && BasicAttackData.Contains(AttackData))
        return bEliteFightRules && EventAttackDamage > 0 ? EventAttackDamage : BasicAttackDamage;

    if (bEliteFightRules && IsValid(AttackData) && AttackData->EventDamage != 0.0f)
        return AttackData->EventDamage;
    return Super::GetAttackDamage(AttackData);
}

// 지정 시연을 먼저 확정한 뒤 공격을 중단해 반납 과정에서 공격권을 다시 받지 않게 한다.
bool ALMFieldMonsterCharacter::SetSceneFight(ALMPlayerCharacter* _ScenePlayer, bool _bSceneFight)
{
    if (!_bSceneFight)
    {
        bSceneFight = false;
        bSceneFirstHitDone = false;
        bSceneFinalHitDone = false;
        ScenePlayer.Reset();
        if (!bEndingPlay && !bIsDead && IsValid(CombatArea.Get()))
            CombatArea->FillAttackSlots();
        return true;
    }
    if (bEndingPlay || !IsAliveForCombat()) return false;
    if (!IsValid(_ScenePlayer) || _ScenePlayer->GetWorld() != GetWorld() || !_ScenePlayer->IsAliveForCombat() || !IsHostileTo(_ScenePlayer))
        return false;
    if (bSceneFight) return ScenePlayer.Get() == _ScenePlayer;

    ScenePlayer = _ScenePlayer;
    bSceneFight = true;
    bSceneFirstHitDone = false;
    bSceneFinalHitDone = false;
    StopAttack();
    if (AAIController* SceneController = Cast<AAIController>(GetController()))
        SceneController->StopMovement();
    GetCharacterMovement()->StopMovementImmediately();
    return true;
}

// 명시된 시연 단계만 해당 타격의 Spec에 기록하며 입력이나 일반 공격 GA는 실행하지 않는다.
bool ALMFieldMonsterCharacter::ApplySceneHit(ALMPlayerCharacter* _ScenePlayer, bool bFinalHit)
{
    if (bEndingPlay || !bSceneFight || !IsAliveForCombat()) return false;
    if (!IsValid(_ScenePlayer) || ScenePlayer.Get() != _ScenePlayer || !_ScenePlayer->IsAliveForCombat())
        return false;
    if (bSceneFinalHitDone || (bFinalHit ? !bSceneFirstHitDone : bSceneFirstHitDone))
        return false;
    if (!FMath::IsFinite(SceneHitDamageRatio) || SceneHitDamageRatio <= 0.0f || SceneHitDamageRatio > 1.0f)
        return false;

    // 기존 비율은 보존하고 실제 요청 피해만 양수 정수로 한 번 반올림한다.
    const float RequestedDamage = bFinalHit ? CombatAttributes->GetHealth() : FMath::Max(1.0f, FMath::RoundToFloat(CombatAttributes->GetMaxHealth() * SceneHitDamageRatio));
    const FGameplayTag SceneTag = bFinalHit ? LMGameplayTags::Damage_SceneFinish : LMGameplayTags::Damage_SceneHit;
    if (!ApplyCombatDamage(_ScenePlayer, RequestedDamage, nullptr, FHitResult(), SceneTag))
        return false;

    // 실제 속성 처리에서 단계가 소비됐는지 확인하며 결정타는 기존 사망 처리까지 요구한다.
    return bFinalHit ? bSceneFinalHitDone && bIsDead : bSceneFirstHitDone && IsAliveForCombat();
}

// Spec별 시연 예외와 일반 피해 제한을 분리해 콜백 재진입에도 다른 공격은 우회하지 못한다.
float ALMFieldMonsterCharacter::ChangeIncomingDamage(const FGameplayEffectSpec& DamageSpec, float RequestedDamage, float OldHealth, float MaximumHealth, bool& bAllowCritical)
{
    AActor* DamageSource = DamageSpec.GetContext().GetEffectCauser();
    const bool bSceneHit = DamageSpec.GetDynamicAssetTags().HasTagExact(LMGameplayTags::Damage_SceneHit);
    const bool bSceneFinish = DamageSpec.GetDynamicAssetTags().HasTagExact(LMGameplayTags::Damage_SceneFinish);
    if (bSceneHit || bSceneFinish)
    {
        bAllowCritical = false;
        if (!bSceneFight || !ScenePlayer.IsValid() || DamageSource != ScenePlayer.Get() || bSceneHit == bSceneFinish || bSceneFinalHitDone)
            return 0.0f;
        if (bSceneFinish)
        {
            if (!bSceneFirstHitDone) return 0.0f;
            bSceneFinalHitDone = true;
            return OldHealth;
        }
        if (bSceneFirstHitDone) return 0.0f;
        // HP 알림보다 먼저 첫타를 소비해 중복 시연 요청을 거부한다.
        bSceneFirstHitDone = true;
        return FMath::Min(RequestedDamage, FMath::Max(0.0f, OldHealth - FMath::Min(OldHealth, 1.0f)));
    }
    if (bSceneFight) return 0.0f;
    if (bEliteFightRules && Cast<ALMPlayerCharacter>(DamageSource))
    {
        bAllowCritical = false;
        return FMath::Min(1.0f, FMath::Max(0.0f, OldHealth - FMath::Min(OldHealth, 1.0f)));
    }
    return Super::ChangeIncomingDamage(DamageSpec, RequestedDamage, OldHealth, MaximumHealth, bAllowCritical);
}
