#pragma once

#include "CoreMinimal.h"
#include "LMCharacter/LMBaseCharacter.h"
#include "Engine/TimerHandle.h"
#include "LMPlayerCharacter.generated.h"

class ULMScanComponent;
class UCameraComponent;
class USpringArmComponent;
class UInputAction;
class UAnimInstance;
class UAnimMontage;
class UMotionWarpingComponent;
class ALMFieldMonsterCharacter;
class ULMCombatAttributeSet;
class UGameplayAbility;

// 지정 엘리트의 유효피해와 HP 보호를 마친 다음 틱에 각성 연출을 요청한다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLMOnAwakeningStarted);

struct FAnimMontageInstance;
class ULMInteractorComponent;
struct FInputActionValue;

/** 자유 이동의 최종 조건. 이후 한 연결 담당이 상태·효과의 제한을 합산해 전달한다. */
USTRUCT(BlueprintType)
struct FLMFreeMovementPolicy
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    bool AllowMove = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    bool AllowLook = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    bool AllowJump = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    bool AllowRun = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    bool FaceMovement = true;

    // 외부 행동 중에는 자유 이동이 입력·속도·몸 회전을 덮어쓰지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    bool ExternalMovement = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite,
        meta = (ClampMin = "0.0"))
    float SpeedMultiplier = 1.0f;
};


/** 입력 요청을 이동 처리와 연결하고, 실제 도약·착지 결과를 애니메이션에 제공한다. */
UCLASS()
class LUMIA_API ALMPlayerCharacter : public ALMBaseCharacter
{
    GENERATED_BODY()

public:
    // 현재 엘리트 전투 한 번의 각성을 감지하며 같은 요청은 상태를 초기화하지 않는다.
    UFUNCTION(BlueprintCallable, Category = "LM|Awakening")
    bool WatchAwakening(ALMFieldMonsterCharacter* _AwakeningMob);

    // 감지와 예약 알림을 취소하고 각성 중의 추가 피해 보호를 해제한다.
    UFUNCTION(BlueprintCallable, Category = "LM|Awakening")
    void StopAwakeningWatch();

    // 실제 피해가 확정된 공격 중 지정 엘리트에 대한 유효타만 센다.
    void RecordAwakeningHit(ALMBaseCharacter* Enemy);

    // 지정 엘리트의 공격을 실제로 패링한 결과만 센다.
    void RecordAwakeningParry(ALMBaseCharacter* Enemy);

    // HP가 확정된 다음 틱에 구역 BP가 연출을 시작하도록 알린다.
    UPROPERTY(BlueprintAssignable, Category = "LM|Awakening")
    FLMOnAwakeningStarted OnAwakeningStarted;

    // 지정 엘리트의 유효피해만 각성 조건으로 사용하고 치명 피해를 먼저 막는다.
    virtual float ChangeIncomingDamage(const FGameplayEffectSpec& DamageSpec, float RequestedDamage, float OldHealth, float MaximumHealth, bool& bAllowCritical) override;

    // 실제 감소가 없는 보호도 포함해 피해 계산 이후 각성 알림을 한 번 예약한다.
    virtual void FinishCombatDamage() override;

    /** 
     * 캡슐·이동 기본값·카메라 컴포넌트를 구성한다. 
     * 기본 이동 컴포넌트를 평타 접근을 지원하는 클래스로 구성한다.
     */
    ALMPlayerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

    // 캐릭터의 현재 이동 정책에서 시점 조작을 허용하는지 반환한다.
    bool IsLookAllowed() const
    {
        return MovementPolicy.AllowLook;
    }
    
    // 점프와 카메라 줌을 갱신하고 연속 하강 시간과 월드 높이를 검사한다.
    virtual void Tick(float DeltaSeconds) override;

    // 맵의 Kill Z를 통과한 플레이어도 기존 사망 연출과 부활을 거치게 한다.
    virtual void FellOutOfWorld(const UDamageType& DamageType) override;

    /** 기본 이동 정책을 저장하고 현재 GAS 상태의 제한을 함께 반영한다. */
    UFUNCTION(BlueprintCallable, Category = "LM|Movement")
    void ApplyFreeMovementPolicy(const FLMFreeMovementPolicy& NewPolicy);

