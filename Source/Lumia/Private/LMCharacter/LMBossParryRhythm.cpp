#include "LMCharacter/LMBossMonsterCharacter.h"

#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "LevelSequence.h"
#include "LevelSequencePlayer.h"
#include "LMCamera/LMPlayerCameraManager.h"
#include "LMCharacter/LMPlayerCharacter.h"
#include "LMCombat/LMAttackAbility.h"
#include "LMCombat/LMAttackData.h"
#include "LMPlayer/LMPlayerController.h"
#include "LMQTE/LMQTEComponent.h"
#include "LMUI/LMRuntimeRhythmWidget.h"

// 로드 대기 중 대상이나 페이즈가 바뀌면 이전 패링의 입력을 열지 않는다.
void ALMBossMonsterCharacter::ContinueThirdParry(TWeakObjectPtr<ALMPlayerCharacter> ParryingPlayer)
{
	if (!bParryGroggy || !bCombatReady || bInPhaseBreak || bInPhaseTwo || ParryCount != 3) return;
	if (ParryingPlayer.IsValid() && EncounterPlayer == ParryingPlayer && StartParryRhythm(ParryingPlayer.Get())) return;
	if (!bParryGroggy || !bCombatReady || bInPhaseBreak || bInPhaseTwo) return;

	// 입력을 열 수 없으면 기본 그로기를 보장하고 다음 패링에서 다시 시도한다.
	ParryCount = 2;
	HoldParryRhythmGroggy(0);
}

// 실제로 패링한 플레이어에게 입력을 열고, 지정된 경우에만 시퀀스 재생기를 연결한다.
bool ALMBossMonsterCharacter::StartParryRhythm(ALMPlayerCharacter* ParryingPlayer)
{
	ALMPlayerController* InputController = IsValid(ParryingPlayer) ? Cast<ALMPlayerController>(ParryingPlayer->GetController()) : nullptr;
	ULMQTEComponent* QTE = IsValid(InputController) ? InputController->GetQTEComponent() : nullptr;
	if (!IsValid(QTE) || !ParryRhythmWidget || QTE->HasActiveQTE() || !InputController->CanStartQTE())
		return false;

	// 연출이 따로 시작한 능력까지 취소하지 않도록 원래 패링 몽타주의 소유자를 기억한다.
	UAbilitySystemComponent* PlayerAbilities = ParryingPlayer->GetAbilitySystemComponent();
	ULMAttackAbility* ParryAbility = IsValid(PlayerAbilities) ? Cast<ULMAttackAbility>(PlayerAbilities->GetAnimatingAbility()) : nullptr;
	ALMPlayerCameraManager* Camera = Cast<ALMPlayerCameraManager>(InputController->PlayerCameraManager);
	ULevelSequencePlayer* SequencePlayer = nullptr;
	if (!ParryRhythmSequence.IsNull())
	{
		ULevelSequence* Sequence = ParryRhythmSequence.Get();
		if (!IsValid(Sequence) || !IsValid(Camera) || Camera->IsSequenceCameraActive()) return false;

		// 작성자가 노출한 역할만 바인딩하므로 카메라 컷만 있는 시퀀스도 재생할 수 있다.
		static const FName PlayerRole(TEXT("Player"));
		static const FName BossRole(TEXT("Boss"));
		TMap<FName, AActor*> Bindings;
		if (!Sequence->FindBindingsByTag(PlayerRole).IsEmpty())
			Bindings.Add(PlayerRole, ParryingPlayer);
		if (!Sequence->FindBindingsByTag(BossRole).IsEmpty())
			Bindings.Add(BossRole, this);
		if (!Camera->PlayBoundSequence(Sequence, Bindings)) return false;
		SequencePlayer = Camera->GetActiveSequencePlayer();
		if (!IsValid(SequencePlayer)) return false;
		ParryRhythmCamera = Camera;
		ParryRhythmSequencePlayer = SequencePlayer;
	}

	// 시퀀스 첫 프레임에서 페이즈나 액터가 종료됐으면 이 시퀀스만 복구한다.
	if (!bParryGroggy || !bCombatReady || bInPhaseBreak || bInPhaseTwo || !IsValid(QTE))
	{
		ClearParryRhythm();
		return false;
	}
	ParryRhythmQTE = QTE;
	int32 NewRequestId = INDEX_NONE;
	const bool bStarted = QTE->StartRhythmQTE(this, ParryRhythmWidget, ParryRhythmSettings, SequencePlayer, NewRequestId);
	if (!bStarted || ParryRhythmQTE.Get() != QTE || (SequencePlayer && (!IsValid(Camera) || Camera->GetActiveSequencePlayer() != SequencePlayer)))
	{
		// 위젯 생성 중 페이즈가 바뀌었어도 방금 열린 내 요청만 취소한다.
		if (bStarted && IsValid(QTE))
			QTE->CancelQTE(NewRequestId);
		ClearParryRhythm();
		return false;
	}

	ParryRhythmRequestId = NewRequestId;
	QTE->OnRhythmFinished.AddUniqueDynamic(this, &ThisClass::HandleParryRhythmFinished);
	if (SequencePlayer)
		Camera->OnSequenceEnded.AddUniqueDynamic(this, &ThisClass::HandleParrySequenceEnded);
	if (IsValid(ParryAbility) && IsValid(PlayerAbilities) && PlayerAbilities->GetAnimatingAbility() == ParryAbility)
		PlayerAbilities->CancelAbilityHandle(ParryAbility->GetCurrentAbilitySpecHandle());
	return true;
}

