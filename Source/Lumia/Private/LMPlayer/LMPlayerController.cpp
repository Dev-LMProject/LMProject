#include "LMPlayer/LMPlayerController.h"
#include "LMQTE/LMQTEComponent.h"
#include "InputKeyEventArgs.h"
#include "Blueprint/UserWidget.h"

#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "Components/InputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputCoreTypes.h"
#include "LMCamera/LMPlayerCameraManager.h"
#include "LMCamera/LMScreenEffectCameraModifier.h"
#include "LMCamera/LMTargetQueryLibrary.h"
#include "LMComponent/LMHackingComponent.h"
#include "LMComponent/LMInteractionComponent.h"
#include "LMUI/LMHackingWidget.h"
#include "LMUI/LMLoreData.h"
#include "LMUI/LMLoreInventoryWidget.h"
#include "LMUI/LMLoreWidget.h"
#include "LMUI/LMInteractionHUDWidget.h"
#include "LMUI/LMUserHUDWidget.h"
#include "EnhancedInputComponent.h"
#include "LMAbilitySystem/LMAbilitySystemComponent.h"
#include "LMPlayer/LMPlayerState.h"
#include "LMPlayer/LMInputConfig.h"
#include "LMPlayer/LMLoreInventorySubsystem.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/StrongObjectPtr.h"
#include "Abilities/GameplayAbility.h"
#include "LMCharacter/LMBaseCharacter.h"
#include "LMCharacter/LMBossMonsterCharacter.h"
#include "LMCharacter/LMFieldMonsterCharacter.h"
#include "LMComponent/LMTargetComponent.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "LMPuzzle/LMCubeRoomPuzzle.h"
#include "LMUI/LMCubePanel.h"
#include "LMCharacter/LMPlayerCharacter.h"
#include "Camera/CameraActor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "LMCombat/LMCombatAttributeSet.h"
#include "LMCombat/LMCombatEffectData.h"
#include "Sound/SoundAttenuation.h"
#include "LMCoreSystem/LMPreloadGroup.h"
#include "LMCombat/LMAttackData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"

#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Camera/CameraShakeBase.h"
#include "HAL/PlatformTime.h"

namespace
{
	// 겹친 효과 중 강한 슬로 하나만 선택하고 둘 다 끝났을 때 정상 배율을 반환한다.
	constexpr float GetCombatSlowRate(float DodgeRate, float ParryRate)
	{
		return DodgeRate < ParryRate ? DodgeRate : ParryRate;
	}
	static_assert(GetCombatSlowRate(0.35f, 0.03f) == 0.03f);
	static_assert(GetCombatSlowRate(0.35f, 1.0f) == 0.35f);
	static_assert(GetCombatSlowRate(1.0f, 0.03f) == 0.03f);
	static_assert(GetCombatSlowRate(1.0f, 1.0f) == 1.0f);
}

// 중복 통보는 무시하고 활성 출처가 처음 생기거나 마지막으로 없어질 때만 태그를 바꾼다.
void ALMPlayerController::SetCombatActive(AActor* Source, bool bActive)
{
	if (!Source || (bActive && (bIsEndingPlay || !IsValid(Source) || Source->IsActorBeingDestroyed() || Source->GetWorld() != GetWorld())))
		return;
	if (bActive)
	{
		CombatSources.Add(Source);
		Source->OnEndPlay.AddUniqueDynamic(this, &ThisClass::OnCombatSourceEnded);
	}
	else
	{
		CombatSources.Remove(Source);
		Source->OnEndPlay.RemoveDynamic(this, &ThisClass::OnCombatSourceEnded);
	}
	for (auto SourceIt = CombatSources.CreateIterator(); SourceIt; ++SourceIt)
		if (!SourceIt->IsValid())
			SourceIt.RemoveCurrent();
	const bool bHasCombat = !CombatSources.IsEmpty();
	if (bHasCombat == bOwnsCombatTag) return;
	if (bHasCombat)
	{
		ALMPlayerState* CombatPlayerState = GetPlayerState<ALMPlayerState>();
		CombatTagASC = CombatPlayerState ? CombatPlayerState->GetAbilitySystemComponent() : nullptr;
		if (!CombatTagASC.IsValid()) return;
		bOwnsCombatTag = true;
		CombatTagASC->AddLooseGameplayTag(LMGameplayTags::State_Combat);
	}
	else
	{
		bOwnsCombatTag = false;
		if (CombatTagASC.IsValid())
			CombatTagASC->RemoveLooseGameplayTag(LMGameplayTags::State_Combat);
		CombatTagASC.Reset();
	}
}

// 파괴된 전투 액터 때문에 플레이어가 영구 전투 상태에 남지 않게 한다.
void ALMPlayerController::OnCombatSourceEnded(AActor* Source, EEndPlayReason::Type EndPlayReason)
{
	SetCombatActive(Source, false);
}

// QTE 종료 처리 중에도 입력 소유를 반납한 정확한 상태를 사용한다.
bool ALMPlayerController::CanRegainHealth() const
{
	const ALMPlayerCameraManager* RegenView = Cast<ALMPlayerCameraManager>(PlayerCameraManager);
	return !bIsEndingPlay && IsValid(GetPawn()) && !IsPaused() && !bCinematicMode && !bHasQTEInputState && !(RegenView && RegenView->IsSequenceCameraActive());
}

// 기존 시네마틱 입력 동작을 유지하면서 회복 감시에 변경을 전달한다.
void ALMPlayerController::SetCinematicMode(bool bInCinematicMode, bool bAffectsMovement, bool bAffectsTurning)
{
	// 인벤토리가 연출의 화면과 입력을 계속 차지하지 않도록 먼저 닫는다.
	if (bInCinematicMode)
		ReleaseLoreWidget();
	Super::SetCinematicMode(bInCinematicMode, bAffectsMovement, bAffectsTurning);
	OnRegenStateChanged.Broadcast();
}

// 같은 Controller로 새 몸체를 조종해도 이전 보스나 방의 전투를 이어받지 않는다.
void ALMPlayerController::OnUnPossess()
{
	// 월드가 진행되는 인벤토리에서 죽어도 리스폰 후 창과 UI 입력이 남지 않게 한다.
	ReleaseLoreWidget();
	ClearPlayerCombat();
	Super::OnUnPossess();
	OnRegenStateChanged.Broadcast();
}

// 이미 끝난 출처의 알림과 이 Controller가 더한 태그만 제거한다.
void ALMPlayerController::ClearPlayerCombat()
{
	for (const TWeakObjectPtr<AActor>& CombatSource : CombatSources)
		if (CombatSource.IsValid())
			CombatSource->OnEndPlay.RemoveDynamic(this, &ThisClass::OnCombatSourceEnded);
	CombatSources.Reset();
	const bool bHadCombatTag = bOwnsCombatTag;
	bOwnsCombatTag = false;
	if (bHadCombatTag && CombatTagASC.IsValid())
		CombatTagASC->RemoveLooseGameplayTag(LMGameplayTags::State_Combat);
	CombatTagASC.Reset();
}

// 공통 카메라와 QTE 판정, 로어 인벤토리 WBP를 준비한다.
ALMPlayerController::ALMPlayerController()
{
	PlayerCameraManagerClass = ALMPlayerCameraManager::StaticClass();
	QTEComponent = CreateDefaultSubobject<ULMQTEComponent>(TEXT("QTEComponent"));

	// 기본 위젯을 하드 참조해 패키지 빌드에도 디자이너 애셋을 포함한다.
	static ConstructorHelpers::FClassFinder<ULMLoreInventoryWidget> InventoryWidget(TEXT("/Game/UI/WBP_LM_LoreInventory"));
	LoreInventoryWidgetClass = InventoryWidget.Class;
}

// QTE 전용 누름은 점프와 전투 입력보다 먼저 소비하고, 키 해제는 엔진에도 전달한다.
bool ALMPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (QTEComponent && QTEComponent->SubmitPhysicalKey(Params.Key, Params.Event))
		return true;
	return Super::InputKey(Params);
}

// 공용 전투 효과를 먼저 비동기로 요청하고 기존 HUD를 연결한다.
void ALMPlayerController::BeginPlay()
{
	Super::BeginPlay();
	// 맵의 Required 로드 상태는 유지하고 직접 시작한 맵에서도 Optional 음원을 준비한다.
	if (IsLocalPlayerController() && HackingSoundId.IsValid())
	{
		LoadedHackingSoundId = HackingSoundId;
		HackingSoundLoad = UAssetManager::Get().PreloadPrimaryAssets({LoadedHackingSoundId}, {FName(TEXT("Optional"))}, false, FStreamableDelegate::CreateUObject(this, &ThisClass::FinishLoadingHackingSounds));
	}
	if (IsLocalPlayerController() && CombatEffectId.IsValid())
	{
		LoadedCombatEffectId = CombatEffectId;
		CombatEffectLoad = UAssetManager::Get().LoadPrimaryAsset(LoadedCombatEffectId, {FName(TEXT("Combat"))}, FStreamableDelegate::CreateUObject(this, &ThisClass::FinishLoadingCombatEffects));
	}
	if (IsLocalPlayerController() &&
		ensureMsgf(UserHUDClass, TEXT("Assign UserHUDClass in the player controller BP.")))
	{
		UserHUD = CreateWidget<ULMUserHUDWidget>(this, UserHUDClass);
		if (UserHUD)
		{
			InteractionHUD = UserHUD->GetInteractionHUD();
			UserHUD->AddToPlayerScreen();
		}
	}
}

// 로컬 플레이어에게 기본 키 배치를 등록한다.
void ALMPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	
	// 이 컴퓨터에서 직접 조종하는 플레이어만 처리한다.
	if (!IsLocalPlayerController())
	{
		return;
	}
	
	BindAbilityInputs();

	// Started에만 연결하여 버튼을 누르는 동안 고정 상태가 반복해서 바뀌지 않게 한다.
	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent);
	if (ensureMsgf(EnhancedInput && LockOnAction, TEXT("Assign LockOnAction in the PlayerController Blueprint.")))
		EnhancedInput->BindAction(LockOnAction, ETriggerEvent::Started, this, &ThisClass::ToggleLockOn);
	
	// 휠은 캐릭터의 공통 축 입력에서 처리하여 대상 전환과 줌이 중복 실행되지 않게 한다.
	InputComponent->BindKey(EKeys::Up, IE_Pressed, this, &ThisClass::SelectPreviousInteractionTarget).bConsumeInput = true;
	InputComponent->BindKey(EKeys::Down, IE_Pressed, this, &ThisClass::SelectNextInteractionTarget).bConsumeInput = true;
	InputComponent->BindKey(EKeys::I, IE_Pressed, this, &ThisClass::OpenLoreInventory).bConsumeInput = true;
	
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer)
	{
		return;
	}
	
	UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	
	// 입력 시스템과 BP에서 지정한 매핑 에셋을 확인한다.
	if (!ensureMsgf(
		Subsystem && DefaultMappingContext,
		TEXT("Check the input subsystem and DefaultMappingContext.")))
	{
		return;
	}
	
	// 기본 플레이어 입력 매핑을 우선순위 0으로 등록한다.
	Subsystem->AddMappingContext(DefaultMappingContext, 0);
	
	// 마우스를 게임 시점 조작에 사용한다.
	bShowMouseCursor = false;
	SetInputMode(FInputModeGameOnly());
}

// 플레이 종료 시 포커스·해킹 화면·HUD·입력 연결을 정리한다.
void ALMPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 종료 중 새 포커스 갱신이 실행되지 않도록 먼저 막는다.
	bIsEndingPlay = true;
	OnRegenStateChanged.Broadcast();
	ClearPlayerCombat();
	ClearCombatFeedback();
	// 이 컨트롤러가 요청한 공용 번들만 해제하며 풀 반환은 Niagara가 맡는다.
	if (CombatEffectLoad)
		CombatEffectLoad->CancelHandle();
	CombatEffectLoad.Reset();
	CombatEffects = nullptr;
	if (LoadedCombatEffectId.IsValid())
		UAssetManager::Get().UnloadPrimaryAsset(LoadedCombatEffectId);
	LoadedCombatEffectId = FPrimaryAssetId();
	// 이 컨트롤러의 음원 참조만 해제하며 공용 맵 그룹 전체를 Unload하지 않는다.
	if (HackingSoundLoad)
		HackingSoundLoad->CancelHandle();
	HackingSoundLoad.Reset();
	LoadedHackingSoundId = FPrimaryAssetId();
	QTEComponent->ResetInputState();
	
	// 액터의 Tick·타이머·벽 표시부터 정리하고 남은 화면도 제거한다.
	if (ALMCubeRoomPuzzle* ClosingPuzzle = ActiveCubePuzzle.Get())
		ClosingPuzzle->ClosePuzzle();
	ReleaseCubeView();
	
	ClearFocus();
	
	// Controller 종료 시에는 공격 소유 정보까지 모두 비운다.
	AttackFocusOwner.Reset();
	AttackFocusTarget.Reset();
	
	OnFocusFrame.Clear();

	ReleaseLoreWidget();
	ReleaseHackingWidget();
	CancelAbilityInput();

	if (UserHUD)
	{
		UserHUD->RemoveFromParent();
		UserHUD = nullptr;
	}

	InteractionHUD = nullptr;

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();

		// 이 컨트롤러가 등록한 입력 매핑만 제거한다.
		if (Subsystem && DefaultMappingContext)
			Subsystem->RemoveMappingContext(DefaultMappingContext);
	}

	Super::EndPlay(EndPlayReason);
}