    /** 예약·미처리 점프 명령을 취소한다. 이미 발생한 공중 속도는 제거하지 않는다. */
    UFUNCTION(BlueprintCallable, Category = "LM|Movement")
    void CancelPendingJump();

    /** 피벗이 이동을 제어 중인지 반환한다. 종료 블렌드가 시작되면 해제한다. */
    bool IsPivoting() const
    {
        return PivotInstanceID != INDEX_NONE;
    }

    /** 피벗의 정지 · 기립 구간을 재생 중인지 반환한다. */
    bool IsPivotRecovering() const;

    /** 점프 · 피격 · 외부 행동으로 피벗을 중단한다. */
    UFUNCTION(BlueprintCallable, Category="LM|Movement|Pivot")
    void CancelPivot();

    /** 현재 제한을 통과한 유효한 이동 입력이 있는지 반환한다. */
    bool HasMoveInput() const;

    /** 토글로 켠 달리기 상태가 유지되고 현재 이동·달리기가 허용되는지 반환한다. */
    bool IsRunRequestedAndAllowed() const;

    /** 대시·연출 등 외부 행동이 이동을 맡고 있지 않은지 반환한다. */
    bool UsesFreeMovement() const
    {
        return !MovementPolicy.ExternalMovement;
    }

    /** 속도 보정 전의 걷기 기준값을 반환한다. */
    float GetWalkSpeed() const
    {
        return WalkSpeed;
    }

    /** 속도 보정 전의 달리기 기준값을 반환한다. */
    float GetRunSpeed() const
    {
        return RunSpeed;
    }

    /** 실제 도약 발생 번호를 반환해 AnimInstance가 사건을 한 번만 처리하게 한다. */
    uint32 GetJumpSerial() const
    {
        return JumpSerial;
    }

    /** 실제 착지 발생 번호를 반환해 AnimInstance가 사건을 한 번만 처리하게 한다. */
    uint32 GetLandingSerial() const
    {
        return LandingSerial;
    }

    /** 실제 이륙 순간의 수평 속도(cm/s)를 반환한다. */
    float GetTakeoffSpeed() const
    {
        return TakeoffSpeed;
    }

    /** 접지 직전 아래 방향 속도의 크기(cm/s)를 반환한다. */
    float GetLandingImpactSpeed() const
    {
        return LandingImpactSpeed;
    }

    /** 착지 순간 이동을 계속하려는 입력이 있었는지 반환한다. */
    bool WasMovingAtLanding() const
    {
        return bMovingAtLanding;
    }

    /** 접지 당시 자유 이동이었는지 반환해 특수 행동의 착지를 구분한다. */
    bool WasFreeMovementAtLanding() const
    {
        return bFreeMovementAtLanding;
    }

    /** 현재 공중 상태가 기본 점프 성공에서 시작되었는지 반환한다. */
    bool IsCurrentFallFromJump() const
    {
        return bCurrentFallFromJump;
    }

    /** 마지막 접지의 월드 시간(초)을 반환한다. */
    double GetLastLandingTime() const
    {
        return LastLandingTime;
    }

    /** 지상에서 유효한 점프 준비가 진행 중인지 반환한다. */
    bool IsPreparingJump() const;

    /** 준비부터 이륙 이후까지 연속된 점프 포즈 경과 시간(초)을 반환한다. */
    float GetJumpAnimationElapsed() const;
    
    /** Controller가 캐릭터를 조종하기 시작하면 ASC를 연결한다. */
    virtual void PossessedBy(AController* NewController) override;
	
    /** 입력 취소 시 유예없이 이동 · 달리기 · 피벗을 정리한다. */
    void CancelMoveInput();
protected:
    // 공격이 패링되면 무기 판정을 닫고 피해 없이 피격 모션만 재생한다.
    virtual void ReceiveParryReaction(ALMBaseCharacter* Parrier) override;

    // 패링당한 공격에 사용할 피격 몽타주다.
    UPROPERTY(EditDefaultsOnly, Category = "LM|Damage")
    TObjectPtr<UAnimMontage> ParriedHitMontage;

