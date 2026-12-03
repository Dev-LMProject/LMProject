#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetManagerTypes.h"
#include "GameFramework/PlayerController.h"
#include "GameplayTagContainer.h"
#include "InputCoreTypes.h"
#include "LMAbilitySystem/LMAbilitySystemComponent.h"
#include "LMPlayerController.generated.h"

class ULMQTEComponent;
class ULMCombatEffectData;
class ULMAttackData;
struct FStreamableHandle;
struct FLMBossCombatFeedback;
struct FGameplayCueParameters;
struct FLMDamageResult;
class UUserWidget;
class ULMInputConfig;
class ULMScanComponent;
class UInputAction;
class UInputMappingContext;
class ULMInteractionHUDWidget;
class ULMUserHUDWidget;
class ULMHackingComponent;
class ULMHackingWidget;
class ULMInteractionComponent;
class ULMLoreData;
class ULMLoreInventoryWidget;
class ULMAbilitySystemComponent;
class UGameplayAbility;
class UCameraShakeBase;
class ULMCubePanel;

class ACameraActor;
class ALMCubeRoomPuzzle;
class ALMPlayerCharacter;
class ALMBaseCharacter;
class ALMFieldMonsterCharacter;
class USoundBase;

// 매 프레임 카메라 계산이 끝났다는 사실을 C++ Task에 알린다.
DECLARE_MULTICAST_DELEGATE(FLMFocusFrameDelegate);

// 회복을 막는 QTE·시네마틱 입력 상태가 바뀌었음을 알린다.
DECLARE_MULTICAST_DELEGATE(FLMRegenStateChanged);

// 선택 대상이 A에서 B 또는 nullptr로 바뀌었을 때 새 대상을 전달한다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLMFocusChangedDelegate, AActor*, FocusTarget);

// 로컬 플레이어의 입력 환경과 카메라 매니저를 연결한다.
UCLASS()
class LUMIA_API ALMPlayerController : public APlayerController
{
	GENERATED_BODY()
	
public:
	// 전투 출처별로 등록하여 겹친 방 하나가 끝나도 남은 전투를 보존한다.
	UFUNCTION(BlueprintCallable, Category = "LM|Combat")
	void SetCombatActive(AActor* Source, bool bActive);

	// 연출·QTE·일시정지에서는 자동 회복하지 않는다.
	bool CanRegainHealth() const;

	using APlayerController::SetCinematicMode;

	// 엔진이 시네마틱 상태를 확정한 뒤 호출하는 입력 훅에서 회복 감시에 알린다.
	virtual void SetCinematicMode(bool bInCinematicMode, bool bAffectsMovement, bool bAffectsTurning) override;

	FLMRegenStateChanged OnRegenStateChanged;

	// 확정된 실제 피해에 맞춰 일반 또는 치명타 효과 한 개를 재생한다.
	void PlayHitEffect(const FLMDamageResult& Result);

	// 실제 사망 Cue의 위치에서 공용 DA의 폭발을 재생하며 QTE 결정타도 허용한다.
	void PlayDeathEffect(const FGameplayCueParameters& Parameters);

	// 실제로 지상에서 움직이는 몬스터의 발 착지 소리만 재생한다.
	void PlayMonsterStep(ALMFieldMonsterCharacter* StepMonster, bool bRightFoot);

	// 로컬 회피의 한 실행만 전역 시간 배율을 잠시 소유한다.
	bool BeginDodgeSlow(UGameplayAbility* _DodgeSlowOwner, int32 _DodgeSlowMontageID, float SlowRate, float SlowSeconds);

	// 같은 회피 실행의 종료만 현재 슬로를 해제한다.
	void EndDodgeSlow(const UGameplayAbility* _DodgeSlowOwner, int32 _DodgeSlowMontageID);

	// 메뉴·장면 전환 전에 이 컨트롤러가 시작한 슬로와 타격 셰이크만 정리한다.
	void ClearCombatFeedback();

	// 실제 패링 결과만 받아 짧은 전체 히트스톱과 해당 적의 슬로를 예약한다.
	void BeginParryFeedback(ALMBaseCharacter* Enemy);

	// 패링 Cue의 소리와 카메라를 재생하며 전투 상태를 변경하지 않는다.
	void PlayParryCue(const FGameplayCueParameters& Parameters);

