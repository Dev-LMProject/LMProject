#include "LMCharacter/LMPlayerCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "LMComponent/LMInteractorComponent.h"
#include "LMCombat/LMDodgeAbility.h"
#include "LMCombat/LMAttackAbility.h"
#include "LMCombat/LMCombatAttributeSet.h"
#include "EnhancedInputComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"
#include "LMCamera/LMPlayerCameraManager.h"
#include "LMComponent/LMScanComponent.h"
#include "Math/RotationMatrix.h"
#include "AlphaBlend.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "MotionWarpingComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "LMAbilitySystem/LMAbilitySystemComponent.h"
#include "LMPlayer/LMPlayerState.h"
#include "LMPlayer/LMPlayerController.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "LMCharacter/LMPlayerMeleeMovementComponent.h"
#include "LMCharacter/LMFieldMonsterCharacter.h"
#include "GameplayEffect.h"
#include "TimerManager.h"

namespace
{
    // 점프 상승과 접지 시간을 제외하고 이번 하강이 이어진 시간만 더한다.
    constexpr double CountFallSeconds(double PreviousSeconds, float DeltaSeconds, bool bFalling, double SpeedZ)
    {
        return bFalling && SpeedZ < 0.0 ? PreviousSeconds + DeltaSeconds : 0.0;
    }

    static_assert(CountFallSeconds(2.5, 0.5f, true, -1.0) == 3.0);
    static_assert(CountFallSeconds(2.5, 0.5f, true, 1.0) == 0.0);
    static_assert(CountFallSeconds(2.5, 0.5f, false, -1.0) == 0.0);
}

namespace LMPivot
{
    const FName Turn(TEXT("Turn"));
    const FName Run(TEXT("Run"));
    const FName Stop(TEXT("Stop"));
    const FName Facing(TEXT("LM_PivotFacing"));

    constexpr double RunReleaseGrace = 0.10;

    // 회전 뒤 달려 나가는 방향에서 45도 이상 벗어나면 새 입력에 제어를 넘긴다.
    constexpr float RunContinuationDot = 0.70710678f;
}

/** 몸은 이동 방향, 카메라는 컨트롤러 방향을 사용하도록 기본값을 구성한다. */
/** 기본 CharacterMovement의 클래스만 교체하고 기존 이동·카메라 설정을 유지한다. */
ALMPlayerCharacter::ALMPlayerCharacter(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer.SetDefaultSubobjectClass<ULMPlayerMeleeMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    // 모든 Enemy 계열과 공통 적대 관계를 사용한다.
    CombatTeam = ELMCombatTeam::Player;
    StartHealth = 1000;
    CriticalChance = 25;
    CriticalStep = 10;
    CriticalLimit = 9;
    
    PrimaryActorTick.bCanEverTick = true;

    GetCapsuleComponent()->InitCapsuleSize(42.0f, 90.0f);

    // 컨트롤러의 시점 회전이 캐릭터 몸에 직접 적용되지 않게 한다.
    bUseControllerRotationPitch = false;
    bUseControllerRotationYaw = false;
    bUseControllerRotationRoll = false;

    UCharacterMovementComponent* Movement = GetCharacterMovement();

    PivotMotionWarping = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("PivotMotionWarping"));
    Movement->bAllowPhysicsRotationDuringAnimRootMotion = false;

    // 실제 이동 입력의 가속 방향을 향해 몸을 회전시킨다.
    Movement->bOrientRotationToMovement = true;
    Movement->bUseControllerDesiredRotation = false;
    Movement->RotationRate = FRotator(0.0f, 720.0f, 0.0f);

    Movement->MaxWalkSpeed = WalkSpeed;
    // 최대 가속도
    Movement->MaxAcceleration = 900.0f;
    Movement->GroundFriction = 8.0f;

    // 방향 전환용 마찰과 정지할 때의 감속을 구분한다.
    Movement->bUseSeparateBrakingFriction = true;
    Movement->BrakingFriction = 0.0f;
    Movement->BrakingFrictionFactor = 1.0f;
    Movement->BrakingDecelerationWalking = 1200.0f;

    Movement->JumpZVelocity = 500.0f;
    Movement->GravityScale = 1.0f;
    Movement->AirControl = 0.25f;
    Movement->AirControlBoostMultiplier = 1.0f;

    // 공중에서 이동키를 놓아도 수평 관성이 바로 사라지지 않게 한다.
    Movement->FallingLateralFriction = 0.0f;
    Movement->BrakingDecelerationFalling = 0.0f;

    JumpMaxCount = 1;
    JumpMaxHoldTime = 0.0f;

    CameraBoom = CreateDefaultSubobject<USpringArmComponent>(
        TEXT("CameraBoom"));

    CameraBoom->SetupAttachment(GetRootComponent());
    CameraBoom->TargetArmLength = 350.0f;
    CameraBoom->TargetOffset = FVector(0.0f, 0.0f, 60.0f);
    CameraBoom->bUsePawnControlRotation = true;
    CameraBoom->bDoCollisionTest = true;

    FollowCamera = CreateDefaultSubobject<UCameraComponent>(
        TEXT("FollowCamera"));

    FollowCamera->SetupAttachment(
        CameraBoom, USpringArmComponent::SocketName);

    FollowCamera->bUsePawnControlRotation = false;

    // BP가 추가한 콜리전을 연결할 목록 관리 컴포넌트를 준비한다.
    InteractorComponent = CreateDefaultSubobject<ULMInteractorComponent>(TEXT("InteractorComponent"));
    
    ScanComponent = CreateDefaultSubobject<ULMScanComponent>(TEXT("ScanComponent"));
}

/** BP에 저장된 설정을 포함하여 이동·점프와 시작 카메라 거리를 확정한다. */
void ALMPlayerCharacter::BeginPlay()
{
    Super::BeginPlay();

    WalkSpeed = FMath::Max(WalkSpeed, 1.0f);
    RunSpeed = FMath::Max(RunSpeed, WalkSpeed + 1.0f);

    JumpPreparationSeconds = FMath::Clamp(
        JumpPreparationSeconds, 0.0f, 0.1f);

    JumpBufferSeconds = FMath::Clamp(
        JumpBufferSeconds, 0.0f, 0.3f);
    MaxFallSeconds = FMath::Max(MaxFallSeconds, 0.1f);

    PivotInputReleaseGrace = FMath::Clamp(PivotInputReleaseGrace, 0.0f, 0.2f);
    PivotBlendOutSeconds = FMath::Clamp(PivotBlendOutSeconds, 0.0f, 0.3f);
    PivotRunBlendOutSeconds = FMath::Clamp(PivotRunBlendOutSeconds, 0.05f, 0.3f);

    AirBaseSpeed = WalkSpeed;

    RefreshMovementSettings();

    MinZoomDistance = FMath::Max(MinZoomDistance, 1.0f);
    MaxZoomDistance = FMath::Max(MaxZoomDistance, MinZoomDistance);
    ZoomStep = FMath::Max(ZoomStep, 1.0f);
    ZoomInterpSpeed = FMath::Max(ZoomInterpSpeed, 0.1f);

    // 캐릭터 BP에 지정한 카메라 거리를 시작값으로 사용한다.
    TargetZoomDistance = FMath::Clamp(
        CameraBoom->TargetArmLength, MinZoomDistance, MaxZoomDistance);
    CameraBoom->TargetArmLength = TargetZoomDistance;
}

