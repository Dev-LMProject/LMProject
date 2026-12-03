#include "LMGameplayTags/LMGameplayTags.h"

namespace LMGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat, "LM.State.Combat", "하나 이상의 진행 중 전투에 참여 중");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cue_Combat_Parry, "GameplayCue.LM.Combat.Parry", "실제 패링 성공의 카메라와 소리");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cue_Combat_Attack, "GameplayCue.LM.Combat.Attack", "타격별 선행 공격 이펙트");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cue_Combat_AttackSound, "GameplayCue.LM.Combat.AttackSound", "타격 시작 시 공격음");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cue_Combat_Death, "GameplayCue.LM.Combat.Death", "실제 몬스터 사망의 단발 폭발");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cue_Scan, "GameplayCue.LM.Scan", "스캔 시작음");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Damage_Critical, "LM.Damage.Critical", "이번 타격의 치명타 판정");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(QTE_Interaction_Press, "LM.QTE.Interaction.Press", "한 번 누르기 판정");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(QTE_Interaction_Mash, "LM.QTE.Interaction.Mash", "서로 다른 누름 횟수 판정");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(QTE_Interaction_Drag, "LM.QTE.Interaction.Drag", "지정 영역의 포인터 드래그 판정");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(QTE_Interaction_Rhythm, "LM.QTE.Interaction.Rhythm", "원이 겹치는 박자의 키 입력 판정");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Damage_SceneHit, "LM.Damage.SceneHit", "허용된 연출의 생존 타격");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Damage_SceneFinish, "LM.Damage.SceneFinish", "허용된 연출의 결정타");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Attack, "LM.InputTag.Attack", "공격 입력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Special, "LM.InputTag.Special", "특수 스킬 입력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Scan, "LM.InputTag.Scan", "스캔 입력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Interact, "LM.InputTag.Interact", "선택한 대상의 상호작용 요청");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Dash, "LM.InputTag.Dash", "대시 및 회피 입력");
	
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Input_Blocked, "LM.State.Input.Blocked", "능력 입력 차단");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_External, "LM.State.Movement.External", "능력이나 루트 모션이 이동을 담당하는 상태");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Blocked, "LM.State.Movement.Blocked", "일반 이동 차단");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dead, "LM.State.Dead", "사망 상태");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Stunned, "LM.State.Stunned", "기절 상태");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Attack_Special, "LM.State.Attack.Special", "특수 스킬 준비 및 실행 상태");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Action_Recovery, "LM.State.Action.Recovery", "현재 행동의 마무리를 취소할 수 있는 상태");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Movement_Landed, "LM.Event.Movement.Landed", "캐릭터의 실제 착지");
	
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Input_Attack, "LM.Ability.Input.Attack", "공격 입력을 해석하는 능력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Attack, "LM.Ability.Attack", "실제 공격을 실행하는 능력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Attack_Combo, "LM.Ability.Attack.Combo", "일반 공격 콤보");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Attack_Heavy, "LM.Ability.Attack.Heavy", "강공격");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Attack_Plunge, "LM.Ability.Attack.Plunge", "낙하 공격");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Action_Attacking, "LM.State.Action.Attacking", "실제 공격 실행 중");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Attack_Combo, "LM.State.Attack.Combo", "콤보 공격 실행 중");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Combat_Input_Light, "LM.Event.Combat.Input.Light", "콤보에 전달하는 일반 공격 입력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Combat_Input_Heavy, "LM.Event.Combat.Input.Heavy", "콤보에 전달하는 강공격 입력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Combat_Input_Special, "LM.Event.Combat.Input.Special", "콤보에 전달하는 Q 입력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Combat_Input_SpecialAdvance, "LM.Event.Combat.Input.SpecialAdvance", "특수 스킬의 다음 단계를 요청하는 좌클릭");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Combat_Combo_Open, "LM.Event.Combat.Combo.Open", "콤보 입력 구간 시작");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Combat_Combo_Close, "LM.Event.Combat.Combo.Close", "콤보 입력 구간 종료");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Combat_Special_Hold, "LM.Event.Combat.Special.Hold", "특수 스킬 입력 대기 지점");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Combat_Recovery_Begin, "LM.Event.Combat.Recovery.Begin", "공격 마무리 구간 시작");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Combat_HitWindow_Begin, "LM.Event.Combat.HitWindow.Begin", "공격 타격 구간 시작");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Combat_HitWindow_End, "LM.Event.Combat.HitWindow.End", "공격 타격 구간 정상 종료");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Combat_HitWindow_Cancel, "LM.Event.Combat.HitWindow.Cancel", "공격 타격 구간 중단");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Action_CancelRecovery, "LM.Event.Action.CancelRecovery", "현재 마무리 동작 취소 요청");
	
	/** GE의 SetByCaller 설정과 피해량을 지정하는 호출부가 함께 사용하는 태그다. */
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Damage, "SetByCaller.LM.Damage", "이번 피해 Spec으로 전달하는 피해량");

	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Scan, "LM.Cooldown.Scan");
	UE_DEFINE_GAMEPLAY_TAG(State_Hacking_NeedHacking, "LM.State.Hacking.NeedHacking");
	UE_DEFINE_GAMEPLAY_TAG(State_Hacking_HackedComplete, "LM.State.Hacking.HackedComplete");
	
	UE_DEFINE_GAMEPLAY_TAG(Interaction_Actor_Hacking,"LM.Interaction.Actor.Hacking");
	UE_DEFINE_GAMEPLAY_TAG(Interaction_Actor_ActiveTarget,"LM.Interaction.Actor.ActiveTarget");
	
	// 에디터의 Gameplay Tag 선택 목록에 오토포커싱 허용 태그를 등록한다.
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Focus_Target, "LM.Focus.Target", "오토포커싱 대상으로 사용할 수 있는 Actor");
	
	// 에디터와 코드가 같은 이름으로 대상의 일시적인 제외 상태를 검사하게 한다.
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Focus_Disabled, "LM.Focus.Disabled", "오토포커싱 대상에서 일시적으로 제외");
	
	// 검을 획득한 플레이어가 보유하는 태그를 등록한다.
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Unlock_Weapon_Sword, "LM.Unlock.Weapon.Sword", "검 보유");
	// 특수기 해금 보상에서 지급할 태그를 등록한다.
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Unlock_Attack_Special, "LM.Unlock.Attack.Special", "특수기 해금");
}