	// Cue가 지정한 시점에 공격 소켓에서 이펙트나 소리 한 가지만 재생한다.
	void PlayAttackFeedback(const ULMAttackData& HitData, const FLMBossCombatFeedback* Feedback, const FGameplayCueParameters& Parameters);
	// 플레이어 카메라 매니저 클래스를 지정한다.
	ALMPlayerController();

	// 리듬 QTE에서 실제로 눌린 키와 마우스 버튼을 이동·공격 입력보다 먼저 판정한다.
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

	// 모든 장면이 같은 QTE 판정과 입력을 사용하도록 반환한다.
	UFUNCTION(BlueprintPure, Category = "LM|QTE")
	ULMQTEComponent* GetQTEComponent() const;

	// 실제 입력 매핑에 연결된 키 이름을 안내에 사용한다.
	UFUNCTION(BlueprintPure, Category = "LM|QTE")
	FText GetQTEInputText(FGameplayTag InputTag) const;

	// 현재 입력 설정에서 한 행동에 연결된 키를 표시 순서대로 반환한다.
	TArray<FKey> GetQTEInputKeys(FGameplayTag InputTag) const;

	// 다른 조작 화면과 충돌 없이 QTE를 시작할 수 있는지 확인한다.
	bool CanStartQTE() const;

	// 이 요청이 사용할 이동·시점 잠금과 드래그 입력을 확보한다.
	bool BeginQTEInput(bool bDrag, UUserWidget* Widget);

	// QTE가 확보했던 입력 상태만 복원한다.
	void EndQTEInput();
	
	/** UI 전환 등으로 중단된 능력 입력을 취소한다. */
	UFUNCTION(BlueprintCallable, Category="LM|Input")
	void CancelAbilityInput();
	
	/** 포커스 상실 등으로 키 상태가 초기화 되기 전에 능력 입력을 취소한다. */
	virtual void FlushPressedKeys() override;

	/** 상호작용 HUD의 선택 액터를 반환한다. HUD가 없거나 선택이 무효하면 nullptr. */
	AActor* GetSelectedInteractionActor() const;

	// 요청한 해킹 세션의 화면이 이 컨트롤러의 뷰포트에 등록되어 있는지 확인한다.
	bool IsHackingSessionActive(const ULMHackingComponent* InSession) const;
	
	// 닫기를 요청한 위젯이 지정한 세션의 현재 화면인지 확인한다.
	// 정리가 필요한 상황에서도 사용할 수 있도록 뷰포트 등록 여부는 요구하지 않는다.
	bool IsHackingWidgetSource(const ULMHackingComponent* InSession, const ULMHackingWidget* SourceWidget) const;
	
	// 지정한 해킹 컴포넌트의 화면을 생성하고 등록한다.
	// true는 화면 등록 성공이며, 해킹 성공을 의미하지 않는다.
	bool OpenHackingWidget(ULMHackingComponent* InSession);
	
	// 요청한 컴포넌트가 현재 화면의 세션일 때만 닫는다.
	// 생성 도중 호출되면 취소를 표시하고, 생성 함수에서 제거한다.
	void CloseHackingWidget(ULMHackingComponent* InSession);

	// 상호작용 대상의 로어 창을 열고 게임 입력과 월드를 일시정지한다.
	bool OpenLoreWidget(ULMInteractionComponent* LoreInteraction, ULMLoreData* LoreData);

	// 획득할 카드를 인벤토리에서 바로 열고 화면 준비가 성공하면 보관한다.
	bool CollectLoreCard(ULMLoreData* LoreData);

	// 현재 필드 상세 창이나 인벤토리에서 보낸 닫기 요청만 처리한다.
	void CloseLoreWidget(UUserWidget* SourceWidget, bool bClosedByPlayer = false);

	// 종료된 상호작용 대상이 소유한 로어 창만 닫는다.
	void CloseLoreFor(ULMInteractionComponent* LoreInteraction);
	
	// 카메라를 먼저 계산하고 Task 검색을 실행한 뒤 HUD 표식 위치를 갱신한다.
	virtual void UpdateCameraManager(float DeltaSeconds) override;

	// 일시정지 성공 시 다음 카메라 갱신을 기다리지 않고 표식을 숨긴다.
	virtual bool SetPause(bool bPause, FCanUnpause CanUnpauseDelegate = FCanUnpause()) override;

	// 카메라 갱신과 특수 타 시작 요청을 기존 오토포커스 Task에 전달한다.
	FLMFocusFrameDelegate OnFocusFrame;