// 애셋 로드 후 스트리밍 음원의 첫 재생 데이터를 미리 요청한다.
void ALMPlayerController::FinishLoadingHackingSounds()
{
	if (bIsEndingPlay) return;
	const ULMPreloadGroup* SoundGroup = UAssetManager::Get().GetPrimaryAssetObject<ULMPreloadGroup>(LoadedHackingSoundId);
	if (!SoundGroup)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LMHackingSound] Check %s and its Optional bundle."), *LoadedHackingSoundId.ToString());
		return;
	}
	// 누락된 선택 음원은 퍼즐 진행을 막지 않고 재생 시점에 생략한다.
	for (const TSoftObjectPtr<UObject>& SoundAsset : SoundGroup->OptionalAssets)
		if (USoundBase* ReadySound = Cast<USoundBase>(SoundAsset.Get()))
			UGameplayStatics::PrimeSound(ReadySound);
}

// 준비가 끝난 리소스만 사용하며 실패한 첫 타격을 나중에 재생하지 않는다.
void ALMPlayerController::FinishLoadingCombatEffects()
{
	if (bIsEndingPlay) return;
	CombatEffects = UAssetManager::Get().GetPrimaryAssetObject<ULMCombatEffectData>(LoadedCombatEffectId);
	if (!CombatEffects || !CombatEffects->NormalHit.IsValid() || !CombatEffects->CriticalHit.IsValid() || !CombatEffects->MonsterStrike.IsValid() || !CombatEffects->CriticalShake.IsValid() || (!CombatEffects->NormalShake.IsNull() && !CombatEffects->NormalShake.IsValid()))
		UE_LOG(LogTemp, Warning, TEXT("[LMCombatEffects] Check %s and its Combat bundle references."), *LoadedCombatEffectId.ToString());
	if (CombatEffects && CombatEffects->ParrySound.IsValid())
		UGameplayStatics::PrimeSound(CombatEffects->ParrySound.Get());
	if (CombatEffects)
	{
		// 비동기로 준비한 클래스와 머테리얼을 사용하고 첫 피격 전에 카메라 인스턴스도 재사용할 수 있게 둔다.
		if (!CombatEffects->PlayerHitScreen.IsNull() && !CombatEffects->PlayerHitScreen.IsValid())
			UE_LOG(LogTemp, Warning, TEXT("[LMCombatEffects] Check PlayerHitScreen in the Combat bundle of %s."), *LoadedCombatEffectId.ToString());
		ULMScreenEffectCameraModifier::GetScreenEffect(PlayerCameraManager, CombatEffects->PlayerHitScreen.Get());
		// 재생 시 동기 로드 없이 첫 오디오 청크까지 미리 요청한다.
		for (USoundBase* ReadySound : {CombatEffects->SmallDeathSound.Get(), CombatEffects->MiddleDeathSound.Get(), CombatEffects->SmallStepA.Get(), CombatEffects->SmallStepB.Get(), CombatEffects->MiddleStep.Get()})
			if (ReadySound)
				UGameplayStatics::PrimeSound(ReadySound);
		for (const auto& AttackSound : CombatEffects->MonsterAttackSounds)
			if (USoundBase* ReadySound = AttackSound.Value.Get())
				UGameplayStatics::PrimeSound(ReadySound);
	}
	if (CombatEffects && ((!CombatEffects->SmallDeath.IsNull() && !CombatEffects->SmallDeath.IsValid()) || (!CombatEffects->MiddleDeath.IsNull() && !CombatEffects->MiddleDeath.IsValid())))
		UE_LOG(LogTemp, Warning, TEXT("[LMCombatEffects] Check death effects in the Combat bundle of %s."), *LoadedCombatEffectId.ToString());
}

// 사망 연출은 QTE에서도 표시하고 월드에 생성해 이후 시체 이동을 따라가지 않는다.
void ALMPlayerController::PlayDeathEffect(const FGameplayCueParameters& Parameters)
{
	if (bIsEndingPlay || !IsLocalPlayerController() || !CombatEffects)
		return;
	const ALMFieldMonsterCharacter* DeadMonster = Cast<ALMFieldMonsterCharacter>(Parameters.SourceObject.Get());
	if (!IsValid(DeadMonster) || !DeadMonster->IsDead() || DeadMonster->GetWorld() != GetWorld())
		return;

	// 로딩은 기존 Combat 번들에 맡겨 사망 순간 파일을 동기로 읽지 않는다.
	UNiagaraSystem* DeathSystem = nullptr;
	USoundBase* DeathSound = nullptr;
	const ALMFieldMonsterCharacter* DeathSettings = DeadMonster->GetClass()->GetDefaultObject<ALMFieldMonsterCharacter>();
	switch (DeathSettings->DeathEffect)
	{
	case ELMDeathEffect::Small:
		DeathSystem = CombatEffects->SmallDeath.Get();
		DeathSound = CombatEffects->SmallDeathSound.Get();
		break;
	case ELMDeathEffect::Middle:
		DeathSystem = CombatEffects->MiddleDeath.Get();
		DeathSound = CombatEffects->MiddleDeathSound.Get();
		break;
	default:
		return;
	}
	const float EffectScale = Parameters.RawMagnitude;
	// 이펙트 설정이 비어 있어도 사망음은 실제 사망 Cue에서 한 번 재생한다.
	PlayMonsterSound(DeathSound, Parameters.Location, CombatEffects->MonsterDeathVolume);
	if (!DeathSystem || !FMath::IsFinite(EffectScale) || EffectScale <= 0.0f || Parameters.Location.ContainsNaN())
		return;

	// 단발 시스템이 끝나면 Niagara 풀이 회수하며 기존 사망 모션·충돌에는 관여하지 않는다.
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, DeathSystem, Parameters.Location, FRotator::ZeroRotator, FVector(EffectScale), true, true, ENCPoolMethod::AutoRelease, true);
}

// 거리 감쇠가 준비되지 않았을 때 월드 전체에 동일한 음량으로 울리는 일을 막는다.
void ALMPlayerController::PlayMonsterSound(USoundBase* MonsterSound, const FVector& SoundLocation, float SoundVolume)
{
	if (!MonsterSound || !CombatEffects || !CombatEffects->MonsterSoundAttenuation.IsValid() || SoundLocation.ContainsNaN() || !FMath::IsFinite(SoundVolume) || SoundVolume <= 0.0f)
		return;
	UGameplayStatics::PlaySoundAtLocation(this, MonsterSound, SoundLocation, FRotator::ZeroRotator, FMath::Clamp(SoundVolume, 0.0f, 2.2f), 1.0f, 0.0f, CombatEffects->MonsterSoundAttenuation.Get());
}

// 발 착지 알림이 블렌드 아웃 중 남아도 정지·공중·사망 상태에서는 소리를 내지 않는다.
void ALMPlayerController::PlayMonsterStep(ALMFieldMonsterCharacter* StepMonster, bool bRightFoot)
{
	if (bIsEndingPlay || !IsLocalPlayerController() || !CombatEffects || IsPaused() || bCinematicMode || !IsValid(StepMonster) || StepMonster->GetWorld() != GetWorld() || StepMonster->IsDead())
		return;
	const UCharacterMovementComponent* StepMovement = StepMonster->GetCharacterMovement();
	if (!StepMovement || !StepMovement->IsMovingOnGround() || StepMonster->GetVelocity().SizeSquared2D() <= 9.0f || StepMonster->IsHitReacting() || StepMonster->IsGroggy())
		return;

	const ALMFieldMonsterCharacter* StepSettings = StepMonster->GetClass()->GetDefaultObject<ALMFieldMonsterCharacter>();
	USoundBase* StepSound = nullptr;
	if (StepSettings->DeathEffect == ELMDeathEffect::Small)
		StepSound = bRightFoot ? CombatEffects->SmallStepB.Get() : CombatEffects->SmallStepA.Get();
	else if (StepSettings->DeathEffect == ELMDeathEffect::Middle)
		StepSound = CombatEffects->MiddleStep.Get();

	const USkeletalMeshComponent* StepMesh = StepMonster->GetMesh();
	const FName FootName = bRightFoot ? FName(TEXT("foot_r")) : FName(TEXT("foot_l"));
	const FVector StepLocation = StepMesh && StepMesh->DoesSocketExist(FootName) ? StepMesh->GetSocketLocation(FootName) : StepMonster->GetActorLocation();
	PlayMonsterSound(StepSound, StepLocation, CombatEffects->MonsterStepVolume);
}

// 실제 피해 접점에서 피격 효과를 표시하고 플레이어 적중의 일반·치명타 셰이크를 선택한다.
void ALMPlayerController::PlayHitEffect(const FLMDamageResult& Result)
{
	if (bIsEndingPlay || Result.ActualDamage <= 0 || Result.bSceneDamage || !IsLocalPlayerController())
		return;
	ALMPlayerCameraManager* ViewManager = Cast<ALMPlayerCameraManager>(PlayerCameraManager);
	if (IsPaused() || bCinematicMode || (ViewManager && ViewManager->IsSequenceCameraActive()) || QTEComponent->HasActiveQTE())
		return;
	// 확정 피해를 받은 대상이 현재 플레이어일 때만 재생하며 회복·회피·패링에는 반응하지 않는다.
	if (CombatEffects && IsValid(GetPawn()) && Result.Target.Get() == GetPawn())
		if (ULMScreenEffectCameraModifier* HitScreen = ULMScreenEffectCameraModifier::GetScreenEffect(PlayerCameraManager, CombatEffects->PlayerHitScreen.Get()))
			HitScreen->PlayEffect(CombatEffects->PlayerHitStrength, CombatEffects->PlayerHitSeconds, GetPawn());
	const ALMBossMonsterCharacter* HitBoss = Cast<ALMBossMonsterCharacter>(Result.Target.Get());
	if (HitBoss && !Result.HitLocation.ContainsNaN())
	{
		if (USoundBase* HitSound = HitBoss->HitFeedback.Sound.Get())
			UGameplayStatics::PlaySoundAtLocation(this, HitSound, Result.HitLocation);
	}

	// 보스 소리와 이펙트는 독립적이다. 전용 이펙트가 준비되지 않았으면 기존 타격 설정을 쓴다.
	const bool bStrongHit = Result.bPlayerAttack && Result.bCritical;
	UNiagaraSystem* BossHitSystem = HitBoss ? HitBoss->HitFeedback.Effect.Get() : nullptr;
	UNiagaraSystem* HitSystem = BossHitSystem;
	float HitScale = 1.0f;
	if (!HitSystem && CombatEffects)
	{
		HitSystem = bStrongHit ? CombatEffects->CriticalHit.Get() : CombatEffects->NormalHit.Get();
		HitScale = bStrongHit ? CombatEffects->CriticalHitScale : CombatEffects->NormalHitScale;
	}
	if (HitSystem && FMath::IsFinite(HitScale) && HitScale > 0.0f && !Result.HitLocation.ContainsNaN() && !Result.HitDirection.ContainsNaN())
	{
		// 공용 이펙트에만 전투 색을 적용해 보스 BP에서 고른 Niagara의 원래 색을 살린다.
		UNiagaraComponent* HitEffect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, HitSystem, Result.HitLocation, Result.HitDirection.Rotation(), FVector(HitScale), true, false, ENCPoolMethod::AutoRelease, true);
		if (HitEffect)
		{
			if (!BossHitSystem)
				HitEffect->SetVariableLinearColor(TEXT("User.Color"), CombatEffects->HitColor);
			HitEffect->Activate(true);
		}
	}
	// 허공·피해 0은 위에서 제외한다. 적에게 맞은 경우에는 공격 성공 셰이크를 재생하지 않는다.
	if (!Result.bPlayerAttack || Result.Source.Get() != GetPawn() || !CombatEffects || !PlayerCameraManager)
		return;
	// 동시에 반격이 적중해도 패링의 대각선 진동 방향을 다른 진동으로 흐리지 않는다.
	if (ParryShakeInstance.IsValid() && ParryShakeInstance->IsActive()) return;
	const bool bNormalShakeAllowed = CombatEffects->NormalShakeAttacks.ContainsByPredicate([&Result](const TSoftObjectPtr<ULMAttackData>& HitAttack) { return HitAttack.Get() && HitAttack.Get() == Result.AttackData.Get(); });
	UClass* const HitShakeClass = bStrongHit ? CombatEffects->CriticalShake.Get() : (bNormalShakeAllowed ? CombatEffects->NormalShake.Get() : nullptr);
	if (!HitShakeClass) return;

	// 같은 순간의 일반→치명 승격만 허용하고, 치명타 진동을 뒤늦은 일반 적중으로 덮지 않는다.
	const double HitTime = FPlatformTime::Seconds();
	if (HitTime < NextHitShakeTime && !(bStrongHit && !bLastHitShakeCritical))
		return;
	if (UCameraShakeBase* PlayingHitShake = HitShakeInstance.Get())
	{
		if (PlayingHitShake->IsActive() && bLastHitShakeCritical && !bStrongHit)
			return;
		PlayerCameraManager->StopCameraShake(PlayingHitShake, true);
	}
	HitShakeInstance = PlayerCameraManager->StartCameraShake(HitShakeClass, 1.0f, ECameraShakePlaySpace::CameraLocal);
	if (HitShakeInstance.IsValid())
	{
		NextHitShakeTime = HitTime + 0.1;
		bLastHitShakeCritical = bStrongHit;
	}
}