    // 기존 AbilitySet에서 부여한 피격 능력을 실제 피해 때만 실행한다.
    UPROPERTY(EditDefaultsOnly, Category = "LM|Damage")
    TSubclassOf<UGameplayAbility> HitReactAbility;

    // 공격 취소가 끝난 다음 틱에 BP가 사망 모션과 재도전 연출을 시작한다.
    UFUNCTION(BlueprintImplementableEvent, Category = "LM|Damage")
    void OnPlayerDeathStarted();

    /** BP 설정을 검증하고 초기 이동 속도와 카메라 거리를 반영한다. */
    virtual void BeginPlay() override;

    /** 캐릭터 종료 시 남은 피벗과 입력 상태를 정리한다. */
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    /** Base의 ActorInfo 연결이 끝난 뒤 PlayerState의 기본 능력 부여를 요청한다. */
    virtual void OnAbilitySystemReady() override;

    /** 공통 GAS 상태 알림을 플레이어 전용 이동 정책에 반영한다. */
    virtual void OnAbilitySystemTagsChanged() override;

    /** Enhanced Input 액션을 이동·시점·점프·달리기·줌 함수에 연결한다. */
    virtual void SetupPlayerInputComponent(
        UInputComponent* PlayerInputComponent) override;

    /** 현재 행동 제한과 엔진의 기본 점프 가능 조건을 함께 검사한다. */
    virtual bool CanJumpInternal_Implementation() const override;

    /** 엔진의 점프 처리 후 성공하지 못한 1회 명령을 정리한다. */
    virtual void CheckJumpInput(float DeltaTime) override;

    /** 실제 도약 성공 시 속도·시간·발생 번호를 기록한다. */
    virtual void OnJumped_Implementation() override;

    /** 접지 직전 속도와 이동 상태를 기록한다. 몽타주는 강제 재생하지 않는다. */
    virtual void Landed(const FHitResult& Hit) override;

    /** 지상·공중 전환에 맞춰 속도 기준과 점프 예약을 갱신한다. */
    virtual void OnMovementModeChanged(
        EMovementMode PreviousMode,
        uint8 PreviousCustomMode = 0) override;

    /** 로컬 조종이 준비된 뒤 스캔과 후처리 객체를 연결한다. */
    virtual void Restart() override;

    /** 조종 해제 시 이동·달리기 의도와 점프 예약을 비운다. */
    virtual void UnPossessed() override;

    /** 준비된 점프를 한 번 요청한다. 이후 GAS 승인 경로로 교체할 지점이다. */
    virtual bool ExecutePreparedJump();

private:
    // 추락한 플레이어의 체력을 소진하고 치명 피해와 같은 사망 처리를 시작한다.
    void StartFallDeath();

    // 착지 없이 연속으로 하강할 수 있는 시간(초).
    UPROPERTY(EditDefaultsOnly, Category = "LM|Movement|Fall", meta = (ClampMin = "0.1", Units = "s"))
    float MaxFallSeconds = 3.0f;

    // 플레이어 캡슐 중심이 이 월드 Z 좌표(cm) 이하로 내려가면 사망한다.
    UPROPERTY(EditDefaultsOnly, Category = "LM|Movement|Fall", meta = (Units = "cm"))
    float FallDeathZ = -3000.0f;

    double FallSeconds = 0.0;

    // 확정된 피해만 받아 치명 피해를 일반 피격보다 먼저 처리한다.
    void HandlePlayerDamage(float ActualDamage, bool bHealthDepleted);

    // 피해 계산과 능력 목록 잠금이 끝난 뒤 기존 행동을 취소하고 반응을 재생한다.
    void SendDamageReaction();

    // 이전 몸체의 구독과 소유한 사망 태그만 제거해 새 몸체에 남기지 않는다.
    void ClearDamageReaction();

    TWeakObjectPtr<ULMCombatAttributeSet> DamageAttributes;
    FDelegateHandle PlayerDamageHandle;
    FTimerHandle DamageReactionTimer;
    bool bPlayerDeathStarted = false;

    // 유효한 감지 소유자가 남아 있을 때 예약된 각성 알림을 한 번 전달한다.
    void SendAwakeningStarted();