// 피벗·점프·카메라를 갱신하고 현재 플레이어의 추락을 판정한다.
void ALMPlayerCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    UpdatePivot();
    TryBufferedJump();
    UpdateCameraZoom(DeltaSeconds);

    if (bPlayerDeathStarted || !GetController<APlayerController>())
        return;

    const UCharacterMovementComponent* Movement = GetCharacterMovement();
    FallSeconds = CountFallSeconds(FallSeconds, DeltaSeconds, Movement->IsFalling(), Movement->Velocity.Z);
    if (FallSeconds >= MaxFallSeconds || GetActorLocation().Z <= FallDeathZ)
        StartFallDeath();
}

// Kill Z에서도 게임 모드가 부활을 마칠 때까지 플레이어의 몸체를 유지한다.
void ALMPlayerCharacter::FellOutOfWorld(const UDamageType& DamageType)
{
    if (GetController<APlayerController>())
        StartFallDeath();
    else
        Super::FellOutOfWorld(DamageType);
}

/** 입력 실행·해제·취소를 각각 연결하여 입력 상태가 남지 않게 한다. */
void ALMPlayerCharacter::SetupPlayerInputComponent(
    UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);

    UEnhancedInputComponent* Input =
        Cast<UEnhancedInputComponent>(PlayerInputComponent);

    if (!ensureMsgf(
            Input,
            TEXT("Enhanced Input Component is required.")) ||
        !ensureMsgf(
            MoveAction && LookAction && JumpAction && SprintAction,
            TEXT("Assign MoveAction, LookAction, JumpAction and SprintAction in the player BP.")))
    {
        return;
    }

    Input->BindAction(
        MoveAction, ETriggerEvent::Triggered,
        this, &ThisClass::Move);

    Input->BindAction(
        MoveAction, ETriggerEvent::Completed,
        this, &ThisClass::ClearMoveInput);

    Input->BindAction(
    MoveAction, ETriggerEvent::Canceled,
    this, &ThisClass::CancelMoveInput);

    Input->BindAction(
        LookAction, ETriggerEvent::Triggered,
        this, &ThisClass::Look);

    Input->BindAction(
        JumpAction, ETriggerEvent::Started,
        this, &ThisClass::RequestJump);

    Input->BindAction(
        JumpAction, ETriggerEvent::Completed,
        this, &ThisClass::ReleaseJumpInput);

    Input->BindAction(
        JumpAction, ETriggerEvent::Canceled,
        this, &ThisClass::CancelPendingJump);

    Input->BindAction(
        SprintAction, ETriggerEvent::Started,
        this, &ThisClass::StartSprint);

    // Shift를 놓는 Completed에는 달리기를 끄지 않는다. 이동키 해제 시 초기화한다.
    Input->BindAction(
        SprintAction, ETriggerEvent::Canceled,
        this, &ThisClass::StopSprint);

    if (ensureMsgf(
            CameraZoomAction,
            TEXT("Assign CameraZoomAction in the player BP.")))
    {
        Input->BindAction(
            CameraZoomAction, ETriggerEvent::Triggered,
            this, &ThisClass::ZoomCamera);
    }
}

/** 현재 제한을 통과한 유효한 이동 입력이 있는지 반환한다. */
bool ALMPlayerCharacter::HasMoveInput() const
{
    return UsesFreeMovement() &&
        MovementPolicy.AllowMove &&
        Controller &&
        !IsMoveInputIgnored() &&
        !MoveAxis.IsNearlyZero(0.01f);
}

/** 유지 중인 달리기 토글과 현재 이동·달리기 허용 조건을 함께 검사한다. */
bool ALMPlayerCharacter::IsRunRequestedAndAllowed() const
{
    return UsesFreeMovement() &&
        MovementPolicy.AllowMove &&
        MovementPolicy.AllowRun &&
        bWantsToRun;
}

/** 현재 방향키를 카메라의 수평 방향으로 변환한다. */
FVector ALMPlayerCharacter::GetMoveDirection() const
{
    if (!Controller)
    {
        return FVector::ZeroVector;
    }

    const FRotationMatrix CameraAxes(
        FRotator(0.0f, Controller->GetControlRotation().Yaw, 0.0f));

    return (CameraAxes.GetUnitAxis(EAxis::X) * MoveAxis.Y +
            CameraAxes.GetUnitAxis(EAxis::Y) * MoveAxis.X).GetSafeNormal2D();
}

/** 카메라의 수평 방향을 기준으로 이동 입력을 전달한다. */
void ALMPlayerCharacter::Move(const FInputActionValue& Value)
{
    // 대각선 입력의 크기가 직선 입력보다 커지지 않도록 제한한다.
    MoveAxis = Value.Get<FVector2D>().GetClampedToMaxSize(1.0f);

    if (MoveAxis.IsNearlyZero(0.01f))
    {
        ClearMoveInput();
        return;
    }

    // 취소 과정에서 입력 상태가 정리되어도 이번 프레임의 이동 의도를 유지한다.
    const FVector2D RequestedAxis = MoveAxis;
    RequestRecoveryCancel();
    MoveAxis = RequestedAxis;

    if (!HasMoveInput())
    {
        CancelMoveInput();
        return;
    }

    if (RunReleaseDeadline >= 0.0 &&
        GetWorld() &&
        GetWorld()->GetTimeSeconds() >= RunReleaseDeadline)
    {
        StopSprint();
    }

    RunReleaseDeadline = -1.0;

    const FVector DesiredDirection = GetMoveDirection();

    if (IsPivoting())
    {
        UpdatePivotExit();
        if (IsPivoting())
        {
            return;
        }
    }
    else if (TryStartPivot(DesiredDirection))
    {
        return;
    }

    AddMovementInput(DesiredDirection, MoveAxis.Size());
}

/** 현재 행동이 회복 중일 때 이동 입력에 의한 취소를 요청한다. */
void ALMPlayerCharacter::RequestRecoveryCancel()
{
    UAbilitySystemComponent* ASC = GetAbilitySystemComponent();

    if (!ASC || !Controller || IsMoveInputIgnored())
    {
        return;
    }

    if (ASC->HasMatchingGameplayTag(LMGameplayTags::State_Input_Blocked) || IsMovementBlockedByAbilities())
    {
        return;
    }

    // 눌러 둔 방향키도 대시 마무리에 들어간 첫 입력 프레임에 이동으로 이어진다.
    if (HasMoveInput())
    {
        if (ULMDodgeAbility* const Dodge = Cast<ULMDodgeAbility>(ASC->GetAnimatingAbility()))
            Dodge->FinishRecoveryOnInput();
    }

    if (!ASC->HasMatchingGameplayTag(LMGameplayTags::State_Action_Recovery))
    {
        return;
    }

    FGameplayEventData Payload;
    Payload.EventTag = LMGameplayTags::Event_Action_CancelRecovery;
    Payload.Instigator = this;
    Payload.Target = this;

    UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(this, LMGameplayTags::Event_Action_CancelRecovery, Payload);
}