// 성공 모션이 재생된 로컬 플레이어의 회피만 짧은 전체 슬로를 요청할 수 있다.
bool ALMPlayerController::BeginDodgeSlow(UGameplayAbility* _DodgeSlowOwner, int32 _DodgeSlowMontageID, float SlowRate, float SlowSeconds)
{
	const ALMPlayerCameraManager* SlowCamera = Cast<ALMPlayerCameraManager>(PlayerCameraManager);
	if (bIsEndingPlay || !IsLocalPlayerController() || !GetWorld() || !IsValid(GetPawn()) || !IsValid(_DodgeSlowOwner) || !_DodgeSlowOwner->IsActive() || _DodgeSlowOwner->GetAvatarActorFromActorInfo() != GetPawn() || _DodgeSlowMontageID == INDEX_NONE)
		return false;
	if (IsPaused() || bCinematicMode || (SlowCamera && SlowCamera->IsSequenceCameraActive()) || QTEComponent->HasActiveQTE() || DodgeSlowMontageID != INDEX_NONE)
		return false;
	if (!FMath::IsFinite(SlowRate) || !FMath::IsFinite(SlowSeconds) || SlowRate < 0.05f || SlowRate >= 1.0f || SlowSeconds <= 0.0f || SlowSeconds > 1.0f)
		return false;

	const float CurrentTimeRate = UGameplayStatics::GetGlobalTimeDilation(this);
	if (!FMath::IsFinite(CurrentTimeRate) || CurrentTimeRate <= 0.0f)
		return false;
	DodgeSlowOwner = _DodgeSlowOwner;
	DodgeSlowPawn = GetPawn();
	DodgeSlowMontageID = _DodgeSlowMontageID;
	DodgeSlowEndTime = FPlatformTime::Seconds() + SlowSeconds;
	DodgeSlowRate = SlowRate;
	UpdateCombatTime();
	return true;
}

// 이전 몽타주의 늦은 종료가 다음 회피의 슬로를 지우지 못하게 한다.
void ALMPlayerController::EndDodgeSlow(const UGameplayAbility* _DodgeSlowOwner, int32 _DodgeSlowMontageID)
{
	if (DodgeSlowOwner.Get() == _DodgeSlowOwner && DodgeSlowMontageID == _DodgeSlowMontageID)
		StopDodgeSlow();
}

// 다른 연출이 시간 배율을 바꿨다면 그 값을 덮지 않고 자기 요청만 정리한다.
void ALMPlayerController::StopDodgeSlow()
{
	if (DodgeSlowMontageID == INDEX_NONE) return;
	DodgeSlowMontageID = INDEX_NONE;
	DodgeSlowOwner.Reset();
	DodgeSlowPawn.Reset();
	DodgeSlowEndTime = 0.0;
	DodgeSlowRate = 1.0f;
	UpdateCombatTime();
}

// 두 전역 효과를 곱하지 않아 연속 성공으로 게임 속도가 계속 낮아지지 않게 한다.
void ALMPlayerController::UpdateCombatTime()
{
	if (!GetWorld()) return;
	const float CurrentRate = UGameplayStatics::GetGlobalTimeDilation(this);
	if (bOwnsCombatTime && !FMath::IsNearlyEqual(CurrentRate, AppliedCombatTimeRate))
	{
		// 외부 연출이 바꾼 배율은 소유하지 않는다. 남은 전역 요청도 다시 덮어쓰지 않게 비운다.
		bOwnsCombatTime = false;
		DodgeSlowMontageID = INDEX_NONE;
		DodgeSlowOwner.Reset();
		DodgeSlowPawn.Reset();
		DodgeSlowEndTime = 0.0;
		DodgeSlowRate = 1.0f;
		ParryStopEndTime = 0.0;
		return;
	}
	const float ActiveDodgeRate = DodgeSlowMontageID != INDEX_NONE ? DodgeSlowRate : 1.0f;
	const float ActiveParryRate = FPlatformTime::Seconds() < ParryStopEndTime ? ParryStopRate : 1.0f;
	const float WantedRate = GetCombatSlowRate(ActiveDodgeRate, ActiveParryRate);
	if (WantedRate >= 1.0f)
	{
		if (bOwnsCombatTime)
			UGameplayStatics::SetGlobalTimeDilation(this, PreviousCombatTimeRate);
		bOwnsCombatTime = false;
		return;
	}
	if (!FMath::IsFinite(CurrentRate) || CurrentRate <= 0.0f) return;
	if (!bOwnsCombatTime)
	{
		PreviousCombatTimeRate = CurrentRate;
		bOwnsCombatTime = true;
	}
	UGameplayStatics::SetGlobalTimeDilation(this, PreviousCombatTimeRate * WantedRate);
	AppliedCombatTimeRate = UGameplayStatics::GetGlobalTimeDilation(this);
}

// 정상 전투 화면의 살아 있는 로컬 플레이어만 카메라와 시간을 요청한다.
bool ALMPlayerController::CanPlayParryFeedback() const
{
	const ALMBaseCharacter* ParryingPawn = Cast<ALMBaseCharacter>(GetPawn());
	const ALMPlayerCameraManager* ParryCamera = Cast<ALMPlayerCameraManager>(PlayerCameraManager);
	return !bIsEndingPlay && IsLocalPlayerController() && GetWorld() && IsValid(ParryingPawn) && ParryingPawn->IsAliveForCombat() && !IsPaused() && !bCinematicMode && GetViewTarget() == GetPawn() && !(ParryCamera && ParryCamera->IsSequenceCameraActive()) && !QTEComponent->HasActiveQTE();
}

// 모션 시작이 아닌 패링 성공 분기에서만 시간 상태를 만든다.
void ALMPlayerController::BeginParryFeedback(ALMBaseCharacter* Enemy)
{
	if (!CanPlayParryFeedback() || !CombatEffects || !IsValid(Enemy) || !Enemy->IsAliveForCombat()) return;
	const float StopSeconds = CombatEffects->ParryStopSeconds;
	const float StopRate = CombatEffects->ParryStopRate;
	const float SlowSeconds = CombatEffects->ParrySlowSeconds;
	const float SlowRate = CombatEffects->ParrySlowRate;
	if (!FMath::IsFinite(StopSeconds) || !FMath::IsFinite(StopRate) || !FMath::IsFinite(SlowSeconds) || !FMath::IsFinite(SlowRate) || StopSeconds < 0.0f || StopSeconds > 0.15f || StopRate < 0.01f || StopRate > 1.0f || SlowSeconds < 0.0f || SlowSeconds > 1.0f || SlowRate < 0.05f || SlowRate > 1.0f)
		return;
	ParryPawn = GetPawn();
	const double Now = FPlatformTime::Seconds();
	const double StopEnd = Now + (StopRate < 1.0f ? StopSeconds : 0.0f);
	ParryStopRate = StopRate;
	ParryStopEndTime = FMath::Max(ParryStopEndTime, StopEnd);
	if (SlowRate < 1.0f && SlowSeconds > 0.0f)
	{
		FLMParrySlow* Slow = ParrySlows.FindByPredicate([Enemy](const FLMParrySlow& Entry) { return Entry.Monster.Get() == Enemy; });
		if (!Slow)
		{
			Slow = &ParrySlows.AddDefaulted_GetRef();
			Slow->Monster = Enemy;
		}
		// 같은 적에게 다시 성공해도 원래 배율은 보존하고 종료 시각만 갱신한다.
		Slow->Rate = SlowRate;
		Slow->StartTime = StopEnd;
		Slow->EndTime = StopEnd + SlowSeconds;
	}
	UpdateCombatTime();
}

// 로컬 Cue에서 패링 성공음과 접점 스파크를 재생하고 카메라 표현을 시작한다.
void ALMPlayerController::PlayParryCue(const FGameplayCueParameters& Parameters)
{
	if (bIsEndingPlay || !IsLocalPlayerController() || !CombatEffects || Parameters.Instigator.Get() != GetPawn() || IsPaused()) return;
	ALMBaseCharacter* Enemy = Cast<ALMBaseCharacter>(Parameters.EffectCauser.Get());
	if (!IsValid(Enemy)) return;
	if (USoundBase* Sound = CombatEffects->ParrySound.Get())
	{
		if (FMath::IsFinite(CombatEffects->ParrySoundVolume) && CombatEffects->ParrySoundVolume > 0.0f)
			UGameplayStatics::PlaySound2D(this, Sound, FMath::Clamp(CombatEffects->ParrySoundVolume, 0.0f, 2.0f));
	}
	// 보스의 세 번째 패링 QTE도 성공음은 내지만 이미 시작한 시퀀스 카메라를 덮지 않는다.
	if (!CanPlayParryFeedback()) return;
	// 패링은 피해가 0이므로 일반 피격 경로 대신 성공 Cue에서 준비된 효과를 재사용한다.
	UNiagaraSystem* ParrySystem = CombatEffects->NormalHit.Get();
	const float ParryScale = CombatEffects->NormalHitScale;
	const FVector ParryDirection = Enemy->GetActorLocation() - GetPawn()->GetActorLocation();
	if (ParrySystem && FMath::IsFinite(ParryScale) && ParryScale > 0.0f && !Parameters.Location.ContainsNaN() && !ParryDirection.ContainsNaN())
	{
		UNiagaraComponent* ParryEffect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ParrySystem, Parameters.Location, ParryDirection.Rotation(), FVector(ParryScale), true, false, ENCPoolMethod::AutoRelease, true);
		if (ParryEffect)
		{
			ParryEffect->SetVariableLinearColor(TEXT("User.Color"), CombatEffects->HitColor);
			ParryEffect->Activate(true);
		}
	}
	if (ALMPlayerCameraManager* ParryCamera = Cast<ALMPlayerCameraManager>(PlayerCameraManager))
		ParryCamera->StartParryView(Enemy, CombatEffects->ParryZoom, CombatEffects->ParryCameraSeconds, CombatEffects->ParryAimAngle);
	if (PlayerCameraManager && CombatEffects->ParryShake.IsValid())
	{
		if (HitShakeInstance.IsValid())
			PlayerCameraManager->StopCameraShake(HitShakeInstance.Get(), true);
		HitShakeInstance.Reset();
		if (ParryShakeInstance.IsValid())
			PlayerCameraManager->StopCameraShake(ParryShakeInstance.Get(), true);
		ParryShakeInstance = PlayerCameraManager->StartCameraShake(CombatEffects->ParryShake.Get(), 1.0f, ECameraShakePlaySpace::CameraLocal);
	}
}