// 현재 장면의 종료 이유를 전달하면 컴포넌트가 남은 노트와 입력을 함께 정리한다.
void ALMBossMonsterCharacter::HandleParrySequenceEnded(ULevelSequence* Sequence, bool bCompleted)
{
	if (ParryRhythmSequencePlayer.IsValid() && ParryRhythmSequencePlayer->GetSequence() == Sequence && ParryRhythmQTE.IsValid() && ParryRhythmRequestId != INDEX_NONE)
		ParryRhythmQTE->EndRhythmSequence(ParryRhythmRequestId, bCompleted);
}

// 리듬이 닫히면 맞힌 노트만큼 그로기를 보장하고 정상 종료된 특수기의 피해를 한 번 적용한다.
void ALMBossMonsterCharacter::HandleParryRhythmFinished(int32 RequestId, ELMQTEResult Result, int32 SuccessfulNotes, int32 TotalNotes)
{
	if (RequestId == INDEX_NONE || RequestId != ParryRhythmRequestId) return;
	ClearParryRhythm();
	if (!bParryGroggy || !bCombatReady || bInPhaseBreak || bInPhaseTwo || IsActorBeingDestroyed() || !GetWorld() || GetWorld()->bIsTearingDown)
		return;

	// 피해로 첫 체력이 소진되면 페이즈 전환에서 이 타이머와 기절 태그를 함께 해제한다.
	const int32 Hits = FMath::Clamp(SuccessfulNotes, 0, FMath::Max(TotalNotes, 0));
	HoldParryRhythmGroggy(Hits);
	ALMPlayerCharacter* ParryingPlayer = EncounterPlayer.Get();
	if (Result == ELMQTEResult::Success && TotalNotes > 0 && IsValid(ParryingPlayer) && IsValid(ParryRhythmAttackData))
	{
		// 성공당 기본 피해의 10%를 더하고 합계만 정수로 반올림한다.
		const double BaseDamage = ParryingPlayer->GetAttackDamage(ParryRhythmAttackData);
		const double TotalDamage = BaseDamage * (100.0 + 10.0 * Hits) / 100.0;
		if (FMath::IsFinite(TotalDamage) && TotalDamage > 0.0)
		{
			const int32 Damage = FMath::RoundToInt32(FMath::Min(TotalDamage, 100000.0));
			ApplyCombatDamage(ParryingPlayer, static_cast<float>(Damage), ParryRhythmAttackData, FHitResult(), FGameplayTag());
		}
	}
}

// 동기 종료 알림이 다시 들어오기 전에 보스가 소유한 요청 번호와 재생기를 분리한다.
void ALMBossMonsterCharacter::ClearParryRhythm()
{
	ULMQTEComponent* OwnedQTE = ParryRhythmQTE.Get();
	ALMPlayerCameraManager* OwnedCamera = ParryRhythmCamera.Get();
	ULevelSequencePlayer* OwnedSequencePlayer = ParryRhythmSequencePlayer.Get();
	const int32 OwnedRequestId = ParryRhythmRequestId;
	ParryRhythmQTE.Reset();
	ParryRhythmCamera.Reset();
	ParryRhythmSequencePlayer.Reset();
	ParryRhythmRequestId = INDEX_NONE;
	ParryCount = 0;

	if (OwnedCamera)
		OwnedCamera->OnSequenceEnded.RemoveDynamic(this, &ThisClass::HandleParrySequenceEnded);
	if (OwnedQTE)
	{
		OwnedQTE->OnRhythmFinished.RemoveDynamic(this, &ThisClass::HandleParryRhythmFinished);
		if (OwnedRequestId != INDEX_NONE)
			OwnedQTE->CancelQTE(OwnedRequestId);
	}
	// 같은 애셋을 쓰는 후속 장면도 건드리지 않도록 재생기 인스턴스를 비교한다.
	if (IsValid(OwnedCamera) && IsValid(OwnedSequencePlayer) && OwnedCamera->GetActiveSequencePlayer() == OwnedSequencePlayer)
		OwnedCamera->StopCameraEffect();
}
