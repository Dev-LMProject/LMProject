#include "LMCharacter/LMMonsterAnimInstance.h"
#include "AbilitySystemComponent.h"
#include "LMCharacter/LMBossMonsterCharacter.h"
#include "LMCharacter/LMFieldMonsterCharacter.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "Animation/AnimTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LMPlayer/LMPlayerController.h"

// 이름만 저장한 발 착지 알림을 처리하므로 애니메이션마다 음원 파일을 중복 지정하지 않는다.
bool ULMMonsterAnimInstance::HandleNotify(const FAnimNotifyEvent& AnimNotifyEvent)
{
	if (Super::HandleNotify(AnimNotifyEvent)) return true;
	const bool bRightFoot = AnimNotifyEvent.NotifyName == TEXT("LM_MonsterStepRight");
	if (!bRightFoot && AnimNotifyEvent.NotifyName != TEXT("LM_MonsterStepLeft")) return false;

	ALMFieldMonsterCharacter* StepMonster = Cast<ALMFieldMonsterCharacter>(TryGetPawnOwner());
	if (IsValid(StepMonster))
	{
		if (ALMPlayerController* LocalPlayer = Cast<ALMPlayerController>(UGameplayStatics::GetPlayerController(StepMonster, 0)))
			LocalPlayer->PlayMonsterStep(StepMonster, bRightFoot);
	}
	return true;
}

// 애니메이션 재초기화 시 이전 소유자와 표시 값을 비운다.
void ULMMonsterAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	// 이전 몬스터의 이동 판정이 새 실행에 남지 않도록 한다.
	CachedMonster.Reset();
	Locomotion = FLMMonsterLocomotionFrame();
}

// 실제 속도와 몬스터의 피격·사망 상태를 매 프레임 읽는다.
void ULMMonsterAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	ALMBaseCharacter* Monster = Cast<ALMBaseCharacter>(TryGetPawnOwner());
	const ALMFieldMonsterCharacter* FieldMonster = Cast<ALMFieldMonsterCharacter>(Monster);

	// 소유자가 없거나 파괴 중이면 이전 프레임의 표시 값을 남기지 않는다.
	if (!IsValid(Monster) || Monster->IsActorBeingDestroyed() || (!FieldMonster && !Monster->IsA<ALMBossMonsterCharacter>()))
	{
		CachedMonster.Reset();
		Locomotion = FLMMonsterLocomotionFrame();
		return;
	}

	// 다른 몬스터를 표시하게 되면 이동 전환의 이전 상태부터 초기화한다.
	if (CachedMonster.Get() != Monster)
	{
		CachedMonster = Monster;
		Locomotion = FLMMonsterLocomotionFrame();
	}

	const FVector Velocity = Monster->GetVelocity();

	// 이동 허가나 목표 속도가 아닌 실제 수평 속도와 확정된 반응 상태를 읽는다.
	Locomotion.MoveSpeed = static_cast<float>(Velocity.Size2D());
	if (FieldMonster)
	{
		Locomotion.bHitReacting = FieldMonster->IsHitReacting();
		Locomotion.bParryRetreating = FieldMonster->IsParryRetreating();
		Locomotion.bGroggy = FieldMonster->IsGroggy();
		Locomotion.bDead = FieldMonster->IsDead();
	}
	else
	{
		// 첫 체력 소진은 페이즈 전환이므로, 보스의 기절과 사망은 실제 전투 태그로 구분한다.
		const UAbilitySystemComponent* Abilities = Monster->GetAbilitySystemComponent();
		Locomotion.bGroggy = Abilities && Abilities->HasMatchingGameplayTag(LMGameplayTags::State_Stunned);
		Locomotion.bDead = Abilities && Abilities->HasMatchingGameplayTag(LMGameplayTags::State_Dead);
	}

	// 서로 다른 진입·종료 속도로 정지 부근의 반복 전환을 막는다.
	if (Locomotion.MoveSpeed >= 10.0f)
		Locomotion.bMoving = true;
	else if (Locomotion.MoveSpeed <= 3.0f)
		Locomotion.bMoving = false;

	// 거의 정지한 상태의 방향 노이즈는 표시하지 않는다.
	Locomotion.Direction = 0.0f;
	if (Locomotion.MoveSpeed > 3.0f)
	{
		// 메시 상대 회전이 아닌 몸체의 Yaw를 기준으로 이동 방향을 구한다.
		const FRotator BodyYaw(0.0f, Monster->GetActorRotation().Yaw, 0.0f);
		const FVector LocalVelocity = BodyYaw.UnrotateVector(Velocity);
		Locomotion.Direction = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(LocalVelocity.Y, LocalVelocity.X)));
	}
}
