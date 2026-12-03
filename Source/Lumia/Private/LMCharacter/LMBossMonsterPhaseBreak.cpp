#include "LMCharacter/LMBossMonsterCharacter.h"

#include "AIController.h"
#include "BrainComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LevelSequence.h"
#include "LevelSequencePlayer.h"
#include "LMAbilitySystem/LMAbilitySystemComponent.h"
#include "LMCamera/LMPlayerCameraManager.h"
#include "LMCharacter/LMPlayerCharacter.h"
#include "LMCombat/LMCombatAttributeSet.h"
#include "LMCombat/LMDodgeAbility.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "LMPlayer/LMPlayerController.h"
#include "LMQTE/LMQTEComponent.h"
#include "MovieScene.h"
#include "TimerManager.h"

namespace
{
	const FString BladeClashMarker(TEXT("BladeClash"));
	const FName BladeClashGate(*BladeClashMarker);
}

// 전환 연출에서 보스에 붙은 플레이어를 향해 보스가 계속 회전하는 것을 막는다.
void ALMBossMonsterCharacter::FaceRotation(FRotator NewControlRotation, float DeltaTime)
{
	if (bInPhaseBreak) return;
	Super::FaceRotation(NewControlRotation, DeltaTime);
}

// 첫 체력 소진 시 공격과 길찾기를 잠그고 실제 전투에 들어온 플레이어의 전환 연출을 준비한다.
void ALMBossMonsterCharacter::BeginPhaseBreak()
{
	if (!bCombatReady || bInPhaseBreak || bInPhaseTwo || !EncounterPlayer.IsValid()) return;
	// 종료 알림으로 다른 태스크가 즉시 진입해도 1페이즈 공격을 다시 열지 않는다.
	bInPhaseBreak = true;
	const UMovieScene* Scene = PhaseSequence ? PhaseSequence->GetMovieScene() : nullptr;
	bNeedsBladeClash = Scene && Scene->FindMarkedFrameByLabel(BladeClashMarker) != INDEX_NONE;
	ClearParryRhythm();
	EndParryGroggy();
	if (AAIController* BossController = Cast<AAIController>(GetController()))
	{
		if (UBrainComponent* BossBrain = BossController->FindComponentByClass<UBrainComponent>())
			BossBrain->StopLogic(TEXT("Sigillum phase one ended"));
		BossController->StopMovement();
	}
	StopMelee(MeleeRun);
	const FGameplayTagContainer AttackFilter(LMGameplayTags::Ability_Attack);
	BossASC->CancelAbilities(&AttackFilter);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();

	// 마지막 타격의 몽타주와 이동 예약이 입력 창이나 2페이즈까지 이어지지 않게 한다.
	ALMPlayerCharacter* Player = EncounterPlayer.Get();
	ALMPlayerController* InputController = Player ? Cast<ALMPlayerController>(Player->GetController()) : nullptr;
	if (IsValid(InputController) && Player->IsAliveForCombat())
	{
		if (UAbilitySystemComponent* PlayerSystem = Player->GetAbilitySystemComponent())
		{
			PlayerSystem->CancelAbilities(&AttackFilter);
			if (ULMDodgeAbility* Dodge = Cast<ULMDodgeAbility>(PlayerSystem->GetAnimatingAbility()))
				PlayerSystem->CancelAbilityHandle(Dodge->GetCurrentAbilitySpecHandle());
		}
		Player->CancelMoveInput();
		Player->CancelPendingJump();
		Player->GetCharacterMovement()->StopMovementImmediately();
	}
	// 패링 QTE의 위젯 또는 카메라 콜백 안에서 체력이 소진돼도 정리가 끝난 다음 장면을 시작한다.
	PhaseSequenceStartTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::StartPhaseSequence);
}