    // 세 시작 조건이 같은 보호·예약 상태를 한 번만 확정하도록 모은다.
    void StartAwakening();

    TWeakObjectPtr<ALMFieldMonsterCharacter> AwakeningMob;
    FTimerHandle AwakeningTimer;
    int32 AwakeningHitCount = 0;
    int32 AwakeningParryCount = 0;
    bool bWatchingAwakening = false;
    bool bAwakeningStarted = false;
    bool bAwakeningPending = false;

    /** 입력 크기를 제한하고 카메라의 수평 축으로 이동을 요청한다. */
    void Move(const FInputActionValue& Value);

    /** 이동 입력이 허용된 상황에서 현재 행동의 회복 취소를 요청한다. */
    void RequestRecoveryCancel();

    /** 이동키 해제·취소 시 이동축을 비우고 달리기 토글을 해제한다. */
    void ClearMoveInput();

    /** 허용된 마우스 입력을 카메라의 컨트롤러 회전에 반영한다. */
    void Look(const FInputActionValue& Value);

    /** 현재 로컬 플레이어가 게임 카메라의 줌을 조작할 수 있는지 검사한다. */
    bool CanUseCameraZoom() const;

    /** 휠 입력을 목표 거리에 누적하고 최소·최대 거리를 제한한다. */
    void ZoomCamera(const FInputActionValue& Value);

    /** 카메라 암 길이를 목표 거리까지 부드럽게 변경한다. */
    void UpdateCameraZoom(float DeltaSeconds);

    /** 지상 준비 또는 착지 직전 버퍼에 사용할 점프 요청을 기록한다. */
    void RequestJump();

    /** 정상 버튼 해제를 처리하되 짧게 누른 1회 요청은 보존한다. */
    void ReleaseJumpInput();

    /** Shift를 누를 때마다 달리기를 켜거나 끄고 이동 설정을 갱신한다. */
    void StartSprint();

    /** 달리기 토글을 해제하되 이륙 당시 공중 속도 기준은 유지한다. */
    void StopSprint();

    /** 현재 자유 이동 상태에서 기본 점프 요청이 허용되는지 검사한다. */
    bool CanUseBasicJump() const;

    /** 준비 완료·유효 시간·허용 조건을 확인해 점프 명령을 한 번 발행한다. */
    void TryBufferedJump();
    
	// BP에서 만든 콜리전을 이 컴포넌트의 SetInteractionCollision으로 연결한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Interaction", meta=(AllowPrivateAccess="true"))
	TObjectPtr<ULMInteractorComponent> InteractorComponent;
    
    //ScanComponent 연결
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LM|Scan", meta=(AllowPrivateAccess="true"))
    TObjectPtr<ULMScanComponent> ScanComponent;
    

