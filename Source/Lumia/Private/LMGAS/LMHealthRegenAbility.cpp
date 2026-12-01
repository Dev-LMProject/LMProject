#include "LMGAS/LMHealthRegenAbility.h"

#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "LMCamera/LMPlayerCameraManager.h"
#include "LMCharacter/LMPlayerCharacter.h"
#include "LMCombat/LMCombatAttributeSet.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "LMPlayer/LMPlayerController.h"
#include "TimerManager.h"

// 같은 ASC에 부여된 능력 하나가 회복 효과 하나를 관리한다.
ULMHealthRegenAbility::ULMHealthRegenAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	bRetriggerInstancedAbility = false;
}

// 몬스터에게 잘못 부여한 경우에는 자동으로 시작하지 않는다.
void ULMHealthRegenAbility::OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	Super::OnAvatarSet(ActorInfo, Spec);
	if (!ActorInfo || Spec.IsActive()) return;
	if (ActorInfo->IsLocallyControlled() && ActorInfo->AbilitySystemComponent.IsValid() && Cast<ALMPlayerCharacter>(ActorInfo->AvatarActor.Get()) && Cast<ALMPlayerController>(ActorInfo->PlayerController.Get()))
		ActorInfo->AbilitySystemComponent->TryActivateAbility(Spec.Handle);
}

// 잘못된 회복 GE를 거부한 뒤 변경 알림만 구독하며 매 프레임 검사하지 않는다.
void ULMHealthRegenAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	UAbilitySystemComponent* RegenASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	RegenController = ActorInfo ? Cast<ALMPlayerController>(ActorInfo->PlayerController.Get()) : nullptr;
	const UGameplayEffect* Effect = RegenEffect.GetDefaultObject();
	float HealAmount = 0.0f;
	const bool bValidEffect = Effect && Effect->DurationPolicy == EGameplayEffectDurationType::Infinite && FMath::IsFinite(Effect->Period.GetValueAtLevel(1.0f)) && Effect->Period.GetValueAtLevel(1.0f) > 0.0f && !Effect->bExecutePeriodicEffectOnApplication && Effect->Modifiers.Num() == 1 && Effect->Modifiers[0].Attribute == ULMCombatAttributeSet::GetHealthAttribute() && Effect->Modifiers[0].ModifierOp == EGameplayModOp::Additive && Effect->Modifiers[0].ModifierMagnitude.GetStaticMagnitudeIfPossible(1.0f, HealAmount) && FMath::IsFinite(HealAmount) && HealAmount >= 1.0f && HealAmount <= 100000.0f && FMath::FloorToFloat(HealAmount) == HealAmount;
	if (!RegenASC || !RegenController.IsValid() || !Cast<ALMPlayerCharacter>(ActorInfo->AvatarActor.Get()) || !RegenASC->GetSet<ULMCombatAttributeSet>() || !bValidEffect || !FMath::IsFinite(RegenDelay) || RegenDelay <= 0.0f)
	{
		UE_LOG(LogTemp, Error, TEXT("[LMHealthRegen] Player, attributes or regen settings are invalid: %s"), *GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}

	// 시작·종료 알림은 현재 상태 조회와 함께 사용해 이미 진행 중인 연출도 막는다.
	bStoppingRegen = false;
	HealthHandle = RegenASC->GetGameplayAttributeValueChangeDelegate(ULMCombatAttributeSet::GetHealthAttribute()).AddUObject(this, &ThisClass::OnHealthChanged);
	MaxHealthHandle = RegenASC->GetGameplayAttributeValueChangeDelegate(ULMCombatAttributeSet::GetMaxHealthAttribute()).AddUObject(this, &ThisClass::OnMaxHealthChanged);
	StateTagHandle = RegenASC->RegisterGenericGameplayTagEvent().AddUObject(this, &ThisClass::OnStateTagChanged);
	PlayStateHandle = RegenController->OnRegenStateChanged.AddUObject(this, &ThisClass::OnPlayStateChanged);
	RegenCamera = Cast<ALMPlayerCameraManager>(RegenController->PlayerCameraManager);
	if (RegenCamera.IsValid())
	{
		RegenCamera->OnSequenceStarted.AddDynamic(this, &ThisClass::OnSceneStarted);
		RegenCamera->OnSequenceEnded.AddDynamic(this, &ThisClass::OnSceneEnded);
	}
	RefreshRegen();
}

// 체력이 0인 몸체에는 사망 태그가 아직 붙지 않았어도 회복하지 않는다.
bool ULMHealthRegenAbility::CanRegen() const
{
	const UAbilitySystemComponent* RegenASC = GetAbilitySystemComponentFromActorInfo();
	const ULMCombatAttributeSet* Stats = RegenASC ? RegenASC->GetSet<ULMCombatAttributeSet>() : nullptr;
	return !bStoppingRegen && IsActive() && Stats && Stats->GetHealth() > 0.0f && Stats->GetHealth() < Stats->GetMaxHealth() && RegenController.IsValid() && RegenController->CanRegainHealth() && !RegenASC->HasMatchingGameplayTag(LMGameplayTags::State_Combat) && !RegenASC->HasMatchingGameplayTag(LMGameplayTags::State_Dead) && !RegenASC->HasMatchingGameplayTag(LMGameplayTags::State_Input_Blocked);
}