/** 이동은 즉시 해제하고, 달리기 의도만 방향키 교체 시간 동안 보존한다. */
void ALMPlayerCharacter::ClearMoveInput()
{
    MoveAxis = FVector2D::ZeroVector;
    ConsumeMovementInputVector();

    if ((bWantsToRun || IsPivoting()) && GetWorld())
    {
        if (RunReleaseDeadline < 0.0)
        {
            RunReleaseDeadline =
                GetWorld()->GetTimeSeconds() +
                (IsPivoting() ? PivotInputReleaseGrace : LMPivot::RunReleaseGrace);
        }
    }
    else
    {
        StopSprint();
    }

    UpdatePivotExit();
}

/** 허용된 마우스 입력으로 카메라의 컨트롤러 회전을 변경한다. */
void ALMPlayerCharacter::Look(const FInputActionValue& Value)
{
    if (!Controller ||
        !MovementPolicy.AllowLook ||
        Controller->IsLookInputIgnored())
    {
        return;
    }

    const FVector2D LookAxis = Value.Get<FVector2D>();

    AddControllerYawInput(LookAxis.X);
    AddControllerPitchInput(LookAxis.Y);
}

bool ALMPlayerCharacter::CanUseCameraZoom() const
{
    const APlayerController* PlayerController =
        Cast<APlayerController>(Controller);

    if (!PlayerController ||
        !PlayerController->IsLocalController() ||
        !MovementPolicy.AllowLook ||
        PlayerController->IsLookInputIgnored() ||
        PlayerController->GetViewTarget() != this)
    {
        return false;
    }

    const ALMPlayerCameraManager* CameraManager =
        Cast<ALMPlayerCameraManager>(PlayerController->PlayerCameraManager);

    return !CameraManager || !CameraManager->IsSequenceCameraActive();
}

// 같은 휠 입력을 다른 기능에서 사용하지 않았을 때만 기존 줌을 적용한다.
void ALMPlayerCharacter::ZoomCamera(const FInputActionValue& Value)
{
    if (!CanUseCameraZoom()) return;

    const float WheelInput = Value.Get<float>();
    ALMPlayerController* PlayerController = Cast<ALMPlayerController>(Controller);
    if (PlayerController && PlayerController->HandleMouseWheel(WheelInput))
        return;

    // 보간 중에도 연속 휠 입력이 빠지지 않도록 목표 거리에 누적한다.
    TargetZoomDistance = FMath::Clamp(TargetZoomDistance - WheelInput * ZoomStep, MinZoomDistance, MaxZoomDistance);
}

void ALMPlayerCharacter::UpdateCameraZoom(float DeltaSeconds)
{
    if (!CanUseCameraZoom())
    {
        return;
    }

    CameraBoom->TargetArmLength = FMath::FInterpTo(
        CameraBoom->TargetArmLength, TargetZoomDistance,
        DeltaSeconds, ZoomInterpSpeed);
}

/** 기본 점프 요청과 실행이 현재 행동 제한을 통과하는지 검사한다. */
bool ALMPlayerCharacter::CanUseBasicJump() const
{
    return UsesFreeMovement() &&
        MovementPolicy.AllowJump &&
        Controller &&
        !IsMoveInputIgnored();
}

/** 행동 제한과 엔진의 기본 점프 가능 조건을 함께 검사한다. */
bool ALMPlayerCharacter::CanJumpInternal_Implementation() const
{
    return CanUseBasicJump() &&
        Super::CanJumpInternal_Implementation();
}