// Boss에는 이 몸체를, Player 역할이 있는 연출에는 실제 전투 중인 플레이어를 연결한다.
void ALMBossMonsterCharacter::StartPhaseSequence()
{
	if (!bInPhaseBreak) return;
	ALMPlayerCharacter* Player = EncounterPlayer.Get();
	ALMPlayerController* InputController = IsValid(Player) ? Cast<ALMPlayerController>(Player->GetController()) : nullptr;
	ALMPlayerCameraManager* Camera = IsValid(InputController) ? Cast<ALMPlayerCameraManager>(InputController->PlayerCameraManager) : nullptr;
	PhaseQTE = IsValid(InputController) ? InputController->GetQTEComponent() : nullptr;
	if (!PhaseSequence || !IsValid(Camera) || Camera->IsSequenceCameraActive() || !InputController->CanStartQTE() || !PhaseQTE.IsValid() || PhaseQTE->HasActiveQTE())
	{
		TryEnterPhaseTwo();
		return;
	}

	// 첫 프레임의 이벤트와 즉시 종료도 받도록 PlayBoundSequence 전에 구독한다.
	PhaseCamera = Camera;
	PhaseQTE->OnQTEFinished.AddUniqueDynamic(this, &ThisClass::HandlePhasePrompt);
	Camera->OnSequenceEnded.AddUniqueDynamic(this, &ThisClass::HandlePhaseSequenceEnded);
	if (UAbilitySystemComponent* PlayerSystem = Player->GetAbilitySystemComponent())
	{
		PhasePlayerAbilities = PlayerSystem;
		PlayerSystem->AddLooseGameplayTag(LMGameplayTags::State_Input_Blocked);
	}
	if (!bInPhaseBreak) return;

	static const FName BossRole(TEXT("Boss"));
	static const FName PlayerRole(TEXT("Player"));
	TMap<FName, AActor*> Bindings;
	Bindings.Add(BossRole, this);
	if (!PhaseSequence->FindBindingsByTag(PlayerRole).IsEmpty())
		Bindings.Add(PlayerRole, Player);
	if (!Camera->PlayBoundSequence(PhaseSequence, Bindings))
	{
		TryEnterPhaseTwo();
		return;
	}

	if (bPhaseSequenceFinished) return;
	ULevelSequencePlayer* StartedPlayer = IsValid(Camera) ? Camera->GetActiveSequencePlayer() : nullptr;
	if (!IsValid(StartedPlayer) || StartedPlayer->GetSequence() != PhaseSequence)
	{
		TryEnterPhaseTwo();
		return;
	}
	if (!bInPhaseBreak)
	{
		Camera->StopCameraEffect();
		return;
	}
	PhaseSequencePlayer = StartedPlayer;

	// 마커까지 실제 시퀀서 시계로 재생해 프레임 속도가 달라도 검이 닿은 자세에서 멈춘다.
	const UMovieScene* Scene = PhaseSequence->GetMovieScene();
	if (Scene && Scene->FindMarkedFrameByLabel(BladeClashMarker) != INDEX_NONE)
	{
		FMovieSceneSequencePlayToParams PlayToParams;
		PlayToParams.bExclusive = false;
		StartedPlayer->OnPause.AddUniqueDynamic(this, &ThisClass::HandleBladeClashPause);
		StartedPlayer->PlayTo(FMovieSceneSequencePlaybackParams(BladeClashMarker, EUpdatePositionMethod::Play), PlayToParams);
	}
}

// 한 번만 처리하고, 다른 연출이나 외부 일시정지를 검 대치 판정으로 받지 않는다.
void ALMBossMonsterCharacter::HandleBladeClashPause()
{
	ULevelSequencePlayer* Player = PhaseSequencePlayer.Get();
	if (!bInPhaseBreak || !IsValid(Player) || !PhaseCamera.IsValid() || PhaseCamera->GetActiveSequencePlayer() != Player) return;
	const FFrameTime ClashTime = FMovieSceneSequencePlaybackParams(BladeClashMarker, EUpdatePositionMethod::Play).GetPlaybackPosition(Player);
	if (Player->GetCurrentTime().Time.FloorToFrame() != ClashTime.FloorToFrame()) return;
	Player->OnPause.RemoveDynamic(this, &ThisClass::HandleBladeClashPause);
	OpenQTEGate(Player, BladeClashGate, BladeClashQTE.InputTag, FVector2D(0.5, 0.75));
}

// 각성의 OpenQTEGate처럼 현재 디렉터의 재생기만 멈추고 이벤트 키 하나를 접수한다.
void ALMBossMonsterCharacter::OpenQTEGate(ULevelSequencePlayer* SourcePlayer, FName GateName, FGameplayTag InputTag, FVector2D ScreenPosition)
{
	if (!bInPhaseBreak || bPhaseSequenceFinished || !IsValid(SourcePlayer) || !PhaseCamera.IsValid()) return;
	if (PhaseCamera->GetActiveSequencePlayer() != SourcePlayer || SourcePlayer->GetSequence() != PhaseSequence) return;
	if (!PhaseSequencePlayer.IsExplicitlyNull() && PhaseSequencePlayer.Get() != SourcePlayer) return;
	PhaseSequencePlayer = SourcePlayer;

	// Pause가 평가 프레임 끝에 반영되므로 같은 프레임에 들어온 키도 버리지 않는다.
	const bool bWasWaiting = PhaseInputs.IsValidIndex(ResolvedPhaseInputs);
	FLMBossPhaseInputResult& Input = PhaseInputs.AddDefaulted_GetRef();
	Input.GateName = GateName;
	Input.InputTag = InputTag;
	Input.ScreenPosition = ScreenPosition.ContainsNaN() ? FVector2D(0.5, 0.5) : ScreenPosition.ClampAxes(0.0, 1.0);
	if (bWasWaiting) return;
	if (SourcePlayer->IsPlaying())
		SourcePlayer->Pause();
	ContinuePhaseSequence();
}

