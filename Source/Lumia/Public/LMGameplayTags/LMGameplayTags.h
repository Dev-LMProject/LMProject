#pragma once

#include "NativeGameplayTags.h"

namespace LMGameplayTags
{
	// 플레이어가 하나 이상의 진행 중 전투에 참여하고 있다.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Combat);
	// 실제 패링 성공 순간의 카메라와 소리다.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cue_Combat_Parry);
	// 실제 타격창에 앞서 재생하는 공격자의 이펙트다.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cue_Combat_Attack);
	// 타격창 시작 시 재생하는 공격음이다.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cue_Combat_AttackSound);
	// 실제 사망이 확정된 위치에서 한 번 재생하는 몬스터 폭발이다.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cue_Combat_Death);
	// 로컬 스캔이 시작됐을 때 한 번 재생하는 소리다.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cue_Scan);

	// 이번 Spec의 임시 치명타 결과이며 최종 방어 정책에서 제외될 수 있다.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Damage_Critical);
	// 한 번 누르기 판정.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(QTE_Interaction_Press);
	// 서로 다른 누름 횟수 판정.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(QTE_Interaction_Mash);
	// 지정 영역의 포인터 드래그 판정.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(QTE_Interaction_Drag);
	// 원이 겹치는 박자에 표시된 키를 누르는 판정.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(QTE_Interaction_Rhythm);
	// 허용된 연출의 생존 타격.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Damage_SceneHit);
	// 허용된 연출의 결정타.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Damage_SceneFinish);

	/** 입력 액션과 능력을 연결하는 공통 공격 입력 태그. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_Attack);
	/** 스캔 입력 태그 */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_Scan);
	/** 능력 입력을 차단하는 상태. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Input_Blocked);
	/** Q 입력과 특수 스킬 입력 능력을 연결한다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_Special);
	/** 상호작용 입력 액션과 입력 능력을 연결한다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_Interact);
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_Dash);

	
	/** 능력이나 루트 모션이 일반 이동 대신 캐릭터 이동을 담당하는 상태. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_External);

	/** 일반 이동을 금지하는 상태. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Blocked);

	/** 능력 실행과 이동 제한에 사용하는 사망·기절 상태. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead);
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Stunned);

	/** 실제 공격 실행 상태와 콤보 실행 상태를 구분한다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Action_Attacking);
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Attack_Combo);
	/** 현재 행동이 취소 가능한 마무리 구간에 있음을 나타낸다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Action_Recovery);
	
	/** 콤보가 특수 스킬 준비·실행 단계에 들어갔음을 나타낸다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Attack_Special);
	
	/** 입력 해석 능력과 실제 공격 능력을 구분한다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Input_Attack);
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Attack);
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Attack_Combo);
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Attack_Heavy);
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Attack_Plunge);


	/** 입력 GA가 실행 중인 콤보 GA에 전달하는 사건. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Input_Light);
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Input_Heavy);
	/** Q 입력을 실행 중인 콤보 능력에 전달한다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Input_Special);
	/** 특수 스킬 단계에서 새 좌클릭이 발생했음을 전달한다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Input_SpecialAdvance);

	/** CharacterMovement의 실제 착지를 능력에 전달하는 사건. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Movement_Landed);
	
	/** 애니메이션이 콤보 입력 가능 구간을 알리는 사건. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Combo_Open);
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Combo_Close);
	/** 공격 애니메이션이 취소 가능한 마무리 구간에 도달했음을 알린다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Recovery_Begin);
	/** 특수 준비 또는 SP02가 다음 입력을 기다릴 지점에 도달했음을 알린다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Special_Hold);
	/** 공격 몽타주의 타격 허용 구간이 시작되었음을 알린다 */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_HitWindow_Begin);
	/** 타격 구간의 끝에 도달하여 마지막 유효 구간까지 처리하도록 알린다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_HitWindow_End);
	/** 타격 구간이 중단되어 날은 피해 판정을 버리도록 알린다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_HitWindow_Cancel);
	
	/** 이동이나 새 행동이 현재 마무리 동작의 취소를 요청한다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Action_CancelRecovery);
	
	/** 피해 Spec에서 이번 실행의 피해량을 전달할 때 사용하는 이름표다. */
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage);

	//Scan GA 용 쿨타임 태그
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Scan);
	
	//해킹용 State 태그
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Hacking_NeedHacking);
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Hacking_HackedComplete);
	
	//인터렉션 액터 구별 태그
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Interaction_Actor_Hacking);
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Interaction_Actor_ActiveTarget);
	
	// 이 태그가 있는 대상 컴포넌트의 소유 Actor를 오토포커싱 후보로 검사한다.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Focus_Target);
	
	// 대상 태그를 유지하면서 해당 Actor만 일시적으로 오토포커싱에서 제외한다.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Focus_Disabled);
	
	// 검 보유 여부를 공격 사용 조건으로 확인한다.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Unlock_Weapon_Sword);
	// 플레이어가 특수기를 배웠는지 확인할 때 사용한다.
	LUMIA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Unlock_Attack_Special);
}