/** 지상 준비 또는 착지 직전 입력 버퍼에 사용할 점프 요청을 기록한다. */
void ALMPlayerCharacter::RequestJump()
{
    RequestRecoveryCancel();

    if (!CanUseBasicJump() || bJumpIssued || !GetWorld())
    {
        return;
    }

    const UCharacterMovementComponent* Movement =
        GetCharacterMovement();

    const bool bGrounded = Movement->IsMovingOnGround();

    if ((!bGrounded && !Movement->IsFalling()) ||
        (bGrounded && !CanJump()) ||
        (!bGrounded && JumpBufferSeconds <= 0.0f))
    {
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();

    CancelPivot();

    bJumpPending = true;
    bJumpBeganGrounded = bGrounded;

    // 이동 중 달리기를 요청했다면 준비 대기를 생략한다.
    // 대기하는 동안 발판을 벗어나 점프 예약이 취소되는 경우를 줄인다.
    const bool bRunningJump =
        bGrounded &&
        IsRunRequestedAndAllowed() &&
        HasMoveInput() &&
        GetVelocity().Size2D() > 5.0f;

    JumpRequestedAt = Now;
    JumpReadyAt = Now +
        (bGrounded && !bRunningJump ? JumpPreparationSeconds : 0.0f);

    // 공중에서 누른 점프 입력의 유효 시간이다.
    JumpExpiresAt = Now + JumpBufferSeconds;

    TryBufferedJump();
}

/** 정상적인 버튼 해제에서는 짧게 누른 1회 점프 요청을 보존한다. */
void ALMPlayerCharacter::ReleaseJumpInput()
{
    // 엔진이 아직 처리하지 않은 명령은 검사 시점까지 유지한다.
    if (!bJumpIssued)
    {
        StopJumping();
    }
}

/** 준비 완료·유효 시간·허용 조건을 확인하여 점프 명령을 한 번 발행한다. */
void ALMPlayerCharacter::TryBufferedJump()
{
    if ((!bJumpPending && !bJumpIssued) || !GetWorld())
    {
        return;
    }

    if (!CanUseBasicJump())
    {
        CancelPendingJump();
        return;
    }

    if (bJumpIssued)
    {
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    const bool bGrounded =
        GetCharacterMovement()->IsMovingOnGround();

    if ((!bJumpBeganGrounded && Now > JumpExpiresAt) ||
        (bJumpBeganGrounded && !bGrounded))
    {
        CancelPendingJump();
        return;
    }

    if (!bGrounded || Now < JumpReadyAt)
    {
        return;
    }

    bJumpPending = false;
    bJumpIssued = true;

    if (!ExecutePreparedJump())
    {
        CancelPendingJump();
    }
}

/** 준비된 점프를 엔진에 요청한다. 이후 GAS 승인 경로를 연결할 지점이다. */
bool ALMPlayerCharacter::ExecutePreparedJump()
{
    if (!CanJump())
    {
        return false;
    }

    Jump();
    return true;
}

/** 엔진의 점프 검사 후 성공하지 못한 1회 명령을 정리한다. */
void ALMPlayerCharacter::CheckJumpInput(float DeltaTime)
{
    if (bJumpIssued && !CanUseBasicJump())
    {
        CancelPendingJump();
    }

    Super::CheckJumpInput(DeltaTime);

    // 성공했다면 OnJumped에서 이미 false로 바뀐다.
    if (bJumpIssued)
    {
        CancelPendingJump();
    }
}

/** 실제 도약 성공 시 속도·시간·발생 번호를 기록한다. */
void ALMPlayerCharacter::OnJumped_Implementation()
{
    Super::OnJumped_Implementation();

    const double Now = GetWorld()->GetTimeSeconds();

    PreparationElapsed =
        (bJumpIssued && bJumpBeganGrounded)
        ? static_cast<float>(Now - JumpRequestedAt)
        : 0.0f;

    LastJumpTime = Now;
    TakeoffSpeed = GetVelocity().Size2D();

    bCurrentFallFromJump = true;
    bJumpPending = false;
    bJumpIssued = false;

    ++JumpSerial;

    // 버튼을 계속 누르고 있어도 이번 1회 명령은 소비한다.
    StopJumping();
}

/** 준비·예약·미처리 점프 명령을 취소한다. 실제 공중 속도는 제거하지 않는다. */
void ALMPlayerCharacter::CancelPendingJump()
{
    bJumpPending = false;
    bJumpIssued = false;
    bJumpBeganGrounded = false;

    JumpRequestedAt = -1.0;
    JumpReadyAt = -1.0;
    JumpExpiresAt = -1.0;

    StopJumping();
}

/** 공중 진입 당시 속도를 기록하여 공중 Shift 변경과 분리한다. */
void ALMPlayerCharacter::CaptureAirSpeed()
{
    const float Scale = MovementPolicy.SpeedMultiplier;

    AirBaseSpeed = Scale > KINDA_SMALL_NUMBER
        ? FMath::Max(WalkSpeed, GetVelocity().Size2D() / Scale)
        : WalkSpeed;
}

/** 지상·공중 전환에 맞춰 속도 기준과 점프 예약을 갱신한다. */
void ALMPlayerCharacter::OnMovementModeChanged(
    EMovementMode PreviousMode,
    uint8 PreviousCustomMode)
{
    Super::OnMovementModeChanged(
        PreviousMode, PreviousCustomMode);

    const UCharacterMovementComponent* Movement =
        GetCharacterMovement();

    if (!Movement->IsMovingOnGround())
    {
        CancelPivot();
    }

    if (Movement->IsFalling() && PreviousMode != MOVE_Falling)
    {
        FallSeconds = 0.0;
        bCurrentFallFromJump = false;

        if (UsesFreeMovement())
        {
            CaptureAirSpeed();
        }

        // 지상에서 준비하는 동안 발판 밖으로 나갔다면 요청을 취소한다.
        if (bJumpPending && bJumpBeganGrounded && !bJumpIssued)
        {
            CancelPendingJump();
        }
    }
    else if (Movement->IsMovingOnGround())
    {
        bCurrentFallFromJump = false;
    }
    else if (!Movement->IsFalling())
    {
        bCurrentFallFromJump = false;
        CancelPendingJump();
    }

    RefreshMovementSettings();
}

/** 플레이어의 착지 애니메이션 정보를 기록한 뒤 Base의 공통 착지 처리를 호출한다. */
void ALMPlayerCharacter::Landed(const FHitResult& Hit)
{
    // 같은 프레임에 다시 발판을 벗어나도 직전 추락 시간이 이어지지 않게 한다.
    FallSeconds = 0.0;
    bFreeMovementAtLanding = UsesFreeMovement();

    // 부모의 착지 처리 전에 아래 방향 속도를 기록한다.
    LandingImpactSpeed = FMath::Max(0.0f, -GetVelocity().Z);

    bMovingAtLanding = HasMoveInput();

    LastLandingTime = GetWorld()->GetTimeSeconds();

    ++LandingSerial;

    // Base가 GAS 착지 이벤트를 보내기 전에 플레이어 애니메이션 기록을 준비한다.
    Super::Landed(Hit);
}

/** 지상에서 유효한 점프 준비가 진행 중인지 반환한다. */
bool ALMPlayerCharacter::IsPreparingJump() const
{
    return (bJumpPending || bJumpIssued) &&
        bJumpBeganGrounded &&
        CanUseBasicJump() &&
        GetCharacterMovement()->IsMovingOnGround();
}

/** 준비부터 이륙 이후까지 연속된 애니메이션 경과 시간을 반환한다. */
float ALMPlayerCharacter::GetJumpAnimationElapsed() const
{
    if (!GetWorld())
    {
        return 0.0f;
    }

    const double Now = GetWorld()->GetTimeSeconds();

    if (IsPreparingJump())
    {
        return static_cast<float>(Now - JumpRequestedAt);
    }

    return bCurrentFallFromJump
        ? PreparationElapsed +
            static_cast<float>(Now - LastJumpTime)
        : 0.0f;
}

/** Shift를 누를 때마다 달리기를 전환한다. 키 해제로는 달리기를 중단하지 않는다. */
void ALMPlayerCharacter::StartSprint()
{
    if (!UsesFreeMovement() ||
        !MovementPolicy.AllowMove ||
        !MovementPolicy.AllowRun ||
        !Controller ||
        IsMoveInputIgnored())
    {
        return;
    }

    bWantsToRun = !bWantsToRun;
    RunReleaseDeadline = -1.0;

    UpdatePivotExit();
    RefreshMovementSettings();
}

/** 달리기 의도를 해제하고 피벗의 다음 구간도 갱신한다. */
void ALMPlayerCharacter::StopSprint()
{
    bWantsToRun = false;
    RunReleaseDeadline = -1.0;

    UpdatePivotExit();
    RefreshMovementSettings();
}

/** 현재 조건과 속도 배율을 합쳐 자유 이동의 회전·최고 속도를 적용한다. */
void ALMPlayerCharacter::RefreshMovementSettings()
{
    UCharacterMovementComponent* Movement =
        GetCharacterMovement();

    Movement->bOrientRotationToMovement =
        UsesFreeMovement() &&
        MovementPolicy.FaceMovement &&
        MovementPolicy.AllowMove &&
        !IsPivoting();

    if (Movement->bOrientRotationToMovement)
    {
        bUseControllerRotationYaw = false;
        Movement->bUseControllerDesiredRotation = false;
    }

    // 외부 행동이 이동을 맡는 동안에는 자유 이동의 속도를 덮어쓰지 않는다.
    if (!UsesFreeMovement())
    {
        return;
    }

    if (Movement->IsMovingOnGround())
    {
        Movement->MaxWalkSpeed =
            (IsRunRequestedAndAllowed() ? RunSpeed : WalkSpeed) *
            MovementPolicy.SpeedMultiplier;
    }
    else if (Movement->IsFalling())
    {
        Movement->MaxWalkSpeed =
            AirBaseSpeed * MovementPolicy.SpeedMultiplier;
    }
}

/** 기본 이동 정책을 저장하고 현재 GAS 상태의 제한을 함께 반영한다. */
void ALMPlayerCharacter::ApplyFreeMovementPolicy(const FLMFreeMovementPolicy& NewPolicy)
{
    BaseMovementPolicy = NewPolicy;

    RefreshMovementPolicyFromAbilities();
}

/** 최종 이동 정책을 적용하고 허용되지 않는 이동 요청을 정리한다. */
void ALMPlayerCharacter::ApplyResolvedMovementPolicy(const FLMFreeMovementPolicy& NewPolicy)
{
    const bool bWasExternal = MovementPolicy.ExternalMovement;

    MovementPolicy = NewPolicy;
    MovementPolicy.SpeedMultiplier = FMath::Max(0.0f, MovementPolicy.SpeedMultiplier);

    if (IsPivoting() && !CanUsePivot())
    {
        CancelPivot();
    }

    // 제한이 해제되었을 때 이전 달리기 토글이 저절로 재개되지 않게 한다.
    if (!UsesFreeMovement() || !MovementPolicy.AllowMove || !MovementPolicy.AllowRun)
    {
        bWantsToRun = false;
    }

    if (!CanUseBasicJump())
    {
        CancelPendingJump();
    }

    if (!MovementPolicy.AllowMove || !UsesFreeMovement())
    {
        ConsumeMovementInputVector();
    }

    if (!UsesFreeMovement())
    {
        bCurrentFallFromJump = false;
    }

    // 외부 행동이 공중에서 끝나면 현재 속도를 자유 이동의 기준으로 사용한다.
    if (bWasExternal && UsesFreeMovement() && GetCharacterMovement()->IsFalling())
    {
        CaptureAirSpeed();
    }

    RefreshMovementSettings();
}

void ALMPlayerCharacter::Restart()
{
    Super::Restart();

    if (ScanComponent)
    {
        const APlayerController* PlayerController = Cast<APlayerController>(GetController());
        const ALMPlayerCameraManager* CameraManager = PlayerController && PlayerController->IsLocalController()
            ? Cast<ALMPlayerCameraManager>(PlayerController->PlayerCameraManager) : nullptr;
        ScanComponent->InitializeScan(CameraManager ? CameraManager->GetPostProcessModifier() : nullptr);
    }
}

/** 조종 해제 시 GAS 연결과 스캔·이동·점프 요청을 정리한다. */
void ALMPlayerCharacter::UnPossessed()
{
    FallSeconds = 0.0;
    ClearDamageReaction();
    DisconnectAbilitySystem();

    if (ScanComponent)
    {
        ScanComponent->StopScan();
    }

    ClearMoveInput();
    CancelMoveInput();

    CancelPendingJump();
    ConsumeMovementInputVector();

    Super::UnPossessed();

    RefreshMovementSettings();
}

/** 현재 피벗의 재생 인스턴스를 찾는다. */
FAnimMontageInstance* ALMPlayerCharacter::GetPivotInstance() const
{
    UAnimInstance* Anim = PivotAnimInstance.Get();

    return Anim && IsPivoting()
        ? Anim->GetMontageInstanceForID(PivotInstanceID)
        : nullptr;
}

/** 정지 / 기립 구간인지 확인한다. */
bool ALMPlayerCharacter::IsPivotRecovering() const
{
    const FAnimMontageInstance* Instance = GetPivotInstance();

    return Instance && Instance->GetCurrentSection() == LMPivot::Stop;
}

/** 현재 이동 정책과 접지 상태가 피벗을 허용하는지 검사한다. */
bool ALMPlayerCharacter::CanUsePivot() const
{
    return UsesFreeMovement() &&
        MovementPolicy.AllowMove &&
        MovementPolicy.AllowRun &&
        MovementPolicy.FaceMovement &&
        MovementPolicy.SpeedMultiplier > KINDA_SMALL_NUMBER &&
        Controller &&
        !IsMoveInputIgnored() &&
        GetCharacterMovement()->IsMovingOnGround();
}

/** 충분한 달리기 속도에서 반대 입력이 들어오면 피벗을 시작한다. */
bool ALMPlayerCharacter::TryStartPivot(const FVector& DesireDirection)
{
    if (IsPivoting() ||
        !PivotMontage ||
        !CanUsePivot() ||
        !IsRunRequestedAndAllowed() ||
        IsPreparingJump() ||
        DesireDirection.IsNearlyZero())
    {
        return false;
    }

    const float Speed = GetVelocity().Size2D();
    const float MinimumSpeed = RunSpeed * MovementPolicy.SpeedMultiplier * 0.75f;

    if (Speed < MinimumSpeed)
    {
        return false;
    }

    const float DirectionDot = FVector::DotProduct(
        GetVelocity().GetSafeNormal2D(),
        DesireDirection);

    const float RequiredDot = FMath::Cos(
        FMath::DegreesToRadians(PivotMinimumAngle));

    if (DirectionDot > RequiredDot)
    {
        return false;
    }

    UAnimInstance* Anim = GetMesh()->GetAnimInstance();

    if (!Anim)
    {
        return false;
    }

    if (!ensureMsgf(
       PivotMontage->HasRootMotion() &&
       PivotMontage->GetSectionIndex(LMPivot::Turn) == 0 &&
       PivotMontage->GetSectionIndex(LMPivot::Run) != INDEX_NONE &&
       PivotMontage->GetSectionIndex(LMPivot::Stop) != INDEX_NONE,
       TEXT("Pivot montage requires root motion and Turn/Run/Stop sections.")))
    {
        return false;
    }

    // 다른 전신 동작이나 루트 모션을 피벗으로 끊지 않는다.
    for (const FAnimMontageInstance* Other : Anim->MontageInstances)
    {
        if (Other && Other->Montage &&
            (Other->Montage->GetGroupName() ==
                PivotMontage->GetGroupName() ||
                Other->Montage->HasRootMotion()))
        {
            return false;
        }
    }

    // 지지 자세가 흔들리지 않도록 목표 방향은 시작할 때 고정한다.
    PivotMotionWarping->AddOrUpdateWarpTargetFromTransform(
        LMPivot::Facing,
        FTransform(DesireDirection.Rotation(), GetActorLocation()));

    const float PlayRate = FMath::Clamp(
        Speed / FMath::Max(PivotAnimationReferenceSpeed, 1.0f),
        0.25f,
        2.0f);

    const float Result = Anim->Montage_Play(
        PivotMontage,
        PlayRate,
        EMontagePlayReturnType::MontageLength,
        0.0f,
        false);

    FAnimMontageInstance* Instance =
        Anim->GetActiveInstanceForMontage(PivotMontage);

    if (Result <= 0.0f || !Instance)
    {
        if (Result > 0.0f)
        {
            Anim->Montage_Stop(0.0f, PivotMontage);
        }

        PivotMotionWarping->RemoveWarpTarget(LMPivot::Facing);
        return false;
    }

    PivotAnimInstance = Anim;
    PivotInstanceID = Instance->GetInstanceID();
    RunReleaseDeadline = -1.0;

    CancelPendingJump();
    ConsumeMovementInputVector();

    FOnMontageEnded EndDelegate;
    EndDelegate.BindUObject(
        this,
        &ThisClass::OnPivotEnded,
        PivotInstanceID);

    Anim->Montage_SetEndDelegate(EndDelegate, PivotMontage);

    FOnMontageBlendingOutStarted BlendOutDelegate;
    BlendOutDelegate.BindUObject(
        this,
        &ThisClass::OnPivotBlendingOut,
        PivotInstanceID);
    Anim->Montage_SetBlendingOutDelegate(BlendOutDelegate, PivotMontage);

    Instance->SetNextSectionName(LMPivot::Run, NAME_None);
    Instance->SetNextSectionName(LMPivot::Stop, NAME_None);

    UpdatePivotExit();
    RefreshMovementSettings();
    return true;
}

/** 회전과 재가속을 이어 재생하고, Run 끝 또는 새 입력에서 일반 이동에 연결한다. */
void ALMPlayerCharacter::UpdatePivotExit()
{
    FAnimMontageInstance* Instance = GetPivotInstance();

    if (!Instance ||
        !Instance->IsActive())
    {
        return;
    }

    const bool bHasInput = HasMoveInput();
    const bool bChangingMoveKey =
        RunReleaseDeadline >= 0.0 && GetWorld() &&
        GetWorld()->GetTimeSeconds() < RunReleaseDeadline;

    const FName Section = Instance->GetCurrentSection();
    if (Section == LMPivot::Turn)
    {
        // Shift를 다시 눌러 걷기로 바꾼 경우에도 이동 입력은 이어간다.
        Instance->SetNextSectionName(
            LMPivot::Turn,
            (bHasInput || bChangingMoveKey) ? LMPivot::Run : LMPivot::Stop);
        return;
    }

    if (Section == LMPivot::Run)
    {
        // 같은 방향을 유지하면 Run의 밀어내기·재가속 동작을 보존한다.
        // 입력을 놓거나 새 방향/걷기를 요청하면 남은 Run을 기다리지 않는다.
        const bool bChangeDirection = bHasInput &&
            FVector::DotProduct(GetMoveDirection(), GetActorForwardVector()) <
                LMPivot::RunContinuationDot;

        if ((!bHasInput && !bChangingMoveKey) ||
            (bHasInput && (!IsRunRequestedAndAllowed() || bChangeDirection)))
        {
            BlendOutPivot(PivotBlendOutSeconds);
            return;
        }

        float RunStart = 0.0f;
        float RunEnd = 0.0f;
        Instance->Montage->GetSectionStartAndEndTime(
            Instance->Montage->GetSectionIndex(LMPivot::Run), RunStart, RunEnd);

        const float PlayRate = FMath::Max(
            Instance->GetPlayRate() * Instance->Montage->RateScale,
            KINDA_SMALL_NUMBER);
        const float SecondsRemaining =
            FMath::Max(RunEnd - Instance->GetPosition(), 0.0f) / PlayRate;

        if (SecondsRemaining <= PivotRunBlendOutSeconds)
        {
            BlendOutPivot(PivotRunBlendOutSeconds);
        }
    }
    else if (Section == LMPivot::Stop && bHasInput)
    {
        // 정지 모션 중 재입력에도 즉시 이동을 재개한다.
        BlendOutPivot(PivotBlendOutSeconds);
    }
}

/** 피벗 유지 조건과 방향키 교체 중의 짧은 입력 공백을 처리한다. */
void ALMPlayerCharacter::UpdatePivot()
{
    if (RunReleaseDeadline >= 0.0 &&
        GetWorld() &&
        GetWorld()->GetTimeSeconds() >= RunReleaseDeadline)
    {
        StopSprint();
    }

    if (!IsPivoting())
    {
        return;
    }

    if (!CanUsePivot() ||
        !GetPivotInstance() ||
        PivotAnimInstance.Get() != GetMesh()->GetAnimInstance())
    {
        CancelPivot();
        return;
    }

    UpdatePivotExit();
}

/** 포즈는 블렌드 아웃하되, 멈춘 몽타주의 루트 모션과 이동 잠금은 함께 해제한다. */
void ALMPlayerCharacter::BlendOutPivot(float BlendSeconds)
{
    if (!IsPivoting())
    {
        return;
    }

    FAnimMontageInstance* Instance = GetPivotInstance();
    const int32 StoppingInstanceID = PivotInstanceID;
    if (Instance)
    {
        Instance->Stop(
            FAlphaBlend(Instance->Montage->BlendOut, FMath::Max(BlendSeconds, 0.0f)),
            true);
    }

    // 종료 콜백이 지연되는 프레임에도 같은 입력 처리에서 이동을 이어간다.
    if (PivotInstanceID == StoppingInstanceID)
    {
        FinishPivot();
    }
}

/** 피벗 상태를 해제하고 현재 이동 정책을 다시 적용한다. */
void ALMPlayerCharacter::FinishPivot()
{
    PivotInstanceID = INDEX_NONE;
    PivotAnimInstance.Reset();

    PivotMotionWarping->RemoveWarpTarget(LMPivot::Facing);

    if (!HasMoveInput() &&
        (RunReleaseDeadline < 0.0 || !GetWorld() ||
         GetWorld()->GetTimeSeconds() >= RunReleaseDeadline))
    {
        bWantsToRun = false;
        RunReleaseDeadline = -1.0;
    }

    RefreshMovementSettings();
}

/** 엔진이 루트 모션 몽타주를 해제하면 종료 포즈가 남아 있어도 이동은 재개한다. */
void ALMPlayerCharacter::OnPivotBlendingOut(
    UAnimMontage* Montage, bool bInterrupted, int32 FinishedInstanceID)
{
    if (FinishedInstanceID == PivotInstanceID)
    {
        FinishPivot();
    }
}

/**  현재 피벗의 종료 알림만 처리한다. */
void ALMPlayerCharacter::OnPivotEnded(UAnimMontage* Montage, bool bInterrupted, int32 FinishedInstanceID)
{
    if (FinishedInstanceID == PivotInstanceID)
    {
        FinishPivot();
    }
}

/** 현재 피벗만 중단하고 다른 몽타주는 건드리지 않는다. */
void ALMPlayerCharacter::CancelPivot()
{
    BlendOutPivot(PivotBlendOutSeconds);
}

/** 강제 입력 취소에서는 달리기 유예와 피벗을 즉시 정리한다. */
void ALMPlayerCharacter::CancelMoveInput()
{
    MoveAxis = FVector2D::ZeroVector;
    ConsumeMovementInputVector();
    StopSprint();
    CancelPivot();
}

/** 캐릭터 종료 시 GAS 연결과 남아 있는 이동·점프 처리를 정리한다. */
void ALMPlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopAwakeningWatch();
    ClearDamageReaction();
    DisconnectAbilitySystem();

    BlendOutPivot(0.0f);
    CancelMoveInput();
    CancelPendingJump();

    Super::EndPlay(EndPlayReason);
}

/** 조종 관계와 PlayerState가 준비된 뒤 ASC를 연결한다. */
void ALMPlayerCharacter::PossessedBy(AController* NewController)
{
    // 부모 구현에서 Controller와 PlayerState를 설정한다.
    Super::PossessedBy(NewController);

    ALMPlayerState* State = GetPlayerState<ALMPlayerState>();
    ULMAbilitySystemComponent* ASC = State ? Cast<ULMAbilitySystemComponent>(State->GetAbilitySystemComponent()) : nullptr;
    InitializeAbilitySystem(State, ASC);
}

/** Base의 ActorInfo 연결이 끝난 뒤 PlayerState 소유의 기본 능력을 준비한다. */
void ALMPlayerCharacter::OnAbilitySystemReady()
{
    Super::OnAbilitySystemReady();

    UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
    ULMCombatAttributeSet* PlayerStats = ASC ? const_cast<ULMCombatAttributeSet*>(ASC->GetSet<ULMCombatAttributeSet>()) : nullptr;
    if (DamageAttributes.Get() != PlayerStats)
    {
        if (DamageAttributes.IsValid())
            DamageAttributes->OnDamageApplied.Remove(PlayerDamageHandle);
        PlayerDamageHandle.Reset();
        DamageAttributes = PlayerStats;
    }
    if (PlayerStats && !PlayerDamageHandle.IsValid())
        PlayerDamageHandle = PlayerStats->OnDamageApplied.AddUObject(this, &ThisClass::HandlePlayerDamage);

    ALMPlayerState* State = ASC ? Cast<ALMPlayerState>(ASC->GetOwnerActor()) : nullptr;
    if (State)
    {
        State->EnsureStartupAbilitiesGranted();
    }
}

/** 공통 상태 알림을 플레이어 전용 이동 정책에 반영한다. */
void ALMPlayerCharacter::OnAbilitySystemTagsChanged()
{
    Super::OnAbilitySystemTagsChanged();
    RefreshMovementPolicyFromAbilities();
}

/** 기본 이동 정책에 현재 GAS 상태의 제한을 합산한다. */
void ALMPlayerCharacter::RefreshMovementPolicyFromAbilities()
{
    // 일시적인 제한이 기본 정책에 누적되지 않도록 매번 기본값에서 계산한다.
    FLMFreeMovementPolicy Resolved = BaseMovementPolicy;

    Resolved.ExternalMovement = Resolved.ExternalMovement || IsMovementControlledByAbilities();

    if (IsMovementBlockedByAbilities() || Resolved.ExternalMovement)
    {
        Resolved.AllowMove = false;
        Resolved.AllowJump = false;
        Resolved.AllowRun = false;
        Resolved.FaceMovement = false;
    }

    if (bPlayerDeathStarted)
        Resolved.AllowLook = false;

    // 카메라 조작 허용 여부는 기본 정책의 AllowLook을 유지한다.
    ApplyResolvedMovementPolicy(Resolved);
}

// 적이 공격을 패링하면 공격을 중단하고 피격 몽타주만 재생한다.
void ALMPlayerCharacter::ReceiveParryReaction(ALMBaseCharacter* Parrier)
{
    UAbilitySystemComponent* PlayerASC = GetAbilitySystemComponent();
    if (!PlayerASC || PlayerASC->GetAvatarActor() != this || !IsHostileTo(Parrier) || IsActorBeingDestroyed() || bPlayerDeathStarted || bAwakeningStarted)
        return;

    // 같은 공격이 다른 타격을 내지 않도록 피격 모션에 앞서 무기 판정을 닫는다.
    if (const ULMAttackAbility* ParriedAttack = Cast<ULMAttackAbility>(PlayerASC->GetAnimatingAbility()))
        PlayerASC->CancelAbilityHandle(ParriedAttack->GetCurrentAbilitySpecHandle());

    if (ensureMsgf(IsValid(ParriedHitMontage.Get()), TEXT("%s: Assign ParriedHitMontage."), *GetName()))
        PlayAnimMontage(ParriedHitMontage);
}

// 추락으로 소진한 체력을 반영한 뒤 기존 사망·부활 경로에 전달한다.
void ALMPlayerCharacter::StartFallDeath()
{
    ULMCombatAttributeSet* PlayerStats = DamageAttributes.Get();
    if (bPlayerDeathStarted || !PlayerStats || !IsAliveForCombat())
        return;

    // 전투 피격용 각성 보호가 추락 사망을 막거나 사망 뒤 연출을 예약하지 않게 한다.
    StopAwakeningWatch();
    const float LostHealth = PlayerStats->GetHealth();
    PlayerStats->SetHealth(0.0f);
    HandlePlayerDamage(LostHealth, true);
}

// 각성 보호가 확정된 타격은 제외하고, 사망 태그를 먼저 붙여 연속 피해와 입력을 차단한다.
void ALMPlayerCharacter::HandlePlayerDamage(float ActualDamage, bool bHealthDepleted)
{
    ULMAbilitySystemComponent* PlayerASC = Cast<ULMAbilitySystemComponent>(GetAbilitySystemComponent());
    if (!PlayerASC || PlayerASC->GetAvatarActor() != this || IsActorBeingDestroyed() || bPlayerDeathStarted || bAwakeningStarted || ActualDamage <= 0.0f)
        return;

    if (bHealthDepleted)
    {
        bPlayerDeathStarted = true;
        bCanReceiveCombatDamage = false;
        bCanBeAttackTarget = false;
        PlayerASC->AddLooseGameplayTag(LMGameplayTags::State_Dead);
        PlayerASC->AddLooseGameplayTag(LMGameplayTags::State_Input_Blocked);
    }
    else if (PlayerASC->HasMatchingGameplayTag(LMGameplayTags::State_Stunned))
        return;

    PlayerASC->ClearAbilityInput(this);
    CancelMoveInput();
    CancelPendingJump();
    // 같은 프레임의 마지막 피해가 사망이어도 예약은 하나만 남긴다.
    GetWorldTimerManager().ClearTimer(DamageReactionTimer);
    DamageReactionTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::SendDamageReaction);
}