	// Blueprint에서도 선택 대상 변경을 받을 수 있게 노출한다.
	UPROPERTY(BlueprintAssignable, Category = "LM|Focus")
	FLMFocusChangedDelegate OnFocusChanged;

	// 선택 Actor가 아직 존재하면 반환하고 파괴됐으면 nullptr을 반환한다.
	UFUNCTION(BlueprintPure, Category = "LM|Focus")
	AActor* GetFocusTarget() const;

	// 내부 약한 참조 배열에서 아직 유효한 Actor만 복사해 반환한다.
	UFUNCTION(BlueprintPure, Category = "LM|Focus")
	TArray<AActor*> GetFocusCandidates() const;

	// 현재 선택을 사용자가 수동으로 고정했는지 반환한다.
	UFUNCTION(BlueprintPure, Category = "LM|Focus")
	bool IsLockOn() const;

	// 휠 버튼을 누르면 기존 오토포커싱의 수동 고정을 켜거나 해제한다.
	void ToggleLockOn();

	// 검색을 다시 실행하지 않고 수동 고정 상태만 해제한다.
	void StopLockOn();

	// 휠을 락온 전환 또는 상호작용 선택에 사용했으면 true를 반환한다.
	bool HandleMouseWheel(float WheelInput);

	// 현재 감지 후보 또는 유지 중인 수동 락온 대상 중 살아 있는 적만 허용한다.
	bool CanLockTarget(AActor* Target) const;

	// 해킹·일시정지·연출 중인지 검사해 지금 검색할 수 있는지 반환한다.
	bool CanUpdateFocus() const;

	// 화면 안 후보를 교체하고 검색에서 유지가 허용된 기존 수동 락온도 현재 선택으로 저장한다.
	void SetFocusResult(const TArray<TWeakObjectPtr<AActor>>& _FocusCandidates, AActor* _FocusTarget);

	// 후보 배열을 비우고 선택을 nullptr로 만든 뒤 HUD 표식을 숨긴다.
	void ClearFocus();
	
	// 공격 GA가 이번 타에서 사용할 대상을 등록한다. 대상이 없어도 이번 타가 진행 중이라는 사실은 보관한다.
	void BeginAttackFocus(UGameplayAbility* _AttackFocusOwner, AActor* _AttackFocusTarget);
	
	// 요청한 공격 GA가 보관한 대상만 해제한다. 다른 공격의 상태는 지우지 않는다.
	void EndAttackFocus(const UGameplayAbility* _AttackFocusOwner);

	// 현재 플레이어가 수행 중인 공격 GA가 포커스 대상을 사용 중인지 확인한다.
	bool IsAttackFocusActive() const;

	// 특수 모드의 공격이 소유한 포커스만 대상 상실 뒤 새 적을 선택할 수 있다.
	bool CanChangeAttackTarget() const;

	// 이번 타의 대상이 여전히 공격·포커스 대상으로 유효할 때만 반환한다.
	AActor* GetAttackFocusTarget() const;
	
	// 월드를 멈추지 않고 큐브 화면과 카메라로 전환한다.
	bool OpenCubePuzzle(ALMCubeRoomPuzzle* Puzzle, ACameraActor* Camera);

	// 현재 퍼즐이 요청한 화면만 닫는다.
	void CloseCubePuzzle(ALMCubeRoomPuzzle* Puzzle);

	// 이 퍼즐의 조작 화면이 등록돼 있는지 확인한다.
	bool IsCubePuzzleActive(const ALMCubeRoomPuzzle* Puzzle) const;

	// 같은 퍼즐의 위젯에만 최신 상태를 전달한다.
	void RefreshCubePanel(ALMCubeRoomPuzzle* Puzzle);

protected:
	// 모든 해킹 화면에서 공유할 선택 음원을 첫 사용 전에 준비한다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Hacking|Sound")
	FPrimaryAssetId HackingSoundId = FPrimaryAssetId(TEXT("LMPreloadGroup"), TEXT("DA_LM_PreloadMapEnvironment"));

	// 위젯 닫기와 리스폰에는 유지하고 컨트롤러 종료 시 해제한다.
	TSharedPtr<FStreamableHandle> HackingSoundLoad;
	FPrimaryAssetId LoadedHackingSoundId;

	// 준비된 해킹 음원의 첫 청크만 요청하며 지난 입력을 뒤늦게 재생하지 않는다.
	void FinishLoadingHackingSounds();