	/** 카메라 거리와 카메라의 벽 충돌을 처리한다. */
	UPROPERTY(
		VisibleAnywhere,
		BlueprintReadOnly,
		Category = "Camera",
		meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> CameraBoom;

    /** 현재 조건과 속도 배율을 합쳐 자유 이동의 회전·최고 속도를 적용한다. */
    void RefreshMovementSettings();

    /** 공중 진입 속도를 기록하여 공중 Shift 변경과 분리한다. */
    void CaptureAirSpeed();

    /** 현재 캐릭터가 지상 피벗을 사용할 수 있는지 검사한다. */
    bool CanUsePivot() const;

    /** 현재 방향키를 카메라 기준의 수평 이동 방향으로 변환한다. */
    FVector GetMoveDirection() const;

    /** 실제 이동과 반대되는 입력이면 피벗을 시작한다. */
    bool TryStartPivot(const FVector& DesireDirection);

    /** 피벗의 유지 조건과 달리기  입력 유예를 갱신한다. */
    void UpdatePivot();

    /** 회전 후 가속 모션을 이어 재생하고, 입력 변경 또는 Run 끝에서 이동을 재개한다. */
    void UpdatePivotExit();

    /** 현재 피벗만 블렌드 아웃하고 일반 이동에 제어를 돌려준다. */
    void BlendOutPivot(float BlendSeconds);

    /** 피벗이 사용한 상태와 회전 목표를 정리한다. */
    void FinishPivot();

    /** 루트 모션이 해제되는 시점에 이동 잠금도 해제한다. */
    void OnPivotBlendingOut(UAnimMontage* Montage, bool bInterrupted, int32 FinishedInstanceID);

    /** 종료된 재생 인스턴스가 현재 피벗이면 정리한다. */
    void OnPivotEnded(UAnimMontage* Montage, bool bInterrupted, int32 FinishedInstanceID);

    /** 종료 블렌드 중인 인스턴스까지 포함해 현재 피벗을 찾는다. */
    FAnimMontageInstance* GetPivotInstance() const;

 

    /** 실제 이동의 기준 속도(cm/s). 최종 속도에는 SpeedMultiplier를 적용한다. */
    UPROPERTY(EditDefaultsOnly, Category = "LM|Movement", meta = (ClampMin = "1.0"))
    float WalkSpeed = 330.0f;

    UPROPERTY(EditDefaultsOnly, Category = "LM|Movement", meta = (ClampMin = "2.0"))
    float RunSpeed = 500.0f;

    // 제자리·걷기 점프의 지상 준비 시간(초). 이동 중 달리기 점프는 즉시 요청한다.
    UPROPERTY(EditDefaultsOnly, Category = "LM|Jump", meta = (ClampMin = "0.0", ClampMax = "0.1"))
    float JumpPreparationSeconds = 0.05f;

    // 착지 직전 누른 점프 입력을 보관하는 시간(초).
    UPROPERTY(EditDefaultsOnly, Category = "LM|Jump", meta = (ClampMin = "0.0", ClampMax = "0.3"))
    float JumpBufferSeconds = 0.12f;

    // 현재 적용 중인 최종 조건. 지금은 기본값으로 동작한다.
    UPROPERTY(Transient, VisibleInstanceOnly, Category = "LM|Movement")
    FLMFreeMovementPolicy MovementPolicy;


    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera",
        meta = (AllowPrivateAccess = "true"))
    TObjectPtr<UCameraComponent> FollowCamera;

    // 플레이어가 선택할 수 있는 카메라 암 길이의 범위(cm).
    UPROPERTY(EditDefaultsOnly, Category = "LM|Camera|Zoom",
        meta = (ClampMin = "1.0", Units = "cm"))
    float MinZoomDistance = 220.0f;

    UPROPERTY(EditDefaultsOnly, Category = "LM|Camera|Zoom",
        meta = (ClampMin = "1.0", Units = "cm"))
    float MaxZoomDistance = 500.0f;

    // 휠 입력 1단위에 변경할 거리(cm).
    UPROPERTY(EditDefaultsOnly, Category = "LM|Camera|Zoom",
        meta = (ClampMin = "1.0", Units = "cm"))
    float ZoomStep = 35.0f;

    // 값이 클수록 목표 거리에 빠르게 도달한다.
    UPROPERTY(EditDefaultsOnly, Category = "LM|Camera|Zoom",
        meta = (ClampMin = "0.1"))
    float ZoomInterpSpeed = 10.0f;

    // 벽 충돌로 카메라가 당겨져도 플레이어가 선택한 거리는 보존한다.
    UPROPERTY(Transient, VisibleInstanceOnly, Category = "LM|Camera|Zoom")
    float TargetZoomDistance = 350.0f;

    // 캐릭터 BP의 Class Defaults에서 입력 에셋을 지정한다.
    UPROPERTY(EditDefaultsOnly, Category = "LM|Input")
    TObjectPtr<UInputAction> MoveAction;

    UPROPERTY(EditDefaultsOnly, Category = "LM|Input")
    TObjectPtr<UInputAction> LookAction;

    UPROPERTY(EditDefaultsOnly, Category = "LM|Input")
    TObjectPtr<UInputAction> JumpAction;

    UPROPERTY(EditDefaultsOnly, Category = "LM|Input")
    TObjectPtr<UInputAction> SprintAction;

    UPROPERTY(EditDefaultsOnly, Category = "LM|Input")
    TObjectPtr<UInputAction> CameraZoomAction;
    