// 공격의 정리 코드가 몽타주를 다시 끊지 않도록 취소가 끝난 뒤 반응을 재생한다.
void ALMPlayerCharacter::SendDamageReaction()
{
    DamageReactionTimer.Invalidate();
    UAbilitySystemComponent* PlayerASC = GetAbilitySystemComponent();
    if (!PlayerASC || PlayerASC->GetAvatarActor() != this || IsActorBeingDestroyed() || bAwakeningStarted)
        return;

    TArray<FGameplayAbilitySpecHandle> StopHandles;
    for (const FGameplayAbilitySpec& AbilitySpec : PlayerASC->GetActivatableAbilities())
    {
        if (AbilitySpec.IsActive() && AbilitySpec.Ability && (bPlayerDeathStarted || AbilitySpec.Ability->IsA<ULMAttackAbility>() || AbilitySpec.Ability->IsA<ULMDodgeAbility>()))
            StopHandles.Add(AbilitySpec.Handle);
    }
    for (const FGameplayAbilitySpecHandle& StopHandle : StopHandles)
        PlayerASC->CancelAbilityHandle(StopHandle);

    if (bPlayerDeathStarted)
    {
        // 지형 충돌과 중력은 유지해 공중에서 죽어도 바닥으로 내려온다.
        GetCharacterMovement()->Velocity.X = 0.0f;
        GetCharacterMovement()->Velocity.Y = 0.0f;
        GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_GameTraceChannel4, ECR_Ignore);
        if (UAnimInstance* PlayerAnim = GetMesh()->GetAnimInstance())
            PlayerAnim->Montage_Stop(0.08f);
        OnPlayerDeathStarted();
        return;
    }

    if (ensureMsgf(HitReactAbility, TEXT("%s: Assign HitReactAbility and include it in the startup AbilitySet."), *GetName()))
        PlayerASC->TryActivateAbilityByClass(HitReactAbility);
}