// 재생기가 보낸 키만 차례로 열고, 입력을 모두 처리하면 같은 장면의 재생을 이어간다.
void ALMBossMonsterCharacter::ContinuePhaseSequence()
{
	if (!bInPhaseBreak || PhaseRequestId != INDEX_NONE) return;
	if (PhaseInputs.IsValidIndex(ResolvedPhaseInputs))
	{
		const FLMBossPhaseInputResult& Input = PhaseInputs[ResolvedPhaseInputs];
		FLMQTEConfig Prompt;
		if (Input.GateName == BladeClashGate)
		{
			// 이전 BP에 저장된 5초 설정도 검 대치에서는 마감 시간으로 사용하지 않는다.
			bNeedsBladeClash = true;
			Prompt = BladeClashQTE;
			Prompt.TimeLimit = 0.0f;
		}
		else
		{
			Prompt.InteractionTag = LMGameplayTags::QTE_Interaction_Press;
			Prompt.InputTag = Input.InputTag;
			Prompt.WidgetClass = PhasePressWidget;
			Prompt.TimeLimit = PhaseInputSeconds;
		}
		Prompt.ScreenPosition = Input.ScreenPosition;

		// 위젯 생성 도중 시퀀스가 중단돼도 방금 연 요청을 남기지 않는다.
		ULMQTEComponent* QTE = PhaseQTE.Get();
		int32 NewRequestId = INDEX_NONE;
		if (!IsValid(QTE) || !QTE->StartQTE(this, Prompt, NewRequestId))
			TryEnterPhaseTwo();
		else if (bInPhaseBreak)
			PhaseRequestId = NewRequestId;
		else if (IsValid(QTE))
			QTE->CancelQTE(NewRequestId);
		return;
	}

	if (bPhaseSequenceFinished)
		TryEnterPhaseTwo();
	else if (PhaseSequencePlayer.IsValid() && PhaseCamera.IsValid() && PhaseCamera->GetActiveSequencePlayer() == PhaseSequencePlayer.Get())
		PhaseSequencePlayer->Play();
	else
		TryEnterPhaseTwo();
}

// 현재 키의 결과를 연출에 한 번 알린 뒤 다음 입력 또는 시퀀스로 복귀한다.
void ALMBossMonsterCharacter::HandlePhasePrompt(int32 RequestId, ELMQTEResult Result)
{
	if (!bInPhaseBreak || RequestId == INDEX_NONE || RequestId != PhaseRequestId) return;
	PhaseRequestId = INDEX_NONE;
	FLMBossPhaseInputResult& Input = PhaseInputs[ResolvedPhaseInputs];
	if (Result == ELMQTEResult::Cancelled || (Input.GateName == BladeClashGate && Result != ELMQTEResult::Success))
	{
		TryEnterPhaseTwo();
		return;
	}
	if (Input.GateName == BladeClashGate)
		bNeedsBladeClash = false;
	Input.Result = Result;
	++ResolvedPhaseInputs;
	OnPhaseInputResolved(Input.GateName, Result);
	ContinuePhaseSequence();
}

// 개별 동작은 현재 키까지 읽을 수 있고 다음 전투에는 이전 결과가 남지 않는다.
TArray<FLMBossPhaseInputResult> ALMBossMonsterCharacter::GetPhaseInputResults() const
{
	return TArray<FLMBossPhaseInputResult>(PhaseInputs.GetData(), ResolvedPhaseInputs);
}

// 마지막 프레임에 열린 키까지 연출에 전달한 뒤 2페이즈로 넘어간다.
void ALMBossMonsterCharacter::HandlePhaseSequenceEnded(ULevelSequence* Sequence, bool bFinished)
{
	if (!bInPhaseBreak || Sequence != PhaseSequence || bPhaseSequenceFinished) return;
	if (!bFinished)
	{
		TryEnterPhaseTwo();
		return;
	}
	bPhaseSequenceFinished = true;
	if (ResolvedPhaseInputs == PhaseInputs.Num())
		ContinuePhaseSequence();
}