	// 플레이 중 동기 로드를 하지 않도록 시작 시 Combat 번들을 한 번 요청한다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Effects")
	FPrimaryAssetId CombatEffectId = FPrimaryAssetId(TEXT("LMCombatEffectData"), TEXT("DA_LM_RobotCombatEffects"));

	// 비동기 로드가 끝난 공용 설정만 보관한다.
	UPROPERTY(Transient)
	TObjectPtr<ULMCombatEffectData> CombatEffects;

	// 요청 수명과 월드 종료 정리를 현재 컨트롤러가 소유한다.
	TSharedPtr<FStreamableHandle> CombatEffectLoad;
	FPrimaryAssetId LoadedCombatEffectId;
	TWeakObjectPtr<UCameraShakeBase> HitShakeInstance;
	double NextHitShakeTime = 0.0;
	bool bLastHitShakeCritical = false;

	TWeakObjectPtr<UGameplayAbility> DodgeSlowOwner;
	TWeakObjectPtr<APawn> DodgeSlowPawn;
	int32 DodgeSlowMontageID = INDEX_NONE;
	double DodgeSlowEndTime = 0.0;
	float DodgeSlowRate = 1.0f;
	float PreviousCombatTimeRate = 1.0f;
	float AppliedCombatTimeRate = 1.0f;
	bool bOwnsCombatTime = false;
	double ParryStopEndTime = 0.0;
	float ParryStopRate = 1.0f;
	TWeakObjectPtr<APawn> ParryPawn;
	TWeakObjectPtr<UCameraShakeBase> ParryShakeInstance;

	// 짧은 시간 안에 패링한 대상만 보관하며 월드 전체를 검색하지 않는다.
	struct FLMParrySlow
	{
		TWeakObjectPtr<ALMBaseCharacter> Monster;
		double StartTime = 0.0;
		double EndTime = 0.0;
		float Rate = 1.0f;
		float PreviousRate = 1.0f;
		float AppliedRate = 1.0f;
		bool bApplied = false;
	};
	TArray<FLMParrySlow> ParrySlows;

	// 회피와 패링 중 더 느린 배율 하나만 적용하고 마지막 요청 뒤 원래 시간을 복원한다.
	void UpdateCombatTime();

	// 실제 플레이 화면에서만 일시적인 패링 카메라와 속도 변경을 허용한다.
	bool CanPlayParryFeedback() const;

	// 실제 시간으로 히트스톱 뒤 개별 적 슬로를 시작하고 만료·사망을 정리한다.
	void UpdateParryFeedback();

	// 이번 요청이 바꾼 적의 배율만 되돌리고 목록에서 제거한다.
	void RemoveParrySlow(int32 Index);

	// 사망·메뉴·시네마틱에 패링의 속도와 카메라가 남지 않게 정리한다.
	void StopParryFeedback();

	// 소유 요청을 먼저 비운 뒤 자신이 적용했던 시간 배율만 되돌린다.
	void StopDodgeSlow();

	// 기존 입력 프레임에서 활성 슬로의 실제 시간과 소유자 수명만 확인한다.
	void UpdateDodgeSlow();

	// 로드 실패는 전투 계산에 영향을 주지 않고 원인만 알린다.
	void FinishLoadingCombatEffects();

	// 준비된 거리 감쇠와 음량으로 몬스터 소리를 월드 위치에서 재생한다.
	void PlayMonsterSound(USoundBase* MonsterSound, const FVector& SoundLocation, float SoundVolume);
	// UserHUD를 생성하고 화면에 등록한다.
	virtual void BeginPlay() override;

	// 상호작용 키와 기본 입력 매핑을 등록하고 게임 입력 모드를 설정한다.
	virtual void SetupInputComponent() override;
	
	// UserHUD를 화면에서 제거하고 기본 입력 매핑을 해제한다.
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 재도전으로 몸체를 떠날 때 이전 생명의 전투 상태를 정리한다.
	virtual void OnUnPossess() override;
	
	/** 이번 프레임에 수집된 능력 입력을 ASC에서 처리한다. */
	virtual void PostProcessInput(const float DeltaTime, const bool bGamePaused) override;
	
private:
	// 이 Controller가 소유한 전투 출처와 태그 한 개만 반납한다.
	void ClearPlayerCombat();

	// 전투 출처가 삭제되거나 언로드되면 자신의 등록만 해제한다.
	UFUNCTION()
	void OnCombatSourceEnded(AActor* Source, EEndPlayReason::Type EndPlayReason);