// PlayerState의 ASC는 유지하되 이번 몸체가 소유한 구독·예약·태그만 회수한다.
void ALMPlayerCharacter::ClearDamageReaction()
{
    GetWorldTimerManager().ClearTimer(DamageReactionTimer);
    if (DamageAttributes.IsValid())
        DamageAttributes->OnDamageApplied.Remove(PlayerDamageHandle);
    DamageAttributes.Reset();
    PlayerDamageHandle.Reset();

    UAbilitySystemComponent* PlayerASC = GetAbilitySystemComponent();
    if (bPlayerDeathStarted && PlayerASC && PlayerASC->GetAvatarActor() == this)
    {
        // 먼저 입력 차단을 유지한 채 사망 태그를 정리하고, 바로 이어 ASC를 분리한다.
        PlayerASC->RemoveLooseGameplayTag(LMGameplayTags::State_Dead);
        PlayerASC->RemoveLooseGameplayTag(LMGameplayTags::State_Input_Blocked);
    }
    bPlayerDeathStarted = false;
}

// 전투 단계의 지정 엘리트를 약하게 보관하며 중복 호출로 1회 상태를 되돌리지 않는다.
bool ALMPlayerCharacter::WatchAwakening(ALMFieldMonsterCharacter* _AwakeningMob)
{
    if (bAwakeningStarted || IsActorBeingDestroyed()) return false;
    if (!IsValid(_AwakeningMob) || _AwakeningMob->GetWorld() != GetWorld() || !IsAliveForCombat() || !_AwakeningMob->IsAliveForCombat() || !IsHostileTo(_AwakeningMob))
        return false;
    if (bWatchingAwakening) return AwakeningMob.Get() == _AwakeningMob;

    AwakeningMob = _AwakeningMob;
    AwakeningHitCount = 0;
    AwakeningParryCount = 0;
    bWatchingAwakening = true;
    return true;
}