// 화면 취소가 동기로 완료를 알리기 전에 이 보스의 구독과 요청 번호부터 분리한다.
void ALMBossMonsterCharacter::ClearPhasePrompt()
{
	GetWorldTimerManager().ClearTimer(PhaseSequenceStartTimer);
	ULMQTEComponent* OwnedQTE = PhaseQTE.Get();
	ALMPlayerCameraManager* OwnedCamera = PhaseCamera.Get();
	ULevelSequencePlayer* OwnedPlayer = PhaseSequencePlayer.Get();
	UAbilitySystemComponent* PlayerSystem = PhasePlayerAbilities.Get();
	const int32 OwnedRequest = PhaseRequestId;
	PhaseQTE.Reset();
	PhaseCamera.Reset();
	PhaseSequencePlayer.Reset();
	PhasePlayerAbilities.Reset();
	PhaseRequestId = INDEX_NONE;
	PhaseInputs.Reset();
	ResolvedPhaseInputs = 0;
	bPhaseSequenceFinished = false;
	if (OwnedCamera)
		OwnedCamera->OnSequenceEnded.RemoveDynamic(this, &ThisClass::HandlePhaseSequenceEnded);
	if (IsValid(OwnedPlayer))
		OwnedPlayer->OnPause.RemoveDynamic(this, &ThisClass::HandleBladeClashPause);
	if (OwnedQTE)
	{
		OwnedQTE->OnQTEFinished.RemoveDynamic(this, &ThisClass::HandlePhasePrompt);
		if (OwnedRequest != INDEX_NONE)
			OwnedQTE->CancelQTE(OwnedRequest);
	}
	if (IsValid(OwnedCamera) && IsValid(OwnedPlayer) && OwnedCamera->GetActiveSequencePlayer() == OwnedPlayer)
		OwnedCamera->StopCameraEffect();
	if (IsValid(PlayerSystem))
		PlayerSystem->RemoveLooseGameplayTag(LMGameplayTags::State_Input_Blocked);
}

// 검 대치가 취소되면 같은 지점에서 다시 입력을 받고 성공한 연출만 2페이즈로 넘긴다.
void ALMBossMonsterCharacter::TryEnterPhaseTwo()
{
	if (!bInPhaseBreak) return;
	if (bNeedsBladeClash)
	{
		UWorld* World = GetWorld();
		if (!World || World->bIsTearingDown || IsActorBeingDestroyed()) return;
		if (!bCombatReady || !EncounterPlayer.IsValid() || !EncounterPlayer->IsAliveForCombat())
		{
			ClearPhasePrompt();
			return;
		}

		// 카메라가 마커에 있으면 입력 창만 복구하고, 재생기 자체를 잃었을 때만 장면을 다시 연다.
		const bool bAtGate = !bPhaseSequenceFinished && PhaseInputs.IsValidIndex(ResolvedPhaseInputs) && PhaseSequencePlayer.IsValid() && PhaseCamera.IsValid() && PhaseCamera->GetActiveSequencePlayer() == PhaseSequencePlayer.Get();
		if (!bAtGate)
			ClearPhasePrompt();
		if (bInPhaseBreak)
			GetWorldTimerManager().SetTimer(PhaseSequenceStartTimer, this, bAtGate ? &ThisClass::ContinuePhaseSequence : &ThisClass::StartPhaseSequence, 0.25f, false);
		return;
	}
	bInPhaseBreak = false;
	// 카메라 종료·입력 잠금 해제 콜백에서도 첫 체력 전환을 다시 시작할 수 없게 한다.
	bInPhaseTwo = true;
	LastDiscardedRun = MeleeRun;
	ClearPhasePrompt();
	if (!bCombatReady || IsActorBeingDestroyed() || !GetWorld() || GetWorld()->bIsTearingDown) return;
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->SetDefaultMovementMode();
	BossAttributes->StartNewLife(FMath::RoundToInt(BossAttributes->GetMaxHealth()));
	if (IsActorBeingDestroyed() || !GetWorld() || GetWorld()->bIsTearingDown) return;
	OnPhaseTwoStarted();
	if (!bCombatReady || IsActorBeingDestroyed() || IsPatternTestMode() || !EncounterPlayer.IsValid() || !EncounterPlayer->IsAliveForCombat()) return;
	if (const AAIController* AI = Cast<AAIController>(GetController()))
	{
		if (UBrainComponent* Brain = AI->FindComponentByClass<UBrainComponent>(); Brain && !Brain->IsRunning())
			Brain->StartLogic();
	}
}
