# UE 5.8 공격 몽타주의 모션 워핑

모션 워핑은 몽타주의 지정 구간에서 **루트 모션의 이동과 회전을 월드의 타깃에 맞추는 기능**이다. 루트 모션은 애니메이션의 루트 본에서 추출해 캐릭터 전체에 적용하는 움직임이다. 시길룸의 첫 베기는 검을 드는 동안 플레이어 쪽으로 몸을 돌리고, 타격창이 열리기 전에 방향 보정을 끝내는 구성으로 시작한다. [Epic 모션 워핑](https://dev.epicgames.com/documentation/ko-kr/unreal-engine/motion-warping-in-unreal-engine) · [Epic 루트 모션](https://dev.epicgames.com/documentation/ko-kr/unreal-engine/root-motion-in-unreal-engine)

## 워프 타깃과 몽타주 창

공격을 시작하기 전에 보스의 `Motion Warping` 컴포넌트에 워프 타깃을 이름으로 등록한다. 엔진은 몽타주의 `Motion Warping` Notify State 구간을 읽고, 활성 구간에서 같은 이름의 타깃을 찾아 루트 모션을 보정한다. 첫 보정 시점에 타깃이 없으면 해당 창의 모디파이어가 비활성화된다. 창의 종료 시점이 지나면 원본 루트 모션이 이어진다. [Epic 몽타주 설정](https://dev.epicgames.com/documentation/ko-kr/unreal-engine/motion-warping-in-unreal-engine) · UE 5.8 엔진 소스 `UMotionWarpingComponent::UpdateWithContext`, `URootMotionModifier_Warp::Update`

| 선택 | 동작 |
| --- | --- |
| `Skew Warp` | 창의 끝을 기준으로 타깃에 맞도록 이동과 회전을 보정한다. 두 성분은 각각 켤 수 있다. |
| `Rotation Type = Facing` | 타깃의 위치를 바라보도록 수평 방향을 계산한다. |
| `Rotation Type = Default` | 등록한 타깃의 회전에 맞춘다. 도착 방향을 직접 지정할 때 사용한다. |
| `Follow Component` 켬 | 워핑 중 대상 컴포넌트의 현재 위치를 읽는다. 준비 동작 중 움직이는 플레이어를 따라볼 때 사용한다. |
| 위치 또는 트랜스폼으로 등록 | 등록 시점의 값을 사용한다. 돌진의 도착점을 미리 확정할 때 쓸 수 있다. |

[Epic 워프 설정](https://dev.epicgames.com/documentation/ko-kr/unreal-engine/motion-warping-in-unreal-engine) · [컴포넌트 기반 타깃 등록 API](https://dev.epicgames.com/documentation/unreal-engine/API/Plugins/MotionWarping/UMotionWarpingComponent/AddOrUpdateWarpT-_1?application_version=5.8) · UE 5.8 엔진 소스 `URootMotionModifier_Warp::GetTargetRotation`

## 시길룸 `Attack01` 설정

1. `BP_LM_Sigillum`에 **Motion Warping** 컴포넌트를 추가한다. `Lumia.uproject`에서 플러그인은 활성화돼 있다. `A_Sigillum_Attack01`에서 `Enable Root Motion`, `ABP_LM_Sigillum`의 Class Defaults에서 `Root Motion from Montages Only`를 확인한다. [Epic AnimBP 편집기](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-blueprint-editor-in-unreal-engine)
2. `AM_LM_Boss_Attack01`의 Notify 트랙에 **Add Notify State → Motion Warping**을 추가한다. 창의 시작은 검을 드는 동작, 끝은 첫 `LM Attack Hit Window`가 열리기 직전으로 잡는다. `Skew Warp`, `Warp Target Name = LMAttackTarget`, `Warp Point Anim Provider = None`(캐릭터 루트 기준), `Warp Translation` 끔, `Warp Rotation` 켬, `Rotation Type = Facing`으로 설정한다. 이동 보정을 끄면 애니메이션의 로컬 이동량을 사용하며, 몸이 돌면 월드에서 전진하는 방향도 달라질 수 있다. [Epic 워프 설정](https://dev.epicgames.com/documentation/ko-kr/unreal-engine/motion-warping-in-unreal-engine)
3. 테스트 입력에서 보스 컴포넌트의 `Add or Update Warp Target from Component`를 호출한다. 이름은 `LMAttackTarget`, 대상 컴포넌트는 플레이어의 `Get Root Component`, `Follow Component`는 켬으로 둔다. 같은 플레이어와 `GA_LM_SigillumMelee`를 `TryStartMelee`에 전달한다. 공통 공격 진입점에 옮길 때는 대상 검사와 진행 중 공격 검사를 통과한 뒤, GA를 활성화하기 전에 등록한다. [워프 타깃 등록 API](https://dev.epicgames.com/documentation/unreal-engine/API/Plugins/MotionWarping/UMotionWarpingComponent/AddOrUpdateWarpT-_1?application_version=5.8) · [보스 공격 진입점](../../../Source/Lumia/Private/LMCharacter/LMBossMonsterCharacter.cpp#L43)

같은 플레이어를 대상으로 하는 다른 GA도 `LMAttackTarget`을 재사용할 수 있다. 각 몽타주에서 타격 전에 보정할 구간을 지정한다. `Attack01` 안에서 발차기 전에 방향을 다시 맞춰야 하면 발차기 준비 동작에 같은 이름의 창을 추가한다. 공중 레이저는 `Facing`으로 수평 방향을 맞추고, 발사 프레임의 빔 방향은 `LMLaserStart` 소켓 회전으로 결정한다. [Epic 워프 설정](https://dev.epicgames.com/documentation/ko-kr/unreal-engine/motion-warping-in-unreal-engine)

## 돌진에서 이동까지 보정할 때

지상 돌진에 `Warp Translation`을 켤 때는 **플레이어 앞의 정지점**을 타깃 위치로 잡는다. 정지점은 양쪽 캡슐이 겹치지 않고 후속 타격이 닿는 거리로 정한다. 정지점에서 플레이어를 바라보게 하려면 `Add or Update Warp Target from Location and Rotation`에 정지점과 플레이어를 향하는 Yaw를 넘기고 `Warp Rotation`을 켠 다음 `Rotation Type = Default`로 둔다. 실제 이동은 `CharacterMovement`의 충돌 처리와 이동 모드를 따르므로 벽이나 다른 캡슐에 막히면 목표 전에 멈출 수 있다. [위치와 회전으로 타깃 등록](https://dev.epicgames.com/documentation/unreal-engine/BlueprintAPI/MotionWarping/AddorUpdateWarpTargetfromLocatio-_1) · [Epic 루트 모션과 이동 모드](https://dev.epicgames.com/documentation/ko-kr/unreal-engine/root-motion-in-unreal-engine)

## 문제를 확인하는 순서

PIE 콘솔에서 `a.MotionWarping.Debug 3`을 입력하면 `Skew Warp`의 타깃 축과 보정 로그를 볼 수 있다. 첫 베기는 플레이어를 검이 닿는 거리의 측면에 두고, 준비 동작 중 몸이 돌고 첫 타격창이 시작되기 전에 방향 보정이 끝나는지 본다. 디버그를 끄려면 `a.MotionWarping.Debug 0`을 입력한다. UE 5.8 엔진 소스 `MotionWarpingComponent.cpp`의 `FMotionWarpingCVars`, `URootMotionModifier_SkewWarp::ProcessRootMotion`

| 증상 | 먼저 볼 곳 |
| --- | --- |
| 공격이 시작되지 않음 | `TryStartMelee`에 전달한 대상과 공격 클래스, 근접 사거리, 시야를 확인한다. |
| 몽타주는 재생되는데 몸이 돌지 않음 | 보스 컴포넌트, 루트 모션 설정, 타깃 이름, 등록 시점과 Notify State 구간을 확인한다. |
| 몸은 도는데 칼날이 비켜감 | 첫 타격 프레임에서 실제 칼날 궤적과 플레이어 위치를 비교한다. 일정한 각도 차이가 있으면 `Additional Rotation Offset`의 Yaw를 조정한다. |
| 몸은 돌지만 검 피해가 들어가지 않음 | Hit Window와 공격 DA를 확인한다. 타격 판정은 본체 메시를 먼저 검사한다. 검 소켓이 `WeaponMesh`에 있다면 `LeaderPoseComponent`가 본체 메시를 가리키는지, 해당 타격창의 모든 시작·끝 소켓이 `WeaponMesh`에 있는지 확인한다. |

[보스 시작 조건](../../../Source/Lumia/Private/LMCharacter/LMBossMonsterCharacter.cpp#L43) · [타격창과 공격 DA](../../../Source/Lumia/Private/LMCombat/LMAbilityTaskWeaponHitTrace.cpp#L55) · [스윕 소켓 조회](../../../Source/Lumia/Private/LMCombat/LMAbilityTaskWeaponHitTrace.cpp#L293)