// 종료와 중단은 자신이 예약한 알림과 보호 상태만 정리한다.
void ALMPlayerCharacter::StopAwakeningWatch()
{
    bWatchingAwakening = false;
    bAwakeningStarted = false;
    bAwakeningPending = false;
    AwakeningHitCount = 0;
    AwakeningParryCount = 0;
    AwakeningMob.Reset();
    if (UWorld* PlayerWorld = GetWorld())
        PlayerWorld->GetTimerManager().ClearTimer(AwakeningTimer);
    AwakeningTimer.Invalidate();
}

// 공격 입력이나 다른 적의 피해가 아니라 현재 전투의 지정 엘리트 적중만 누적한다.
void ALMPlayerCharacter::RecordAwakeningHit(ALMBaseCharacter* Enemy)
{
    if (!bWatchingAwakening || !IsValid(Enemy) || AwakeningMob.Get() != Enemy || !IsAliveForCombat() || !Enemy->IsAliveForCombat())
        return;
    if (++AwakeningHitCount < 4) return;

    // 적의 피해 처리 도중에도 플레이어 보호는 즉시 켜고 BP 실행은 다음 틱으로 미룬다.
    StartAwakening();
    FinishCombatDamage();
}

// 패링 성공 수신 시점에 세므로 피격 애니메이션 유무와 관계없이 두 번을 인정한다.
void ALMPlayerCharacter::RecordAwakeningParry(ALMBaseCharacter* Enemy)
{
    if (!bWatchingAwakening || !IsValid(Enemy) || AwakeningMob.Get() != Enemy || !IsAliveForCombat() || !Enemy->IsAliveForCombat())
        return;
    if (++AwakeningParryCount < 2) return;

    StartAwakening();
    FinishCombatDamage();
}