	TSet<TWeakObjectPtr<AActor>> CombatSources;
	TWeakObjectPtr<UAbilitySystemComponent> CombatTagASC;
	bool bOwnsCombatTag = false;

	UPROPERTY(VisibleAnywhere, Category = "LM|QTE")
	TObjectPtr<ULMQTEComponent> QTEComponent;

	bool bHasQTEInputState = false;
	bool bQTEChangedInputMode = false;
	bool bMouseCursorBeforeQTE = false;

	// HUD의 선택을 이전 상호작용 액터로 이동한다.
	void SelectPreviousInteractionTarget();
	// HUD의 선택을 다음 상호작용 액터로 이동한다.
	void SelectNextInteractionTarget();
	
	UPROPERTY(EditDefaultsOnly, Category="LM|UI")
	TSubclassOf<ULMUserHUDWidget> UserHUDClass;
	
	// 로컬 플레이어가 사용할 해킹 화면의 기본 클래스.
	UPROPERTY(EditDefaultsOnly, Category = "LM|UI|Hacking")
	TSubclassOf<ULMHackingWidget> HackingWidgetClass;

	// shortcut: 시작·종료 연결 전에는 두 참조가 비어 있으며, 세션 구현 시 함께 설정·해제한다.
	// 현재 해킹 화면은 컨트롤러가 보관하고 세션 종료 시 해제한다.
	UPROPERTY(Transient)
	TObjectPtr<ULMHackingWidget> ActiveHackingWidget = nullptr;

	// 화면을 요청한 해킹 컴포넌트를 식별하되 대상 액터의 수명은 유지하지 않는다.
	TWeakObjectPtr<ULMHackingComponent> ActiveHackingSession;

	// 로어 입력을 소유한 화면이다. 필드에서 열었을 때만 상호작용 대상도 기록한다.
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> ActiveLoreWidget = nullptr;
	TWeakObjectPtr<ULMInteractionComponent> ActiveLoreInteraction;

	// 디자이너에서 편집한 로어 인벤토리 클래스를 보관한다.
	UPROPERTY()
	TSubclassOf<ULMLoreInventoryWidget> LoreInventoryWidgetClass;

	// 창 생성과 정리 중 재진입 및 중복 상태 복원을 막는다.
	bool bIsChangingLoreWidget = false;
	bool bLoreCloseRequested = false;
	bool bHasLoreInputState = false;
	bool bPausedByLore = false;
	bool bMouseCursorBeforeLore = false;
	
	UPROPERTY(Transient)
	TObjectPtr<ULMUserHUDWidget> UserHUD;

	// BP 디자이너에 배치한 자식 HUD에 입력을 전달한다.
	UPROPERTY(Transient)
	TObjectPtr<ULMInteractionHUDWidget> InteractionHUD;

	// BP의 Class Defaults에서 지정할 기본 키 배치.
	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	// 별도 입력 GA 없이 기존 오토포커싱의 고정 여부를 바꿀 입력 액션.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Input")
	TObjectPtr<UInputAction> LockOnAction = nullptr;
	
	/** 현재 PlayerState가 소유한 프로젝트 ASC를 반환한다. */
	ULMAbilitySystemComponent* GetLMAbilitySystemComponent() const;
	
	/** InputConfig의 연결 목록을 읽어 공통 능력 입력 함수를 바인딩한다. */
	void BindAbilityInputs();
	
	/** 입력 시작을 해당 입력 태그와 함께 ASC에 전달한다. */
	void OnAbilityInputPressed(FGameplayTag InputTag);
	
	/** 정상적인 입력 해제를 ASC에 전달한다. */
	void OnAbilityInputReleased(FGameplayTag InputTag);
	
	/** 중단된 입력을 정상 해제와 구분하여 ASC에 전달한다. */
	void OnAbilityInputCanceled(FGameplayTag InputTag);
	
	/** 이 Controller가 사용할 능력 입력 연결 설정. */
	UPROPERTY(EditDefaultsOnly, Category = "LM|Input")
	TObjectPtr<ULMInputConfig> InputConfig = nullptr;
	
	// 생성·제거 중 발생하는 콜백에서 새 화면이 중복 생성되는 것을 막는다.
	bool bIsChangingHackingWidget = false;
	
	// 해킹 진입 중 저장한 상태를 복원해야 하는지 기록한다.
	bool bHasHackingInputState = false;