// 회복으로 오른 체력 알림은 기존 주기나 남은 대기를 초기화하지 않는다.
void ULMHealthRegenAbility::RefreshRegen(bool bRestartDelay)
{
	if (bStoppingRegen) return;
	if (bRestartDelay || !CanRegen())
		StopRegen();
	if (!CanRegen() || RegenHandle.IsValid()) return;
	if (!GetWorld()->GetTimerManager().IsTimerActive(RegenTimer))
		GetWorld()->GetTimerManager().SetTimer(RegenTimer, this, &ThisClass::StartRegen, RegenDelay, false);
}

// GE는 적용 즉시 회복하지 않아 핸들을 확보한 뒤 첫 주기부터 안전하게 중단할 수 있다.
void ULMHealthRegenAbility::StartRegen()
{
	RegenTimer.Invalidate();
	if (!CanRegen() || RegenHandle.IsValid()) return;
	UAbilitySystemComponent* RegenASC = GetAbilitySystemComponentFromActorInfo();
	const FGameplayEffectSpecHandle RegenSpec = RegenASC->MakeOutgoingSpec(RegenEffect, 1.0f, RegenASC->MakeEffectContext());
	if (RegenSpec.IsValid())
		RegenHandle = RegenASC->ApplyGameplayEffectSpecToSelf(*RegenSpec.Data.Get());
}

// 다른 회복이나 버프의 효과를 제거하지 않는다.
void ULMHealthRegenAbility::StopRegen()
{
	if (GetWorld())
		GetWorld()->GetTimerManager().ClearTimer(RegenTimer);
	const FActiveGameplayEffectHandle OldHandle = RegenHandle;
	RegenHandle.Invalidate();
	if (UAbilitySystemComponent* RegenASC = GetAbilitySystemComponentFromActorInfo(); RegenASC && OldHandle.IsValid())
		RegenASC->RemoveActiveGameplayEffect(OldHandle);
}

// 피해를 받으면 비전투 중이어도 안전 대기를 처음부터 센다.
void ULMHealthRegenAbility::OnHealthChanged(const FOnAttributeChangeData& Change)
{
	RefreshRegen(Change.NewValue < Change.OldValue);
}

// 최대 체력 변경은 기존 회복 진행을 유지하면서 상한만 다시 확인한다.
void ULMHealthRegenAbility::OnMaxHealthChanged(const FOnAttributeChangeData& Change)
{
	RefreshRegen();
}

// 회복에 필요한 상태 변경만 처리한다.
void ULMHealthRegenAbility::OnStateTagChanged(FGameplayTag Tag, int32 Count)
{
	if (Tag == LMGameplayTags::State_Combat || Tag == LMGameplayTags::State_Dead || Tag == LMGameplayTags::State_Input_Blocked)
		RefreshRegen(true);
}

// 입력이나 시네마틱의 소유 상태가 바뀌면 안전 대기를 재시작한다.
void ULMHealthRegenAbility::OnPlayStateChanged()
{
	RefreshRegen(true);
}

// 시퀀스 시작 알림은 카메라 첫 갱신보다 먼저 회복을 제거한다.
void ULMHealthRegenAbility::OnSceneStarted(ULevelSequence* Sequence)
{
	StopRegen();
}

// 다른 장면이 곧바로 시작됐다면 현재 조건 검사에서 다시 차단한다.
void ULMHealthRegenAbility::OnSceneEnded(ULevelSequence* Sequence, bool bFinished)
{
	RefreshRegen(true);
}

// 종료 중 새 예약이 생기지 않게 막은 뒤 연결한 구독을 모두 반납한다.
void ULMHealthRegenAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	bStoppingRegen = true;
	StopRegen();
	if (UAbilitySystemComponent* RegenASC = GetAbilitySystemComponentFromActorInfo())
	{
		RegenASC->GetGameplayAttributeValueChangeDelegate(ULMCombatAttributeSet::GetHealthAttribute()).Remove(HealthHandle);
		RegenASC->GetGameplayAttributeValueChangeDelegate(ULMCombatAttributeSet::GetMaxHealthAttribute()).Remove(MaxHealthHandle);
		RegenASC->RegisterGenericGameplayTagEvent().Remove(StateTagHandle);
	}
	if (RegenController.IsValid())
		RegenController->OnRegenStateChanged.Remove(PlayStateHandle);
	if (RegenCamera.IsValid())
	{
		RegenCamera->OnSequenceStarted.RemoveDynamic(this, &ThisClass::OnSceneStarted);
		RegenCamera->OnSequenceEnded.RemoveDynamic(this, &ThisClass::OnSceneEnded);
	}
	RegenController.Reset();
	RegenCamera.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