// 현재 배율이 자신의 적용값일 때만 복원하여 다른 효과를 지우지 않는다.
void ALMPlayerController::RemoveParrySlow(int32 Index)
{
	const FLMParrySlow Slow = ParrySlows[Index];
	ParrySlows.RemoveAtSwap(Index);
	if (ALMBaseCharacter* Enemy = Slow.Monster.Get())
	{
		if (Slow.bApplied && FMath::IsNearlyEqual(Enemy->CustomTimeDilation, Slow.AppliedRate))
			Enemy->SetParryTimeScale(Slow.PreviousRate);
	}
}

// 전역 슬로와 무관한 실제 시계로 각각의 적에게 0.5초를 보장한다.
void ALMPlayerController::UpdateParryFeedback()
{
	if (ParryStopEndTime == 0.0 && ParrySlows.IsEmpty()) return;
	if (!CanPlayParryFeedback() || ParryPawn.Get() != GetPawn())
	{
		StopParryFeedback();
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (Now >= ParryStopEndTime)
		ParryStopEndTime = 0.0;
	for (int32 SlowIndex = ParrySlows.Num() - 1; SlowIndex >= 0; --SlowIndex)
	{
		FLMParrySlow& Slow = ParrySlows[SlowIndex];
		ALMBaseCharacter* Enemy = Slow.Monster.Get();
		if (!IsValid(Enemy) || !Enemy->IsAliveForCombat() || (Slow.bApplied && (Now >= Slow.EndTime || !FMath::IsNearlyEqual(Enemy->CustomTimeDilation, Slow.AppliedRate))))
		{
			RemoveParrySlow(SlowIndex);
			continue;
		}
		if (!Slow.bApplied && Now >= Slow.StartTime)
		{
			Slow.PreviousRate = Enemy->CustomTimeDilation;
			if (!FMath::IsFinite(Slow.PreviousRate) || Slow.PreviousRate <= 0.0f)
			{
				RemoveParrySlow(SlowIndex);
				continue;
			}
			Slow.AppliedRate = Slow.PreviousRate * Slow.Rate;
			Slow.bApplied = true;
			// 프레임 경계를 기다린 시간은 슬로 지속 시간에서 빼지 않는다.
			Slow.EndTime += Now - Slow.StartTime;
			Enemy->SetParryTimeScale(Slow.AppliedRate);
		}
	}
	UpdateCombatTime();
}

// 전투가 중단되면 자기 대상·배율·진동·줌을 한 곳에서 정리한다.
void ALMPlayerController::StopParryFeedback()
{
	ParryStopEndTime = 0.0;
	ParryPawn.Reset();
	for (int32 SlowIndex = ParrySlows.Num() - 1; SlowIndex >= 0; --SlowIndex)
		RemoveParrySlow(SlowIndex);
	UpdateCombatTime();
	if (PlayerCameraManager && ParryShakeInstance.IsValid())
		PlayerCameraManager->StopCameraShake(ParryShakeInstance.Get(), true);
	ParryShakeInstance.Reset();
	if (ALMPlayerCameraManager* ParryCamera = Cast<ALMPlayerCameraManager>(PlayerCameraManager))
		ParryCamera->StopParryView();
}

// 타이머도 느려지는 문제를 피하도록 활성 요청에만 실제 시간 상한을 적용한다.
void ALMPlayerController::UpdateDodgeSlow()
{
	if (DodgeSlowMontageID == INDEX_NONE) return;
	const UGameplayAbility* SlowAbility = DodgeSlowOwner.Get();
	const ALMPlayerCameraManager* SlowCamera = Cast<ALMPlayerCameraManager>(PlayerCameraManager);
	const ULMAbilitySystemComponent* SlowASC = GetLMAbilitySystemComponent();
	if (!SlowAbility || !SlowAbility->IsActive() || !DodgeSlowPawn.IsValid() || DodgeSlowPawn.Get() != GetPawn() || SlowAbility->GetAvatarActorFromActorInfo() != GetPawn() || FPlatformTime::Seconds() >= DodgeSlowEndTime || IsPaused() || bCinematicMode || (SlowCamera && SlowCamera->IsSequenceCameraActive()) || QTEComponent->HasActiveQTE() || (SlowASC && SlowASC->HasMatchingGameplayTag(LMGameplayTags::State_Dead)))
		StopDodgeSlow();
}

// 타격과 회피가 소유한 효과만 종료해 큐브·시네마틱 자체의 셰이크는 보존한다.
void ALMPlayerController::ClearCombatFeedback()
{
	StopDodgeSlow();
	StopParryFeedback();
	if (PlayerCameraManager && HitShakeInstance.IsValid())
		PlayerCameraManager->StopCameraShake(HitShakeInstance.Get(), true);
	HitShakeInstance.Reset();
	NextHitShakeTime = 0.0;
	bLastHitShakeCritical = false;
}

// 공격 이펙트는 선행 Cue에서, 공격음은 실제 타격 시작 Cue에서만 재생한다.
void ALMPlayerController::PlayAttackFeedback(const ULMAttackData& HitData, const FLMBossCombatFeedback* Feedback, const FGameplayCueParameters& Parameters)
{
	if (bIsEndingPlay || !IsLocalPlayerController()) return;
	const ALMPlayerCameraManager* ViewManager = Cast<ALMPlayerCameraManager>(PlayerCameraManager);
	if (IsPaused() || bCinematicMode || (ViewManager && ViewManager->IsSequenceCameraActive()) || QTEComponent->HasActiveQTE())
		return;

	// 몸체와 무기 중 타격창이 실제로 검사하는 메시의 첫 소켓에 붙인다.
	USkeletalMeshComponent* StrikeMesh = Cast<USkeletalMeshComponent>(Parameters.TargetAttachComponent.Get());
	const FName StrikeSocket = HitData.GetStrikeSocket();
	if (!IsValid(StrikeMesh) || !StrikeMesh->DoesSocketExist(StrikeSocket)) return;
	if (Parameters.MatchedTagName == LMGameplayTags::Cue_Combat_AttackSound)
	{
		// 스몰·미들·엘리트의 기존 타격창을 그대로 사용하며 보스의 개별 설정은 유지한다.
		if (const ALMFieldMonsterCharacter* SoundMonster = Cast<ALMFieldMonsterCharacter>(Parameters.Instigator.Get()))
		{
			if (!CombatEffects || SoundMonster->IsDead()) return;
			const TSoftObjectPtr<USoundBase>* AttackSound = CombatEffects->MonsterAttackSounds.Find(&HitData);
			if (AttackSound)
				PlayMonsterSound(AttackSound->Get(), StrikeMesh->GetSocketLocation(StrikeSocket), CombatEffects->MonsterAttackVolume);
			return;
		}
		USoundBase* Sound = Feedback ? Feedback->Sound.Get() : nullptr;
		if (Sound)
			UGameplayStatics::SpawnSoundAttached(Sound, StrikeMesh, StrikeSocket, FVector::ZeroVector, EAttachLocation::SnapToTarget, true);
		return;
	}

	UNiagaraSystem* StrikeSystem = Feedback ? Feedback->Effect.Get() : nullptr;
	const bool bUseCommonEffect = !StrikeSystem;
	float StrikeScale = 1.0f;
	if (bUseCommonEffect)
	{
		if (!HitData.bPlayStrikeEffect || !CombatEffects) return;
		StrikeSystem = CombatEffects->MonsterStrike.Get();
		StrikeScale = CombatEffects->MonsterStrikeScale;
	}
	if (!StrikeSystem || !FMath::IsFinite(StrikeScale) || StrikeScale <= 0.0f) return;

	UNiagaraComponent* StrikeEffect = UNiagaraFunctionLibrary::SpawnSystemAttached(StrikeSystem, StrikeMesh, StrikeSocket, FVector::ZeroVector, FRotator::ZeroRotator, FVector(StrikeScale), EAttachLocation::SnapToTarget, true, ENCPoolMethod::AutoRelease, false, true);
	if (StrikeEffect)
	{
		if (bUseCommonEffect)
			StrikeEffect->SetVariableLinearColor(TEXT("User.Color"), CombatEffects->StrikeColor);
		StrikeEffect->Activate(true);
	}
}

void ALMPlayerController::SelectPreviousInteractionTarget()
{
	if (InteractionHUD)
	{
		InteractionHUD->MoveSelection(-1);
	}
}

void ALMPlayerController::SelectNextInteractionTarget()
{
	if (InteractionHUD)
	{
		InteractionHUD->MoveSelection(1);
	}
}

// 입력 GA가 위젯 구성에 의존하지 않고 현재 선택 결과를 조회하도록 연결한다.
AActor* ALMPlayerController::GetSelectedInteractionActor() const
{
	return IsValid(InteractionHUD) ? InteractionHUD->GetSelectedActor() : nullptr;
}

bool ALMPlayerController::IsHackingSessionActive(const ULMHackingComponent* InSession) const
{
	// 같은 컨트롤러를 사용하는 다른 해킹 대상의 입력을 현재 화면에 적용하지 않는다.
	return IsValid(InSession)
		&& !InSession->IsBeingDestroyed()
		&& ActiveHackingSession.Get() == InSession
		&& IsValid(ActiveHackingWidget)
		&& ActiveHackingWidget->GetOwningPlayer() == this
		&& ActiveHackingWidget->IsInViewport();
}

bool ALMPlayerController::IsHackingWidgetSource(const ULMHackingComponent* InSession,
	const ULMHackingWidget* SourceWidget) const
{
	// 현재 세션에 연결된 화면에서 보낸 요청인지 확인한다.
	return IsValid(InSession)
		&& IsValid(SourceWidget)
		&& ActiveHackingSession.Get() == InSession
		&& ActiveHackingWidget.Get() == SourceWidget;
}

// 다른 전용 화면과 겹치지 않게 해킹 창을 열고 입력을 전환한다.
bool ALMPlayerController::OpenHackingWidget(ULMHackingComponent* InSession)
{
	// 시작·종료 중인 QTE도 입력 소유권을 넘기지 않는다.
	if (QTEComponent->HasActiveQTE() || bHasQTEInputState)
		return false;

	// 큐브나 로어 화면이 입력을 소유하거나 전환 중이면 해킹 화면을 겹쳐 열지 않는다.
	if (bChangingCubeView || !ActiveCubePuzzle.IsExplicitlyNull() || ActiveCubePanel || bIsChangingLoreWidget || ActiveLoreWidget || !ActiveLoreInteraction.IsExplicitlyNull())
	{
		return false;	
	}
	
	// 화면을 표시할 로컬 컨트롤러이며, 다른 화면 전환 중이 아니어야 한다.
	if (!IsLocalPlayerController() || IsActorBeingDestroyed() || bIsEndingPlay || bIsChangingHackingWidget)
	{
		return false;
	}

	// 화면에 연결할 컴포넌트와 생성할 위젯 클래스가 필요하다.
	if (!IsValid(InSession) || InSession->IsBeingDestroyed() || !HackingWidgetClass)
	{
		return false;
	}

	// 이전 화면이나 정리되지 않은 세션을 덮어쓰지 않는다.
	if (ActiveHackingWidget != nullptr || !ActiveHackingSession.IsExplicitlyNull())
	{
		return false;
	}

	// 함수 실행 중 true로 유지하고, 함수를 벗어나면 이전 값으로 복원한다.
	TGuardValue<bool> ChangingGuard(bIsChangingHackingWidget, true);

	// 생성 콜백 이후에는 이 약한 참조로 컴포넌트를 다시 확인한다.
	const TWeakObjectPtr<ULMHackingComponent> RequestedSession(InSession);
	ActiveHackingSession = RequestedSession;

	// 생성 중 취소되더라도 실패 정리가 끝날 때까지 후보 위젯을 유지한다.
	TStrongObjectPtr<ULMHackingWidget> NewWidget(CreateWidget<ULMHackingWidget>(this, HackingWidgetClass));

	// 각 콜백 이후에도 이번 요청의 화면과 세션이 유지되는지 확인한다.
	const auto IsOpeningSessionValid = [this, &RequestedSession, &NewWidget]()
	{
		return !bIsEndingPlay
			&& !IsActorBeingDestroyed()
			&& ActiveHackingWidget == NewWidget.Get()
			&& IsHackingSessionActive(RequestedSession.Get());
	};
	
	bool bOpened = false;
	ULMHackingComponent* Session = RequestedSession.Get();

	if (IsValid(NewWidget.Get()) && IsValid(Session) && !Session->IsBeingDestroyed() && !bIsEndingPlay && !IsActorBeingDestroyed() && ActiveHackingSession.HasSameIndexAndSerialNumber(RequestedSession))
	{
		ActiveHackingWidget = NewWidget.Get();

		// 화면에 등록하기 전에 위젯이 사용할 해킹 컴포넌트를 전달한다.
		NewWidget->InitializeForSession(Session);

		const bool bAddedToScreen = NewWidget->AddToPlayerScreen(10);

		bOpened = bAddedToScreen && IsOpeningSessionValid();
	}

	if (bOpened)
	{
		// 이후 처리에서 취소되더라도 복원할 수 있도록 먼저 저장한다.
		bMouseCursorBeforeHacking = bShowMouseCursor;
		bHasHackingInputState = true;
		bPausedByHacking = false;
		
		// 이미 정지된 상태라면 해킹이 새로 일시정지를 요청하지 않는다.
		if (!IsPaused())
		{
			bPausedByHacking = SetPause(true);
			bOpened = bPausedByHacking && IsPaused();
		}

		bOpened = bOpened && IsOpeningSessionValid();
	}

	if (bOpened)
	{
		// 기존 오버라이드가 GAS 입력 취소와 눌린 키 초기화를 함께 처리한다.
		FlushPressedKeys();
		bOpened = IsOpeningSessionValid();
	}

	if (bOpened)
	{
		bShowMouseCursor = true;

		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(NewWidget->TakeWidget());
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(InputMode);

		bOpened = IsOpeningSessionValid();
	}

	if (!bOpened)
	{
		ActiveHackingWidget = nullptr;
		ActiveHackingSession.Reset();

		// 생성·등록 호출이 끝난 뒤 실패한 화면을 제거한다.
		if (IsValid(NewWidget.Get()))
		{
			NewWidget->ClearSession();
			NewWidget->RemoveFromParent();
		}

		// 일시정지나 입력 전환 이후 실패했다면 원래 상태로 돌린다.
		RestoreHackingInput();
	}

	return bOpened;
}

void ALMPlayerController::CloseHackingWidget(ULMHackingComponent* InSession)
{
	if (InSession == nullptr)
	{
		return;
	}

	const TWeakObjectPtr<ULMHackingComponent> RequestedSession(InSession);

	// 다른 해킹 대상의 요청으로 현재 화면을 닫지 않는다.
	if (!ActiveHackingSession.HasSameIndexAndSerialNumber(RequestedSession))
	{
		return;
	}

	ReleaseHackingWidget();
}

void ALMPlayerController::ReleaseHackingWidget()
{
	// 생성 중이라면 이 초기화가 현재 열기의 취소 표시가 된다.
	ActiveHackingSession.Reset();

	if (bIsChangingHackingWidget)
	{
		// Open이 생성·등록 호출을 빠져나온 뒤 화면 제거와 복원을 처리한다.
		return;
	}

	TGuardValue<bool> ChangingGuard(bIsChangingHackingWidget, true);
	TStrongObjectPtr<ULMHackingWidget> ClosingWidget(ActiveHackingWidget.Get());

	ActiveHackingWidget = nullptr;

	if (IsValid(ClosingWidget.Get()))
	{
		ClosingWidget->ClearSession();
		ClosingWidget->RemoveFromParent();
	}

	RestoreHackingInput();
}

void ALMPlayerController::RestoreHackingInput()
{
	if (!bHasHackingInputState)
	{
		return;
	}

	const bool bReleasePause = bPausedByHacking;
	const bool bRestoreCursor = bMouseCursorBeforeHacking;

	// 아래 콜백에서 정리가 다시 호출되어도 중복 복원하지 않는다.
	bHasHackingInputState = false;
	bPausedByHacking = false;

	FlushPressedKeys();
	bShowMouseCursor = bRestoreCursor;

	if (GetWorld())
	{
		// 현재 프로젝트의 일반 게임 입력 상태로 돌아간다.
		SetInputMode(FInputModeGameOnly());

		// 해킹 진입에서 새로 정지시켰던 경우에만 해제를 요청한다.
		if (bReleasePause && IsPaused())
		{
			SetPause(false);
		}
	}
}

// 필드 상세 창이 정상적으로 열린 뒤 수집 목록에 원본을 남긴다.
bool ALMPlayerController::OpenLoreWidget(ULMInteractionComponent* LoreInteraction, ULMLoreData* LoreData)
{
	if (!IsValid(LoreInteraction) || LoreInteraction->IsBeingDestroyed() || !IsValid(LoreData) || !LoreData->WidgetClass)
		return false;

	ULMLoreInventorySubsystem* Inventory = UGameInstance::GetSubsystem<ULMLoreInventorySubsystem>(GetGameInstance());
	if (!Inventory || !OpenLoreScreen(LoreInteraction, LoreData))
		return false;

	// 카드의 열림 이벤트가 액터를 제거하더라도 열람에 성공한 원본은 남긴다.
	Inventory->CollectLore(LoreData);
	return true;
}

// 획득할 카드를 선택한 인벤토리가 열린 뒤 수집을 확정한다.
bool ALMPlayerController::CollectLoreCard(ULMLoreData* LoreData)
{
	// 재열람할 수 없는 카드나 종료 중인 플레이어는 원본 카드를 소비하지 않는다.
	if (!IsLocalPlayerController() || bIsEndingPlay || IsActorBeingDestroyed() || !IsValid(LoreData) || !LoreData->WidgetClass)
	{
		return false;
	}
	ULMLoreInventorySubsystem* Inventory = UGameInstance::GetSubsystem<ULMLoreInventorySubsystem>(GetGameInstance());
	const ALMPlayerCameraManager* Camera = Cast<ALMPlayerCameraManager>(PlayerCameraManager);
	if (!Inventory || bCinematicMode || (Camera && Camera->IsSequenceCameraActive()))
		return false;
	// 화면 준비에 실패하면 목록에 추가하거나 필드 카드를 소비하지 않는다.
	if (!OpenLoreScreen(nullptr, LoreData)) return false;
	Inventory->CollectLore(LoreData);
	// 이미 가진 원본도 해당 내용을 열며 수집 목록에는 중복 등록하지 않는다.
	return true;
}

// 플레이 입력을 받는 동안 수집 목록을 연다.
void ALMPlayerController::OpenLoreInventory()
{
	const ALMPlayerCameraManager* Camera = Cast<ALMPlayerCameraManager>(PlayerCameraManager);
	if (bCinematicMode || (Camera && Camera->IsSequenceCameraActive()))
		return;
	OpenLoreScreen();
}

// 로어 화면이 입력과 필요한 일시정지만 소유하도록 열기와 실패 정리를 묶는다.
bool ALMPlayerController::OpenLoreScreen(ULMInteractionComponent* LoreInteraction, ULMLoreData* LoreData)
{
	// 시작·종료 중인 QTE도 입력 소유권을 넘기지 않는다.
	if (QTEComponent->HasActiveQTE() || bHasQTEInputState)
		return false;

	// 다른 화면이 입력이나 카메라를 소유한 상태에서는 새 창을 열지 않는다.
	if (!IsLocalPlayerController() || IsActorBeingDestroyed() || bIsEndingPlay || IsPaused() || bIsChangingLoreWidget || ActiveLoreWidget || !ActiveLoreInteraction.IsExplicitlyNull() || bIsChangingHackingWidget || ActiveHackingWidget || !ActiveHackingSession.IsExplicitlyNull() || bChangingCubeView || ActiveCubePanel || !ActiveCubePuzzle.IsExplicitlyNull())
	{
		return false;
	}

	// 위젯 생성이나 일시정지 콜백에서 재진입한 요청을 구분한다.
	TGuardValue<bool> ChangingGuard(bIsChangingLoreWidget, true);
	bLoreCloseRequested = false;
	if (TryOpenLoreWidget(LoreInteraction, LoreData)) return true;

	// 열기 도중 취소되거나 실패하면 변경한 상태를 한 번만 복원한다.
	ClearLoreWidget();
	return false;
}

// 위젯을 등록하고 고정 기록만 일시정지한 뒤 로어 입력으로 전환한다.
bool ALMPlayerController::TryOpenLoreWidget(ULMInteractionComponent* LoreInteraction, ULMLoreData* LoreData)
{
	const TWeakObjectPtr<ULMInteractionComponent> RequestedInteraction(LoreInteraction);
	const TWeakObjectPtr<ULMLoreData> RequestedData(LoreData);
	const bool bReadInPlace = LoreInteraction != nullptr;
	const bool bHasLoreData = LoreData != nullptr;

	UClass* ScreenClass = bReadInPlace ? LoreData->WidgetClass.Get() : LoreInventoryWidgetClass.Get();
	if (!ScreenClass) return false;

	// 생성 콜백에서도 카드가 제거되면 현재 요청을 취소할 수 있게 대상을 먼저 기록한다.
	ActiveLoreInteraction = RequestedInteraction;
	TStrongObjectPtr<UUserWidget> NewWidget(CreateWidget<UUserWidget>(this, ScreenClass));

	// 생성 콜백에서 취소된 위젯도 같은 정리 경로에서 제거할 수 있게 보관한다.
	ActiveLoreWidget = NewWidget.Get();

	// 수집 화면은 카드 액터와 독립적이며, 고정 기록 장치만 대상의 수명도 확인한다.
	const auto IsRequestValid = [&]()
	{
		return !bLoreCloseRequested && !bIsEndingPlay && !IsActorBeingDestroyed()
			&& IsValid(NewWidget.Get()) && ActiveLoreWidget == NewWidget.Get() && NewWidget->GetOwningPlayer() == this
			&& (!bHasLoreData || RequestedData.IsValid())
			&& (!bReadInPlace || (RequestedInteraction.IsValid() && ActiveLoreInteraction == RequestedInteraction));
	};
	if (!IsRequestValid()) return false;

	if (bReadInPlace)
	{
		ULMLoreWidget* Detail = CastChecked<ULMLoreWidget>(NewWidget.Get());
		if (!Detail->InitializeLore(RequestedData.Get(), FLMOnLoreWidgetClosed::CreateUObject(this, &ThisClass::CloseLoreWidget)))
			return false;
	}
	else if (!CastChecked<ULMLoreInventoryWidget>(NewWidget.Get())->InitializeInventory(RequestedData.Get()))
		return false;

	// 준비를 마친 위젯만 화면에 등록하고, 등록 중 취소되면 일시정지하지 않는다.
	const auto IsSameLoreRequest = [&]() { return IsRequestValid() && NewWidget->IsInViewport(); };
	if (!NewWidget->AddToPlayerScreen(10) || !IsSameLoreRequest())
		return false;

	// 실패하거나 도중에 닫혀도 이 창이 바꾼 상태만 복원한다.
	bMouseCursorBeforeLore = bShowMouseCursor;
	bHasLoreInputState = true;
	// 인벤토리는 게임 시간과 배경음을 유지하고 고정 기록 장치만 월드를 멈춘다.
	bPausedByLore = bReadInPlace && SetPause(true);
	if ((bReadInPlace && (!bPausedByLore || !IsPaused())) || !IsSameLoreRequest())
	{
		return false;
	}

	// 능력 취소 콜백에서 요청이 취소됐다면 UI 입력으로 전환하지 않는다.
	FlushPressedKeys();
	if (!IsSameLoreRequest()) return false;

	// 입력 전환을 마친 뒤에도 같은 창이 남아 있어야 열기에 성공한 것이다.
	bShowMouseCursor = true;
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(NewWidget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	return IsSameLoreRequest();
}

// 현재 창에서 발생한 닫기 요청만 받아 세션을 정리한다.
void ALMPlayerController::CloseLoreWidget(UUserWidget* SourceWidget, bool bClosedByPlayer)
{
	if (!IsValid(SourceWidget) || ActiveLoreWidget != SourceWidget)
	{
		return;
	}
	// 정리하면서 지워지는 열람 장치를 보관하고, 조작권을 복원한 뒤에만 후속 연출을 허용한다.
	const TWeakObjectPtr<ULMInteractionComponent> ClosedReader = ActiveLoreInteraction;
	ReleaseLoreWidget();
	if (bClosedByPlayer && ClosedReader.IsValid() && !bIsChangingLoreWidget && !bIsEndingPlay && GetWorld() && !GetWorld()->bIsTearingDown)
		ClosedReader->OnLoreReadClosed.Broadcast();
}

// 대상 종료 시 동일한 대상이 연 창만 닫는다.
void ALMPlayerController::CloseLoreFor(ULMInteractionComponent* LoreInteraction)
{
	if (!LoreInteraction) return;
	const TWeakObjectPtr<ULMInteractionComponent> RequestedInteraction(LoreInteraction);
	if (!ActiveLoreInteraction.HasSameIndexAndSerialNumber(RequestedInteraction))
	{
		return;
	}
	ReleaseLoreWidget();
}

// 현재 로어 창을 닫되 열기 도중에는 실제 제거를 미룬다.
void ALMPlayerController::ReleaseLoreWidget()
{
	if (bIsChangingLoreWidget)
	{
		// 액터가 없는 목록도 열기 도중 닫힐 수 있어 화면 제거는 실패 경로에 맡긴다.
		bLoreCloseRequested = true;
		return;
	}

	TGuardValue<bool> ChangingGuard(bIsChangingLoreWidget, true);
	ClearLoreWidget();
}

// 화면과 대상 참조를 해제하고 이 창이 바꾼 입력과 일시정지를 복원한다.
void ALMPlayerController::ClearLoreWidget()
{
	TStrongObjectPtr<UUserWidget> ClosingWidget(ActiveLoreWidget.Get());

	// 위젯 제거 콜백이 다시 닫기를 요청해도 같은 창을 두 번 정리하지 않는다.
	ActiveLoreWidget = nullptr;
	ActiveLoreInteraction.Reset();
	if (IsValid(ClosingWidget.Get()))
	{
		if (ULMLoreWidget* Detail = Cast<ULMLoreWidget>(ClosingWidget.Get()))
			Detail->ClearLore();
		ClosingWidget->RemoveFromParent();
	}
	RestoreLoreInput();
}

// 로어 창이 확보한 입력 상태와 일시정지를 한 번만 복원한다.
void ALMPlayerController::RestoreLoreInput()
{
	if (!bHasLoreInputState) return;

	const bool bReleasePause = bPausedByLore;
	const bool bRestoreCursor = bMouseCursorBeforeLore;
	// 복원 과정의 콜백이 다시 정리해도 같은 상태를 두 번 복원하지 않는다.
	bHasLoreInputState = false;
	bPausedByLore = false;
	FlushPressedKeys();
	bShowMouseCursor = bRestoreCursor;

	if (GetWorld())
	{
		SetInputMode(FInputModeGameOnly());
		if (bReleasePause && IsPaused())
			SetPause(false);
	}
}

/** 현재 PlayerState가 소유한 프로젝트 ASC를 반환한다. */
ULMAbilitySystemComponent* ALMPlayerController::GetLMAbilitySystemComponent() const
{
	const ALMPlayerState* State = GetPlayerState<ALMPlayerState>();

	return State
		? Cast<ULMAbilitySystemComponent>(State->GetAbilitySystemComponent())
		: nullptr;
}

/** 설정 애셋의 각 입력을 시작·해제·취소 처리 함수에 연결한다. */
void ALMPlayerController::BindAbilityInputs()
{
	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent);

	if (!ensureMsgf(EnhancedInput, TEXT("LMPlayerController requires EnhancedInputComponent.")))
	{
		return;
	}

	if (!ensureMsgf(InputConfig, TEXT("Assign InputConfig in the PlayerController Blueprint.")))
	{
		return;
	}

	for (const FLMAbilityInputBinding& Binding : InputConfig->AbilityInputs)
	{
		if (!Binding.InputAction || !Binding.InputTag.IsValid())
		{
			continue;
		}

		// 정상 해제와 입력 취소를 구분하여 홀드 판정이 잘못 확정되지 않게 한다.
		EnhancedInput->BindAction(Binding.InputAction, ETriggerEvent::Started, this, &ThisClass::OnAbilityInputPressed, Binding.InputTag);
		EnhancedInput->BindAction(Binding.InputAction, ETriggerEvent::Completed, this, &ThisClass::OnAbilityInputReleased, Binding.InputTag);
		EnhancedInput->BindAction(Binding.InputAction, ETriggerEvent::Canceled, this, &ThisClass::OnAbilityInputCanceled, Binding.InputTag);
	}
}

/** 입력 시작을 해당 입력 태그와 함께 ASC에 전달한다. */
void ALMPlayerController::OnAbilityInputPressed(FGameplayTag InputTag)
{
	// 완료 콜백에서 다음 장면으로 넘어가도 같은 입력을 일반 공격에 재사용하지 않는다.
	const bool bUsedByQTE = QTEComponent->HasActiveQTE();
	QTEComponent->SubmitButtonPress(InputTag);
	if (bUsedByQTE) return;

	if (ULMAbilitySystemComponent* ASC = GetLMAbilitySystemComponent())
	{
		// 쿨타임 중에 들어온 V키 입력만 HUD에 알린다.
		if (UserHUD && InputTag == LMGameplayTags::InputTag_Scan)
			UserHUD->ShowScanRetry();
		ASC->AbilityInputTagPressed(InputTag);
	}
}

/** 정상적인 입력 해제를 ASC에 전달한다. */
void ALMPlayerController::OnAbilityInputReleased(FGameplayTag InputTag)
{
	// 완료 콜백에서 다음 장면으로 넘어가도 같은 입력을 일반 공격에 재사용하지 않는다.
	const bool bUsedByQTE = QTEComponent->HasActiveQTE();
	QTEComponent->SubmitButtonRelease(InputTag);
	if (bUsedByQTE) return;

	if (ULMAbilitySystemComponent* ASC = GetLMAbilitySystemComponent())
	{
		ASC->AbilityInputTagReleased(InputTag);
	}
}

/** 중단된 입력을 정상 해제와 구분하여 ASC에 전달한다. */
void ALMPlayerController::OnAbilityInputCanceled(FGameplayTag InputTag)
{
	const bool bUsedByQTE = QTEComponent->HasActiveQTE();
	QTEComponent->SubmitButtonRelease(InputTag);
	if (bUsedByQTE) return;

	if (ULMAbilitySystemComponent* ASC = GetLMAbilitySystemComponent())
	{
		ASC->AbilityInputTagCanceled(InputTag);
	}
}

/** 이번 프레임에 수집된 능력 입력 ASC에서 처리한다. */
void ALMPlayerController::PostProcessInput(const float DeltaTime, const bool bGamePaused)
{
	UpdateDodgeSlow();
	UpdateParryFeedback();
	if (ULMAbilitySystemComponent* ASC = GetLMAbilitySystemComponent())
	{
		ASC->ProcessAbilityInput(bGamePaused);
	}

	Super::PostProcessInput(DeltaTime, bGamePaused);
}

/** UI 전환 등으로 중단된 능력 입력을 취소한다. */
// 입력이 중단되는 UI 전환에서 능력 입력과 이전 포커스 표시를 정리한다.
void ALMPlayerController::CancelAbilityInput()
{
	ClearCombatFeedback();
	ClearFocus();

	if (ULMAbilitySystemComponent* ASC = GetLMAbilitySystemComponent())
		ASC->ClearAbilityInput();
}

/** 키 초기화를 정상적인 버튼 해제로 해석하지 않도록 먼저 능력 입력을 취소한다. */
void ALMPlayerController::FlushPressedKeys()
{
	QTEComponent->ResetInputState();
	CancelAbilityInput();

	Super::FlushPressedKeys();
}

// 이번 프레임 카메라 → 대상 검색 → 표식 위치 갱신 순서를 만든다.
void ALMPlayerController::UpdateCameraManager(float DeltaSeconds)
{
	// 부모 함수가 PlayerCameraManager의 카메라 위치·회전 등을 갱신한다.
	// 검색보다 먼저 호출해야 이번 프레임 카메라로 후보를 판단할 수 있다.
	Super::UpdateCameraManager(DeltaSeconds);

	if (bIsEndingPlay) return;
	
	// 원래 캐릭터나 퍼즐을 잃으면 Ready 대기 중에도 즉시 정리한다.
	if (!bChangingCubeView && !ActiveCubePuzzle.IsExplicitlyNull())
	{
		ALMCubeRoomPuzzle* CurrentPuzzle = ActiveCubePuzzle.Get();
		ALMPlayerCharacter* Body = CubeBody.Get();

		if (!IsValid(CurrentPuzzle) || !CurrentPuzzle->CanStayOpen() || !IsValid(Body) || Body != GetPawn() || !Body->IsAliveForCombat() || !IsCubePuzzleActive(CurrentPuzzle))
		{
			if (IsValid(CurrentPuzzle))
				CurrentPuzzle->ClosePuzzle();

			ReleaseCubeView();
		}
	}

	// 구독 중인 Task의 UpdateFocus가 호출되고 Controller의 후보·선택이 교체된다.
	OnFocusFrame.Broadcast();

	// 검색 결과가 반영된 다음 현재 선택의 표식 위치를 갱신한다.
	// 선택이 그대로여도 카메라나 대상이 움직일 수 있으므로 매 프레임 호출한다.
	if (UserHUD)
		UserHUD->UpdateFocusMarker(GetFocusTarget(), IsLockOn());
}

// 게임이 멈추면 카메라 갱신도 멈출 수 있으므로 여기서 표식까지 비운다.
bool ALMPlayerController::SetPause(bool bPause, FCanUnpause CanUnpauseDelegate)
{
	// 실제 일시정지 처리는 기존 엔진 함수에 맡기고 성공 여부를 받는다.
	const bool bSucceeded = Super::SetPause(bPause, CanUnpauseDelegate);
	if (bSucceeded)
		OnRegenStateChanged.Broadcast();

	// 일시정지 요청이 성공했을 때만 즉시 목록·선택·표식을 비운다.
	if (bPause && bSucceeded)
	{
		ClearCombatFeedback();
		QTEComponent->ResetInputState();
		ClearFocus();
	}

	return bSucceeded;
}

// 현재 화면이 플레이어 캐릭터의 일반 플레이 화면인지 확인한다.
bool ALMPlayerController::CanUpdateFocus() const
{
	if (bIsEndingPlay) return false;
	if (!IsLocalPlayerController()) return false;
	if (IsPaused()) return false;

	// 검색 원점과 화면 투영을 얻을 캐릭터·카메라가 모두 필요하다.
	if (!IsValid(GetPawn()) || !IsValid(PlayerCameraManager))
		return false;

	// 해킹 위젯이 있거나 생성·제거 중이면 일반 플레이 표식을 표시하지 않는다.
	if (IsValid(ActiveHackingWidget) || bIsChangingHackingWidget)
		return false;
	
	// 카메라 블렌드가 끝나기 전에도 일반 플레이 포커스가 켜지지 않게 한다.
	if (bChangingCubeView || !ActiveCubePuzzle.IsExplicitlyNull() || ActiveCubePanel)
		return false;

	// 다른 Actor를 보는 카메라로 전환된 동안에는 일반 플레이 포커스를 멈춘다.
	if (GetViewTarget() != GetPawn()) return false;

	const ALMPlayerCameraManager* Camera = Cast<ALMPlayerCameraManager>(PlayerCameraManager);

	// 기존 CameraManager가 재생 중인 시퀀스 연출도 같은 방식으로 제외한다.
	if (Camera && Camera->IsSequenceCameraActive())
		return false;

	return true;
}

// 저장된 약한 참조에서 현재 사용할 수 있는 선택 Actor만 반환한다.
AActor* ALMPlayerController::GetFocusTarget() const
{
	AActor* Target = FocusTarget.Get();

	// 삭제됐거나 파괴 처리가 시작된 Actor를 다른 기능이 사용하지 않게 한다.
	if (!IsValid(Target) || Target->IsActorBeingDestroyed())
		return nullptr;

	return Target;
}

// 내부 후보 배열을 직접 노출하지 않고 유효한 Actor만 담은 복사본을 반환한다.
TArray<AActor*> ALMPlayerController::GetFocusCandidates() const
{
	TArray<AActor*> Result;
	Result.Reserve(FocusCandidates.Num());

	for (const TWeakObjectPtr<AActor>& Candidate : FocusCandidates)
	{
		AActor* Target = Candidate.Get();

		// 검색 이후 삭제된 Actor가 있을 수 있으므로 조회할 때도 확인한다.
		if (IsValid(Target) && !Target->IsActorBeingDestroyed())
			Result.Add(Target);
	}

	return Result;
}

// 새 후보와 새 선택을 모두 저장한 뒤 선택 변경 알림을 보낸다.
void ALMPlayerController::SetFocusResult(const TArray<TWeakObjectPtr<AActor>>& _FocusCandidates, AActor* _FocusTarget)
{
	// 갱신 전후에 선택이 달라졌는지 비교하기 위해 이전 약한 참조를 보관한다.
	const TWeakObjectPtr<AActor> PreviousTarget = FocusTarget;

	// 이번 검색 결과로 교체하므로 이전 배열에 계속 추가하지 않는다.
	FocusCandidates.Reset();

	for (const TWeakObjectPtr<AActor>& Candidate : _FocusCandidates)
	{
		AActor* Target = Candidate.Get();

		// 이미 파괴된 Actor는 저장하지 않고 같은 Actor가 중복 전달돼도 한 번만 넣는다.
		if (IsValid(Target) && !Target->IsActorBeingDestroyed())
			FocusCandidates.AddUnique(Target);
	}

	// 이전 선택을 먼저 지우고 이번 검색에서 반환한 대상만 다시 선택한다.
	FocusTarget.Reset();
	
	// 화면 밖 예외는 기존 수동 대상에만 적용하여 보이지 않는 새 적으로 전환하지 않는다.
	const TWeakObjectPtr<AActor> NewTarget(_FocusTarget);
	const bool bKeepLockTarget = bLockOn && NewTarget == PreviousTarget;
	if (IsValid(_FocusTarget) && !_FocusTarget->IsActorBeingDestroyed() && (FocusCandidates.Contains(NewTarget) || bKeepLockTarget))
		FocusTarget = NewTarget;

	// 수동 고정 대상을 잃으면 새 자동 선정 결과가 있어도 고정 상태는 다시 켜지지 않는다.
	if (bLockOn && !CanLockTarget(FocusTarget.Get()))
	{
		StopLockOn();
		if (!FocusCandidates.Contains(FocusTarget))
			FocusTarget.Reset();
	}

	// 공격 보조 대상의 상실이 카메라의 자동 선정을 지우지 않게 별도로 검증한다.
	if (IsAttackFocusActive())
	{
		if (CanChangeAttackTarget())
		{
			// 특수 스킬의 복귀 대상·이번 타의 이동 방향은 유지하고 포커스 보조 대상만 갱신한다.
			AttackFocusTarget = CanLockTarget(FocusTarget.Get()) ? FocusTarget : TWeakObjectPtr<AActor>();
		}
		else if (!CanLockTarget(AttackFocusTarget.Get()))
			AttackFocusTarget.Reset();
	}
	else
	{
		AttackFocusOwner.Reset();
		AttackFocusTarget.Reset();
	}

	// 화면 밖 예외는 유효한 수동 락온 한 명뿐이며 일반 공격 대상의 범위는 넓히지 않는다.
	checkSlow(!FocusTarget.IsValid() || FocusCandidates.Contains(FocusTarget) || (bLockOn && CanLockTarget(FocusTarget.Get())));
	checkSlow(!AttackFocusTarget.IsValid() || CanLockTarget(AttackFocusTarget.Get()));

	// Get() 결과만 비교하면 파괴된 이전 대상과 새 nullptr이 같아 보일 수 있다.
	// 약한 참조 자체를 비교해 그 경우에도 선택 해제 알림을 보낸다.
	if (PreviousTarget != FocusTarget)
		OnFocusChanged.Broadcast(FocusTarget.Get());
}

// 대상이 없는 검색 결과를 저장하고 화면에 남아 있는 표식을 숨긴다.
void ALMPlayerController::ClearFocus()
{
	StopLockOn();
	const TArray<TWeakObjectPtr<AActor>> EmptyCandidates;

	// 빈 목록과 nullptr도 같은 갱신 함수를 사용해 변경 알림 규칙을 유지한다.
	SetFocusResult(EmptyCandidates, nullptr);

	// 일시정지나 종료 중에는 다음 카메라 프레임이 없을 수 있어 즉시 숨긴다.
	if (UserHUD)
		UserHUD->UpdateFocusMarker(nullptr);
}

// 이번 공격의 보조 대상을 등록하되 사용자의 유효한 수동 선택은 덮어쓰지 않는다.
void ALMPlayerController::BeginAttackFocus(UGameplayAbility* _AttackFocusOwner, AActor* _AttackFocusTarget)
{
    if (!IsValid(_AttackFocusOwner) || !_AttackFocusOwner->IsActive() || _AttackFocusOwner->GetAvatarActorFromActorInfo() != GetPawn())
    {
        return;
    }

    // nullptr도 저장하여 대상 없이 시작한 평타가 도중에 다른 적에게 접근하지 않게 한다.
    AttackFocusOwner = _AttackFocusOwner;
    AttackFocusTarget = CanLockTarget(_AttackFocusTarget) ? _AttackFocusTarget : nullptr;

    // 접근할 수 없었던 공격이 유효한 락온이나 일반 포커스까지 지우지 않게 한다.
    if (!bLockOn && AttackFocusTarget.IsValid())
    {
        const TArray<TWeakObjectPtr<AActor>> SavedCandidates = FocusCandidates;
        SetFocusResult(SavedCandidates, AttackFocusTarget.Get());
    }
}

// 자신이 시작한 공격의 보관 상태만 해제하고, 일반 포커스 선정은 다음 Task 갱신에 맡긴다.
void ALMPlayerController::EndAttackFocus(const UGameplayAbility* _AttackFocusOwner)
{
    if (!_AttackFocusOwner) return;
    if (AttackFocusOwner.Get() != _AttackFocusOwner) return;

    AttackFocusOwner.Reset();
    AttackFocusTarget.Reset();
}

// 이미 끝난 GA나 다른 캐릭터의 GA를 공격 중인 상태로 취급하지 않는다.
bool ALMPlayerController::IsAttackFocusActive() const
{
    const UGameplayAbility* OwnerAbility = AttackFocusOwner.Get();

    return OwnerAbility && OwnerAbility->IsActive() && OwnerAbility->GetAvatarActorFromActorInfo() == GetPawn();
}

// 기존 특수 상태 태그로 재선정 정책을 구분하고 별도 태그나 컴포넌트는 만들지 않는다.
bool ALMPlayerController::CanChangeAttackTarget() const
{
    const ULMAbilitySystemComponent* ASC = GetLMAbilitySystemComponent();
    return IsAttackFocusActive() && ASC && ASC->HasMatchingGameplayTag(LMGameplayTags::State_Attack_Special);
}

// 현재 수동 선택과 달라도 유효한 이번 타의 적은 기존 접근 보조에 제공한다.
AActor* ALMPlayerController::GetAttackFocusTarget() const
{
    if (!IsAttackFocusActive()) return nullptr;
    AActor* Target = AttackFocusTarget.Get();
    return CanLockTarget(Target) ? Target : nullptr;
}

// Actor 참조와 별도로 보관한 수동 고정 여부를 반환한다.
bool ALMPlayerController::IsLockOn() const
{
    return bLockOn;
}

// 대상 선정 중에도 재귀 검색 없이 수동 고정만 해제한다.
void ALMPlayerController::StopLockOn()
{
    bLockOn = false;
}

// 휠 클릭과 회전에 같은 생존·입력 차단 규칙을 적용한다.
bool ALMPlayerController::CanUseFocusInput() const
{
    const ALMBaseCharacter* PlayerCharacter = Cast<ALMBaseCharacter>(GetPawn());
    const ULMAbilitySystemComponent* ASC = GetLMAbilitySystemComponent();
    return CanUpdateFocus() && PlayerCharacter && PlayerCharacter->IsAliveForCombat() && ASC && !ASC->HasMatchingGameplayTag(LMGameplayTags::State_Input_Blocked);
}

// 전투 가능한 적 중 화면 안 후보 또는 현재 수동으로 고정한 대상만 허용한다.
bool ALMPlayerController::CanLockTarget(AActor* Target) const
{
    if (!CanUpdateFocus() || !IsValid(Target)) return false;
    const ALMBaseCharacter* PlayerCharacter = Cast<ALMBaseCharacter>(GetPawn());
    const ALMBaseCharacter* Enemy = Cast<ALMBaseCharacter>(Target);
    const ULMTargetComponent* Point = Target->FindComponentByClass<ULMTargetComponent>();
    if (!PlayerCharacter || !Enemy || Target->IsActorBeingDestroyed())
    {
        return false;
    }

    // 카메라·공격 보조가 이미 유지한 락온을 화면 이탈만으로 다시 해제하지 않게 한다.
    if (!FocusCandidates.Contains(TWeakObjectPtr<AActor>(Target)) && !(bLockOn && FocusTarget.Get() == Target))
    {
        return false;
    }

    return Point && Point->CanFocus() && !Target->IsHidden() && Enemy->CanBeAttackTargetFor(PlayerCharacter);
}

// 감지된 적을 화면 좌표로 비교하여 배열 순서와 관계없이 원하는 방향의 적을 고른다.
AActor* ALMPlayerController::FindLockTarget(int32 Direction) const
{
    int32 Width = 0;
    int32 Height = 0;
    GetViewportSize(Width, Height);
    if (Width <= 0 || Height <= 0) return nullptr;

    FVector2D Origin(Width * 0.5, Height * 0.5);
    AActor* CurrentTarget = GetFocusTarget();
    if (Direction != 0 && (!CurrentTarget || !ProjectWorldLocationToScreen(ULMTargetQueryLibrary::GetFocusPoint(CurrentTarget), Origin, false)))
    {
        return nullptr;
    }

    AActor* BestTarget = nullptr;
    double BestScore = TNumericLimits<double>::Max();
    for (const TWeakObjectPtr<AActor>& Candidate : FocusCandidates)
    {
        AActor* Target = Candidate.Get();
        if (!CanLockTarget(Target)) continue;
        if (Direction != 0 && Target == CurrentTarget) continue;

        FVector2D ScreenPoint;
        if (!ProjectWorldLocationToScreen(ULMTargetQueryLibrary::GetFocusPoint(Target), ScreenPoint, false))
            continue;

        const FVector2D Offset = ScreenPoint - Origin;
        if (Direction != 0 && Offset.X * Direction <= 1.0)
            continue;

        const double Score = Offset.SizeSquared();
        if (Score < BestScore)
        {
            BestScore = Score;
            BestTarget = Target;
        }
    }

    return BestTarget;
}

// 입력 직전 후보를 갱신하고 사용자가 클릭했을 때만 수동 고정을 시작한다.
void ALMPlayerController::ToggleLockOn()
{
	// 사망·일시정지·UI 입력 차단 등으로 사용할 수 없으면 처리하지 않는다.
	if (!CanUseFocusInput()) return;

	// 이미 고정 중이면 고정을 풀고 기존 오토포커싱에 즉시 갱신을 요청한다.
	if (bLockOn)
	{
		StopLockOn();
		OnFocusFrame.Broadcast();
		return;
	}

	// 기존 오토포커싱 Task를 호출하여 클릭 순간의 최신 후보를 확인한다.
	OnFocusFrame.Broadcast();

	// 갱신 중 UI가 열리거나 플레이어가 사망했을 수 있으므로 다시 검사한다.
	if (!CanUseFocusInput()) return;

	// 현재 포커스가 적이면 사용하고, 그렇지 않으면 화면 중앙에 가까운 적을 찾는다.
	AActor* Target = GetFocusTarget();
	if (!CanLockTarget(Target))
		Target = FindLockTarget(0);
	if (!Target) return;

	// SetFocusResult가 내부 목록을 교체하므로 전달할 후보를 먼저 복사한다.
	const TArray<TWeakObjectPtr<AActor>> SavedCandidates = FocusCandidates;

	// 사용자의 클릭으로만 수동 고정 상태를 시작한다.
	bLockOn = true;
	SetFocusResult(SavedCandidates, Target);
}

// 고정 대상이 아직 유효할 때만 최신 후보에서 화면상 이전·다음 적으로 전환한다.
void ALMPlayerController::SwitchLockTarget(int32 Direction)
{
    if (!bLockOn || !CanUseFocusInput()) return;
    OnFocusFrame.Broadcast();
    if (!bLockOn || !CanUseFocusInput()) return;

    AActor* Target = FindLockTarget(Direction);
    if (!Target) return;

    const TArray<TWeakObjectPtr<AActor>> SavedCandidates = FocusCandidates;
    SetFocusResult(SavedCandidates, Target);
}

// 락온 전환·상호작용 선택·줌 중 하나만 한 번의 휠 입력을 사용하게 한다.
bool ALMPlayerController::HandleMouseWheel(float WheelInput)
{
    if (!FMath::IsFinite(WheelInput)) return true;
    if (FMath::IsNearlyZero(WheelInput)) return true;
    if (!CanUseFocusInput()) return true;

    const int32 Direction = WheelInput > 0.0f ? -1 : 1;
    if (bLockOn)
    {
        SwitchLockTarget(Direction);
        return true;
    }

    // 상호작용 목록이 비었으면 캐릭터의 기존 줌으로 입력을 넘긴다.
    return InteractionHUD && InteractionHUD->MoveSelection(Direction);
}

// 현재 요청이 소유한 화면이 뷰포트에 등록됐는지 확인한다.
bool ALMPlayerController::IsCubePuzzleActive(const ALMCubeRoomPuzzle* Puzzle) const
{
	return IsValid(Puzzle) && ActiveCubePuzzle.Get() == Puzzle && IsValid(ActiveCubePanel) && ActiveCubePanel->IsInViewport();
}

// 해킹과 중복되지 않게 화면을 열고 프로젝트 입력을 정리한다.
bool ALMPlayerController::OpenCubePuzzle(ALMCubeRoomPuzzle* Puzzle, ACameraActor* Camera)
{
	// 시작·종료 중인 QTE도 입력 소유권을 넘기지 않는다.
	if (QTEComponent->HasActiveQTE() || bHasQTEInputState)
		return false;

    if (!IsLocalPlayerController() || IsActorBeingDestroyed() || bIsEndingPlay || IsPaused() || bChangingCubeView || bIsChangingHackingWidget || bIsChangingLoreWidget || ActiveLoreWidget || !ActiveLoreInteraction.IsExplicitlyNull() || !ActiveCubePuzzle.IsExplicitlyNull() || ActiveCubePanel || !ActiveHackingSession.IsExplicitlyNull() || ActiveHackingWidget)
    {
        return false;
    }

    ALMPlayerCharacter* Body = Cast<ALMPlayerCharacter>(GetPawn());
    ALMPlayerCameraManager* ViewManager = Cast<ALMPlayerCameraManager>(PlayerCameraManager);

    if (!IsValid(Puzzle) || !Puzzle->CanStayOpen() || !IsValid(Camera) || !IsValid(ViewManager) || !CubePanelClass || !IsValid(Body) || !Body->IsAliveForCombat() || Body->GetCharacterMovement()->MovementMode != MOVE_Walking)
    {
        return false;
    }

    const TWeakObjectPtr<ALMCubeRoomPuzzle> OpeningPuzzle(Puzzle);
    const TWeakObjectPtr<ALMPlayerCharacter> OpeningBody(Body);

    TStrongObjectPtr<ULMCubePanel> NewPanel(nullptr);
    bool bOpened = false;

    {
        TGuardValue<bool> ChangeGuard(bChangingCubeView, true);

        ActiveCubePuzzle = OpeningPuzzle;
        CubeBody = OpeningBody;

        // BP 생성·표시와 GAS 취소 콜백 이후 같은 요청인지 다시 검사한다.
        const auto IsRequestCurrent = [this, &OpeningPuzzle, &OpeningBody]()
        {
            return !bIsEndingPlay && !IsActorBeingDestroyed() && OpeningPuzzle.IsValid() && OpeningPuzzle->CanStayOpen() && ActiveCubePuzzle == OpeningPuzzle && OpeningBody.IsValid() && GetPawn() == OpeningBody.Get() && OpeningBody->IsAliveForCombat();
        };

        do
        {
            NewPanel.Reset(CreateWidget<ULMCubePanel>(this, CubePanelClass));

            if (!IsValid(NewPanel.Get()) || !IsRequestCurrent()) break;

            ActiveCubePanel = NewPanel.Get();
            NewPanel->OpenFor(Puzzle, InteractionHUD);

            if (!NewPanel->AddToPlayerScreen(100) || !IsRequestCurrent() || !NewPanel->HasCubeView()) break;

            // 기존 카메라 연출의 종료 복귀를 먼저 끝내고 복귀 시점을 저장한다.
            ViewManager->StopCameraEffect();

            if (!IsRequestCurrent()) break;

            CubeOldView = GetViewTarget();
            bCubeOldCursor = bShowMouseCursor;
            bHasCubeInput = true;

            SetIgnoreMoveInput(true);
            SetIgnoreLookInput(true);

            // 프로젝트의 능력 입력 취소도 함께 수행된다.
            FlushPressedKeys();

            if (!IsRequestCurrent()) break;

            Body->CancelMoveInput();
            Body->CancelPendingJump();

            if (!IsRequestCurrent() || !Body->UsesFreeMovement() || Body->HasAnyRootMotion()) break;
            if (Body->GetCharacterMovement()->MovementMode != MOVE_Walking) break;

            Body->GetCharacterMovement()->StopMovementImmediately();

            bCubeMovementHeld = true;
            Body->GetCharacterMovement()->DisableMovement();

            if (!IsRequestCurrent()) break;

            FInputModeUIOnly Mode;
            Mode.SetWidgetToFocus(NewPanel->TakeWidget());
            SetInputMode(Mode);

            if (!IsRequestCurrent()) break;

            bShowMouseCursor = false;
            NewPanel->SetUserFocus(this);

            if (!IsRequestCurrent()) break;

            SetViewTargetWithBlend(Camera, CubeBlendTime, VTBlend_Cubic);

            bOpened = IsRequestCurrent() && IsCubePuzzleActive(Puzzle);
        } while (false);
    }

    if (!bOpened)
    {
        // 생성 중 취소는 콜백을 빠져나온 여기에서 한 번만 정리한다.
        ReleaseCubeView();

        if (IsValid(NewPanel.Get()))
        {
            NewPanel->ClearPuzzle();
            NewPanel->RemoveFromParent();
        }
    }

    return bOpened;
}

// 다른 퍼즐의 늦은 종료 요청이 현재 화면을 닫지 않게 한다.
void ALMPlayerController::CloseCubePuzzle(ALMCubeRoomPuzzle* Puzzle)
{
    if (!Puzzle) return;

    const TWeakObjectPtr<ALMCubeRoomPuzzle> ClosingPuzzle(Puzzle);

    if (!ActiveCubePuzzle.HasSameIndexAndSerialNumber(ClosingPuzzle)) return;

    ReleaseCubeView();
}

// 활성 화면에만 상태를 보내고 UMG 배치나 문구에는 관여하지 않는다.
void ALMPlayerController::RefreshCubePanel(ALMCubeRoomPuzzle* Puzzle)
{
    if (IsCubePuzzleActive(Puzzle))
        ActiveCubePanel->RefreshView();
}

// 중복 정리와 사망 후 이동 재활성화를 막으면서 원래 플레이로 돌아간다.
void ALMPlayerController::ReleaseCubeView()
{
    ActiveCubePuzzle.Reset();

    if (bChangingCubeView) return;

    TGuardValue<bool> ChangeGuard(bChangingCubeView, true);
    TStrongObjectPtr<ULMCubePanel> ClosingPanel(ActiveCubePanel.Get());

    const TWeakObjectPtr<ALMPlayerCharacter> ClosingBody = CubeBody;
    const TWeakObjectPtr<AActor> ReturnView = CubeOldView;

    const bool bReleaseInput = bHasCubeInput;
    const bool bReleaseMovement = bCubeMovementHeld;
    const bool bReturnCursor = bCubeOldCursor;

    // BP Destruct나 입력 취소가 재진입하기 전에 소유 정보를 비운다.
    ActiveCubePanel = nullptr;
    CubeBody.Reset();
    CubeOldView.Reset();

    bHasCubeInput = false;
    bCubeMovementHeld = false;

    if (IsValid(ClosingPanel.Get()))
    {
        ClosingPanel->ClearPuzzle();
        ClosingPanel->RemoveFromParent();
    }

    ALMPlayerCharacter* Body = ClosingBody.Get();

    if (bReleaseMovement && IsValid(Body) && Body->IsAliveForCombat() && Body->UsesFreeMovement() && Body->GetCharacterMovement()->MovementMode == MOVE_None)
    {
        Body->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    }

    if (!bReleaseInput) return;

    SetIgnoreMoveInput(false);
    SetIgnoreLookInput(false);

    FlushPressedKeys();
    bShowMouseCursor = bReturnCursor;
    SetInputMode(FInputModeGameOnly());

    if (bIsEndingPlay || IsActorBeingDestroyed()) return;

    AActor* ViewTarget = ReturnView.Get();

    if (!IsValid(ViewTarget) || ViewTarget->IsActorBeingDestroyed() || (ViewTarget == Body && Body != GetPawn()))
        ViewTarget = GetPawn();

    if (IsValid(ViewTarget))
        SetViewTargetWithBlend(ViewTarget, CubeBlendTime, VTBlend_Cubic);
}

// 다른 장면에서도 컨트롤러에 이미 있는 판정을 사용한다.
ULMQTEComponent* ALMPlayerController::GetQTEComponent() const
{
	return QTEComponent;
}

// 하드코딩한 Q 대신 현재 매핑의 실제 키 표시명을 얻는다.
FText ALMPlayerController::GetQTEInputText(FGameplayTag InputTag) const
{
	if (QTEComponent)
	{
		const FKey MashKey = QTEComponent->GetMashKey(InputTag);
		if (MashKey.IsValid()) return MashKey.GetDisplayName(false);
	}
	const TArray<FKey> Keys = GetQTEInputKeys(InputTag);
	if (Keys.IsEmpty()) return FText::GetEmpty();
	if (Keys[0] == EKeys::LeftMouseButton) return FText::AsCultureInvariant(TEXT("LMB"));
	return Keys[0].GetDisplayName(false);
}

// 같은 행동에 등록한 보조 키나 패드 버튼도 입력 안내와 같은 매핑에서 찾는다.
TArray<FKey> ALMPlayerController::GetQTEInputKeys(FGameplayTag InputTag) const
{
	TArray<FKey> MappedKeys;
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const UEnhancedInputLocalPlayerSubsystem* InputSystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!InputSystem || !InputConfig) return MappedKeys;
	for (const FLMAbilityInputBinding& Binding : InputConfig->AbilityInputs)
	{
		if (Binding.InputTag != InputTag || !Binding.InputAction) continue;
		for (const FKey& MappedKey : InputSystem->QueryKeysMappedToAction(Binding.InputAction))
			MappedKeys.AddUnique(MappedKey);
	}
	return MappedKeys;
}