	// 해킹 진입에서 새로 일시정지를 요청했는지 기록한다.
	bool bPausedByHacking = false;

	// 해킹 진입 직전의 마우스 커서 표시 상태.
	bool bMouseCursorBeforeHacking = false;

	// 컨트롤러 종료 처리 중에는 새로운 해킹 화면을 열지 않는다.
	bool bIsEndingPlay = false;

	// 현재 해킹 화면을 정리한다. 생성 도중이면 취소만 기록한다.
	void ReleaseHackingWidget();

	// 저장한 커서 상태와 게임 입력을 복원하고, 필요한 경우 일시정지를 해제한다.
	void RestoreHackingInput();

	// 수집한 로어 목록을 기본 키로 연다.
	void OpenLoreInventory();

	// 고정 장치는 단독 본문을 열고, 나머지는 지정한 카드가 선택된 수집 목록을 연다.
	bool OpenLoreScreen(ULMInteractionComponent* LoreInteraction = nullptr, ULMLoreData* LoreData = nullptr);

	// 요청이 유효한 동안에만 화면을 등록하고 로어 입력으로 전환한다.
	bool TryOpenLoreWidget(ULMInteractionComponent* LoreInteraction, ULMLoreData* LoreData);

	// 현재 로어 창을 닫는다. 열기 도중이면 요청만 취소한다.
	void ReleaseLoreWidget();

	// 열기 실패와 정상 닫기에서 화면을 제거하고 게임 입력 상태를 복원한다.
	void ClearLoreWidget();

	// 로어 창에서 확보한 커서·입력·일시정지만 복원한다.
	void RestoreLoreInput();
	
	// 현재 프레임 검사에 통과한 Actor들만 보관한다.
	// 약한 참조이므로 대상이 삭제되면 Get()으로 유효한 Actor를 얻을 수 없게 된다.
	TArray<TWeakObjectPtr<AActor>> FocusCandidates;

	// 자동 후보에서 고르거나 사용자가 수동으로 고정한 Actor 하나다. 선택이 없으면 비어 있다.
	TWeakObjectPtr<AActor> FocusTarget;
	
	// 공격이 취소되거나 끝났을 때 어느 GA의 상태를 지워야 하는지 구분한다.
	TWeakObjectPtr<UGameplayAbility> AttackFocusOwner;
	
	// 평타는 시작 대상을 유지하고 특수 모드만 다음 대상 재선정을 허용한다.
	TWeakObjectPtr<AActor> AttackFocusTarget;

	// 수동 고정도 기존 FocusTarget을 사용하므로 별도의 선택 Actor를 만들지 않는다.
	bool bLockOn = false;

	// 일반 플레이·생존·입력 차단 여부를 함께 검사한다.
	bool CanUseFocusInput() const;

	// 0이면 화면 중앙, -1이면 현재 대상의 왼쪽, 1이면 오른쪽에서 적을 고른다.
	AActor* FindLockTarget(int32 Direction) const;

	// 최신 후보 안에서만 고정 대상을 요청한 방향으로 옮긴다.
	void SwitchLockTarget(int32 Direction);
	
	// 컨트롤러 BP 기본값에서 지정할 화면이다.
	UPROPERTY(EditDefaultsOnly, Category="LM|UI|Cube")
	TSubclassOf<ULMCubePanel> CubePanelClass;

	// 퍼즐 카메라 진입과 복귀 시간이다.
	UPROPERTY(EditDefaultsOnly, Category="LM|UI|Cube", meta=(ClampMin="0.0"))
	float CubeBlendTime = .5f;

	UPROPERTY(Transient)
	TObjectPtr<ULMCubePanel> ActiveCubePanel;

	TWeakObjectPtr<ALMCubeRoomPuzzle> ActiveCubePuzzle; // 화면을 연 퍼즐
	TWeakObjectPtr<ALMPlayerCharacter> CubeBody;       // 실제로 고정한 캐릭터
	TWeakObjectPtr<AActor> CubeOldView;               // 복귀할 시점

	bool bChangingCubeView = false; // 생성·복원 중 재진입 방지
	bool bHasCubeInput = false;     // 이 기능이 얻은 입력 잠금
	bool bCubeMovementHeld = false; // 이 기능이 이동을 정지했는지
	bool bCubeOldCursor = false;    // 진입 전 커서 표시

	// 참조를 먼저 비운 뒤 화면과 이 기능이 얻은 잠금을 정리한다.
	void ReleaseCubeView();
};