// 같은 프레임에 여러 조건이 충족되어도 하나의 각성만 예약한다.
void ALMPlayerCharacter::StartAwakening()
{
    if (!bWatchingAwakening) return;
    bWatchingAwakening = false;
    bAwakeningStarted = true;
    bAwakeningPending = true;
}

// 지정 타격의 예상 HP를 먼저 판정해 사망 알림보다 앞서 보호를 확정한다.
float ALMPlayerCharacter::ChangeIncomingDamage(const FGameplayEffectSpec& DamageSpec, float RequestedDamage, float OldHealth, float MaximumHealth, bool& bAllowCritical)
{
    // 예약 직후 같은 프레임에 들어온 다른 공격도 HP를 깎지 못하게 한다.
    if (bAwakeningStarted) return 0.0f;
    if (!bWatchingAwakening) return RequestedDamage;
    ALMFieldMonsterCharacter* WatchedMob = AwakeningMob.Get();
    if (!IsValid(WatchedMob) || WatchedMob->IsActorBeingDestroyed())
    {
        StopAwakeningWatch();
        return RequestedDamage;
    }

    // 낮은 HP로 진입한 경우도 다음 유효피격에서 인정하며 단순 수치 변화는 사용하지 않는다.
    const float ExpectedHealth = FMath::Clamp(OldHealth - RequestedDamage, 0.0f, MaximumHealth);
    if (DamageSpec.GetContext().GetEffectCauser() != WatchedMob || OldHealth <= 0.0f || ExpectedHealth >= OldHealth || static_cast<int64>(ExpectedHealth) * 100 > static_cast<int64>(MaximumHealth) * 30)
        return RequestedDamage;

    StartAwakening();
    // 이미 1 미만인 체력을 회복시키지 않으면서 이번 치명 타격을 막는다.
    const float SavedHealth = FMath::Max(ExpectedHealth, FMath::Min(OldHealth, 1.0f));
    return OldHealth - SavedHealth;
}

// 속성 계산이 끝난 뒤에만 다음 틱 연출 알림을 등록한다.
void ALMPlayerCharacter::FinishCombatDamage()
{
    if (!bAwakeningPending) return;
    bAwakeningPending = false;
    if (UWorld* PlayerWorld = GetWorld())
        AwakeningTimer = PlayerWorld->GetTimerManager().SetTimerForNextTick(this, &ALMPlayerCharacter::SendAwakeningStarted);
}

// 대상이나 소유자가 사라졌다면 연출을 시작하지 않고 감지를 정리한다.
void ALMPlayerCharacter::SendAwakeningStarted()
{
    AwakeningTimer.Invalidate();
    if (!bAwakeningStarted || IsActorBeingDestroyed()) return;
    if (!AwakeningMob.IsValid() || AwakeningMob->IsActorBeingDestroyed())
    {
        StopAwakeningWatch();
        return;
    }
    OnAwakeningStarted.Broadcast();
}