    // 피벗 중 루트 모션을 목표 방향에 맞춰 보정하는 컴포넌트.
    UPROPERTY(VisibleAnywhere, Category = "LM|Movement|Pivot")
    TObjectPtr<UMotionWarpingComponent> PivotMotionWarping;

    // 피벗 동작에 사용할 애니메이션 몽타주.
    UPROPERTY(EditDefaultsOnly, Category = "LM|Movement|Pivot")
    TObjectPtr<UAnimMontage> PivotMontage;

    // 피벗을 시작하기 위한 최소 방향 차이. 단위는 도(degree).
    UPROPERTY(EditDefaultsOnly, Category = "LM|Movement|Pivot",
        meta = (ClampMin = "90.0", ClampMax = "180.0"))
    float PivotMinimumAngle = 150.0f;

    // 피벗 애니메이션의 기준 이동 속도. 단위는 cm/s.
    UPROPERTY(EditDefaultsOnly, Category = "LM|Movement|Pivot",
        meta = (ClampMin = "1.0"))
    float PivotAnimationReferenceSpeed = 650.0f;

    // 방향키를 교체할 때의 짧은 입력 공백을 정지 요청과 구분한다.
    UPROPERTY(EditDefaultsOnly, Category = "LM|Movement|Pivot",
        meta = (ClampMin = "0.0", ClampMax = "0.2", Units = "s"))
    float PivotInputReleaseGrace = 0.08f;

    // 방향 변경·입력 해제·일반 취소 시 포즈를 섞는 시간.
    UPROPERTY(EditDefaultsOnly, Category = "LM|Movement|Pivot",
        meta = (ClampMin = "0.0", ClampMax = "0.3", Units = "s"))
    float PivotBlendOutSeconds = 0.12f;

    // Run의 마지막 구간을 일반 달리기와 겹쳐 재생하는 시간.
    UPROPERTY(EditDefaultsOnly, Category = "LM|Movement|Pivot",
        meta = (ClampMin = "0.05", ClampMax = "0.3", Units = "s"))
    float PivotRunBlendOutSeconds = 0.18f;

    // 원시 입력과 실행 중인 점프 요청을 구분한다. 실제 허용 여부는 별도로 검사한다.
    FVector2D MoveAxis = FVector2D::ZeroVector;

    // 피벗 몽타주를 재생하는 애니메이션 인스턴스의 약한 참조.
    TWeakObjectPtr<UAnimInstance> PivotAnimInstance;

    // 현재 추적하는 피벗 몽타주 인스턴스 ID. INDEX_NONE이면 추적 대상 없음.
    int32 PivotInstanceID = INDEX_NONE;

    // 달리기 해제 처리의 마감 시각. -1.0은 미설정 상태.
    double RunReleaseDeadline = -1.0;

    // Shift 해제·점프·착지에는 유지하고, 이동 입력을 놓으면 해제하는 달리기 상태다.
    bool bWantsToRun = false;
    bool bJumpPending = false;
    bool bJumpIssued = false;
    bool bJumpBeganGrounded = false;
    bool bCurrentFallFromJump = false;
    bool bMovingAtLanding = false;
    bool bFreeMovementAtLanding = true;

    // 월드 시간과 사건 기록. AnimInstance가 실제 도약·착지를 기준으로 포즈를 선택한다.
    double JumpRequestedAt = -1.0;
    double JumpReadyAt = -1.0;
    double JumpExpiresAt = -1.0;
    double LastJumpTime = -1.0;
    double LastLandingTime = -1.0;

    float PreparationElapsed = 0.0f;
    float AirBaseSpeed = 140.0f;
    float TakeoffSpeed = 0.0f;
    float LandingImpactSpeed = 0.0f;

    uint32 JumpSerial = 0;
    uint32 LandingSerial = 0;
    
    /** 기본 이동 정책에 현재 GAS 상태의 제한을 합산한다. */
    void RefreshMovementPolicyFromAbilities();

    /** 합산된 최종 정책을 적용하고 허용되지 않는 이동 요청을 정리한다. */
    void ApplyResolvedMovementPolicy(const FLMFreeMovementPolicy& NewPolicy);

    /** GAS 제한을 합산하기 전의 기본 이동 정책. */
    FLMFreeMovementPolicy BaseMovementPolicy;
};