// QTE는 시퀀스 안에서도 동작하지만 다른 조작 화면과는 함께 열지 않는다.
bool ALMPlayerController::CanStartQTE() const
{
	const ALMPlayerCharacter* PlayerBody = Cast<ALMPlayerCharacter>(GetPawn());
	return IsLocalPlayerController() && !IsActorBeingDestroyed() && !bIsEndingPlay && !IsPaused() && IsValid(PlayerBody) && PlayerBody->IsAliveForCombat()
		&& !bIsChangingHackingWidget && !bHasHackingInputState && !ActiveHackingWidget && ActiveHackingSession.IsExplicitlyNull()
		&& !bIsChangingLoreWidget && !bHasLoreInputState && !ActiveLoreWidget && ActiveLoreInteraction.IsExplicitlyNull()
		&& !bChangingCubeView && !bHasCubeInput && !ActiveCubePanel && ActiveCubePuzzle.IsExplicitlyNull();
}

// 월드를 멈추지 않고 QTE가 필요한 입력만 확보한다.
bool ALMPlayerController::BeginQTEInput(bool bDrag, UUserWidget* Widget)
{
	if (!CanStartQTE() || bHasQTEInputState || !IsValid(Widget) || Widget->GetOwningPlayer() != this)
		return false;

	bHasQTEInputState = true;
	OnRegenStateChanged.Broadcast();
	bMouseCursorBeforeQTE = bShowMouseCursor;
	bQTEChangedInputMode = bDrag;
	// FlushPressedKeys는 새 QTE도 취소하므로 기존 능력 큐만 비운다.
	CancelAbilityInput();
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);
	if (bDrag)
	{
		bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		// 포인터만 받아 기존 뷰포트의 키 초기화가 새 QTE를 취소하지 않게 한다.
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(InputMode);
	}
	return true;
}

// 연출 BP가 따로 확보한 잠금은 남기고 QTE 몫만 해제한다.
void ALMPlayerController::EndQTEInput()
{
	if (!bHasQTEInputState) return;
	const bool bRestoreGameInput = bQTEChangedInputMode;
	bHasQTEInputState = false;
	OnRegenStateChanged.Broadcast();
	bQTEChangedInputMode = false;
	SetIgnoreMoveInput(false);
	SetIgnoreLookInput(false);
	bShowMouseCursor = bMouseCursorBeforeQTE;
	if (bRestoreGameInput)
		SetInputMode(FInputModeGameOnly());
	CancelAbilityInput();
}
