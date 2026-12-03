# 몬스터 전투 가이드 · 공격 GA와 모션 워핑

[노션 팀 위키에서 보기](https://app.notion.com/p/426b2fadd6f3809db505f60140f70183)

## 기능별 담당 위치

### 공격 선택과 재생

- **능력 부여** — `BP_LM_Boss.AttackSet`에 `DA_LM_BossAbilities`를 지정한다. 보스의 `BeginPlay`에서 이 세트의 GA(게임플레이 어빌리티)를 ASC(어빌리티 시스템 컴포넌트)에 부여한다. `TryStartMelee`는 여기서 받은 핸들로 공격을 시작한다. [능력 부여 코드](../../../Source/Lumia/Private/LMCharacter/LMBossMonsterCharacter.cpp#L36)
- **패턴 선택** — `ST_LM_Boss`의 전역 `P1NormalPatterns`는 일반기 후보, `P1UltimatePattern`은 궁극기 설정이다. `Phase1 → Attack → AttackUlti`가 궁극기 클래스를 받아 실행한다. [보스 StateTree](../../../Content/LMCharacter/LMBoss/ST_LM_Boss.uasset)
- **몽타주 재생** — `GA_LM_BossAttackBase`가 자식 GA의 `AttackMontage`를 `PlayAttackMontage`로 재생한다. 몽타주 완료·취소 시 GA도 종료된다. 출력 슬롯은 `ABP_LM_Boss → BossBase → Locomotion → DefaultSlot`이다. [보스 부모 GA](../../../Content/GAS/GA/Boss/GA_LM_BossAttackBase.uasset) · [몽타주 재생 코드](../../../Source/Lumia/Private/LMCombat/LMAttackAbility.cpp#L166)

### 이동·피격·그로기

#### 1페이즈 접근 전이

`ST_LM_Boss → Phase1 → Approach`의 첫 상태는 `Chase`다. 두 이동 태스크의 `Target Actor`는 `Actor.TargetPlayer`에 연결한다. 속도 상한은 상태 진입 시 지정하고, 전이는 내장 `Move To`의 도착 결과로 처리한다. [보스 StateTree](../../../Content/LMCharacter/LMBoss/ST_LM_Boss.uasset) · [이동 태스크 진입·이탈](../../../Source/Lumia/Private/LMCharacter/LMBossApproachTask.cpp#L8) · [속도 상한 적용](../../../Source/Lumia/Private/LMCharacter/LMBossMonsterCharacter.cpp#L58)

| 상태 | 속도 상한 | `Move To` 도착 판정 | 성공 전이 |
| --- | --- | --- | --- |
| `Chase` | 600cm/s | 수평 반경 488.55cm. 양쪽 캡슐 반경 제외, 부분 경로 끔 | `Walk` |
| `Walk` | 300cm/s | 도착 반경 5cm. 보스·플레이어 캡슐 반경 포함 옵션 켬 | `AttackUlti` |

- **거리 기준** — 전진 걷기 원본 `AS_LM_Boss_Walk_F`의 한 걸음은 약 97.71cm다. 다섯 걸음에 해당하는 488.55cm를 추격 도착 반경으로 쓴다.
- **가까이서 시작** — 처음부터 추격 반경 안이면 `Chase`가 즉시 성공해 바로 걷는다.
- **보행 중 플레이어 후퇴** — 488.55cm 밖으로 다시 나가도 이번 접근은 300cm/s로 계속 따라간다.
- **이동 실패** — 어느 쪽이든 실패하면 부모 `Approach`의 실패 전이로 `RetryWait`에 들어간다. 0.3초 뒤 `Approach`부터 다시 시작한다.

#### 로코모션과 전투 반응

`ULMMonsterAnimInstance::NativeUpdateAnimation`은 보스의 **실제 수평 속도와 몸체 기준 이동 방향**을 읽는다. `BS_BossLocomotion`은 실제 속도 0·300·600cm/s에 각각 대기·걷기·비행 포즈를 배치하고 그 사이를 보간한다. [애니메이션 값 갱신 코드](../../../Source/Lumia/Private/LMCharacter/LMMonsterAnimInstance.cpp#L18)

피격과 그로기 전환은 `ABP_LM_Boss → AnimGraph → BossBase` 상태 머신에서 관리한다.

| 전투 상황 | 보스 반응과 상태 전환 |
| --- | --- |
| 대기·이동 중 일반 피격 | `BossHit` 이벤트로 `Locomotion → HitReact` 전환. 피격 동작이 끝나면 복귀 |
| 공격 중 일반 피격 | 체력 감소. 진행 중인 공격 몽타주 계속 재생 |
| 플레이어 패링 성공 | 공격·이동 중단. `BossParried` 이벤트로 `Groggy` 진입 후 기본 2초 뒤 복귀 |

`ParryKick`은 보스 공격 이름이다. 플레이어 패링은 공용 피해 경로에서 판정하며, 성공 시 보스 캐릭터가 그로기를 시작한다. [피격·그로기 처리](../../../Source/Lumia/Private/LMCharacter/LMBossMonsterCharacter.cpp#L68) · [보스 ABP](../../../Content/LMCharacter/LMBoss/ABP_LM_Boss.uasset)

### 타격 판정과 궤적 보정

- **공용 피해** — 몽타주의 `LM Attack Hit Window`는 타격 시간, 공격 데이터 에셋(DA)은 피해량·소켓 쌍·반경·채널을 정한다. `ULMAbilityTaskWeaponHitTrace`는 창마다 대상별로 `ReceiveCombatDamage`를 한 번 호출한다. [타격창 이벤트](../../../Source/Lumia/Private/LMCombat/LMAnimNotifyStateAttackHitWindow.cpp) · [피해 전달 코드](../../../Source/Lumia/Private/LMCombat/LMAbilityTaskWeaponHitTrace.cpp#L563)
- **몸 전체 워핑** — `ANS_LM_BossAttackWarp`의 워핑 구간이 열리면 GA가 `RegisterAttackWarp`에 목표 액터를 전달한다. `FollowWarpTarget`은 목표 위치와 몸의 방향을 갱신한다. 접촉형 공격은 타격창이 열리는 순간 목표를 고정한다. [워프 등록·고정](../../../Source/Lumia/Private/LMCombat/LMAttackAbility.cpp#L84) · [목표 갱신](../../../Source/Lumia/Private/LMCharacter/LMBaseCharacter.cpp#L467)
- **고정 레이저** — 같은 본에 있는 `LMLaserTraceStart`와 `LMLaserTraceEnd` 사이 1,000cm를 공용 타격창으로 판정한다. [레이저 DA](../../../Content/LMCharacter/LMBoss/Data/DA_LM_Boss_Laser.uasset) · [레이저 몽타주](../../../Content/LMCharacter/LMBoss/BossAnimation/Combat/AM_LM_Boss_Attack_Laser.uasset)
- **Attack06 회전 칼날** — `ANS_LM_BossBladeFlight`가 30fps 기준 68~145프레임 동안 원본 칼날 궤적을 플레이어 방향과 거리에 맞춘다. ABP는 `DefaultSlot` 다음에서 `Bone_WeaponProp029`에 보정된 위치를 적용한다. [칼날 ANS](../../../Content/LMCharacter/LMBoss/BossAnimation/Notifies/ANS_LM_BossBladeFlight.uasset)

## 보스 1페이즈에 공격 GA 추가

### 1. 몽타주와 공격 데이터 준비

보스 스켈레톤의 애님 시퀀스(AS)에서 **우클릭 → Create → Create AnimMontage**를 선택한다. 몽타주(AM)의 슬롯은 `DefaultSlot`으로 지정한다.

공격 부위에 맞는 DA가 있으면 재사용하고, 없으면 `LMAttackData`를 만든다.

| DA 항목 | 설정 |
| --- | --- |
| `Base Damage` | 기본 피해량 |
| `Trace Socket Pairs` | `Start Socket`과 `End Socket`에 공격 부위의 시작·끝 소켓 지정 |
| `Trace Radius` | 소켓 궤적의 판정 반경 |
| `Trace Channel` | `LMCombatHit` |

한 타격창의 소켓 쌍은 모두 같은 메시에 둔다. 본체 메시와 본체 포즈를 따르는 메시 중 하나를 사용한다. [소켓 메시 선택 코드](../../../Source/Lumia/Private/LMCharacter/LMBaseCharacter.cpp#L442)

### 2. 몽타주에 타격창 배치

1. Notify 트랙에서 **Add Notify State → LM Attack Hit Window**를 선택한다.
2. 무기가 닿기 시작하는 프레임부터 판정을 끝낼 프레임까지 창을 늘린다. `Montage Tick Type`은 `Branching Point`로 지정한다.
3. 시작과 끝을 **같은 섹션 안쪽**에 둔다. 길이는 0보다 커야 한다. 두 타격창이 겹치거나 끝과 시작이 맞닿으면 판정이 중단되므로 창 사이에 간격을 둔다. [타격창 검사 코드](../../../Source/Lumia/Private/LMCombat/LMAbilityTaskWeaponHitTrace.cpp#L44)

### 3. 자식 GA 생성과 능력 부여

`/Game/GAS/GA/Boss/GA_LM_BossAttackBase`의 자식 블루프린트를 만든다. 재생과 종료는 부모 GA가 처리하고 포즈는 기존 ABP 슬롯을 사용한다.

- **자식 GA → Class Defaults → Attack Montage**에 1단계의 AM을 지정한다.
- **자식 GA → Class Defaults → Attack Data**에 기본 DA를 지정한다. 이 값이 있어야 `PlayAttackMontage`가 타격 태스크를 생성한다.
- 한 몽타주에서 타격 부위가 바뀌면 **해당 타격창 → Attack Data Override**에 그 부위의 DA를 지정한다. [기본 DA와 태스크 생성](../../../Source/Lumia/Private/LMCombat/LMAttackAbility.cpp#L236)

`DA_LM_BossAbilities → Abilities → +`에서 새 GA를 `Ability Class`로 지정한다. `Ability Level`은 `1`로 설정하고 `Input Tag`는 비워 둔다. 이 세트는 `BP_LM_Boss → Class Defaults → Attack Set`에 연결돼 있다. [보스 능력 세트](../../../Content/LMCharacter/LMBoss/Data/DA_LM_BossAbilities.uasset)

**기존 보스 공격의 피해 설정**

| GA | 현재 설정 |
| --- | --- |
| 레이저 | 기본 DA에 `DA_LM_Boss_Laser` 지정. 두 소켓으로 피해 판정. [레이저 GA](../../../Content/GAS/GA/Boss/GA_LM_Boss_Laser.uasset) |
| 돌진 | 몽타주에 타격창 2개 배치. GA의 기본 `Attack Data`는 비어 있음 |
| `ParryKick` | GA의 기본 DA와 몽타주 타격창 모두 비어 있음 |
| `Attack06` | GA의 기본 DA가 비어 있음. 몽타주에는 칼날 비행 ANS만 배치 |

공용 피해를 연결하려면 돌진 GA에 기본 DA를 지정한다. `ParryKick`과 `Attack06`은 기본 DA를 지정하고 실제 접촉 프레임에 타격창도 배치한다.

### 4. StateTree에 일반기 후보 등록

`ST_LM_Boss`의 **전역 Parameters → P1NormalPatterns → +**에서 `F_LM_BossAttackPattern` 항목을 추가한다.

- `AttackClass` — 능력 세트에 부여한 GA 클래스
- `DistanceGroup` — 공격 **시작 시점**의 거리 그룹. `Near` 또는 `Far`

현재 일반기 후보는 돌진, 레이저, `ParryKick`, `Attack06`이다. 궁극기는 `P1UltimatePattern`에 따로 저장한다. [패턴 구조체](../../../Content/LMCharacter/LMBoss/Data/F_LM_BossAttackPattern.uasset) · [보스 StateTree](../../../Content/LMCharacter/LMBoss/ST_LM_Boss.uasset)

### 5. 일반기 추첨과 실행 연결 · ST-05 후속 작업

현재 `Phase1 → Attack → Sprint`는 실행 태스크가 비어 있다. 후보 배열을 실제 시전에 연결하는 **일반기 추첨은 ST-05에서 구현할 부분**이다.

1. 현재 거리에서 시작할 수 있는 후보 중 직전에 **실제로 시전한** 패턴을 제외하고 균등 추첨한다. 후보가 없으면 접근·대기로 전환한다.
2. 선택한 `AttackClass`와 `Actor.TargetPlayer`를 `TryStartMelee`에 전달한다. 반환한 실행 번호 `Run`이 0보다 클 때 직전 패턴을 갱신한다.
3. 기존 `AttackUlti`처럼 `Run`을 보관하고 `OnMeleeFinished`를 구독한다. 같은 실행이 끝나면 상태를 종료하고, 도중에 상태를 이탈하면 그 실행을 취소한다. [기존 궁극기 실행 태스크](../../../Content/LMCharacter/LMBoss/BP_LM_Boss_Attack_P1Ulti_Task.uasset)

| 태스크 입력 핀 | 현재 `AttackUlti`의 바인딩 | 일반기 태스크에 연결할 값 |
| --- | --- | --- |
| `Boss` | `Actor` | `Actor` |
| `Player` | `Actor.TargetPlayer` | `Actor.TargetPlayer` |
| `Attack Class` | `Parameters → P1UltimatePattern → AttackClass` | 추첨한 항목의 `AttackClass` |

보라색 `Attack Class` 핀은 클래스 하나를 받는다. 바인딩에서 `P1UltimatePattern`을 펼쳐 그 안의 `AttackClass`를 선택한다.

**`TryStartMelee`의 시전 조건**은 수평 거리 200cm 이내(`MeleeRange`), 발 높이 차 100cm 이하, AI 시야 확보다. 레이저의 1,000cm는 발사 후 타격 길이다.

200cm 밖에서 시작할 공격은 StateTree의 거리 조건과 `TryStartMelee`의 허용 범위를 함께 조정한다. [시작 조건과 반환값](../../../Source/Lumia/Private/LMCharacter/LMBossMonsterCharacter.cpp#L124)

## 다른 몬스터에 모션 워핑 추가

`BP_LM_MiddleMob`의 `Attack Ability Class`는 `GA_LM_MiddleMobBasicCombo`다. 필드 몬스터는 이 GA를 직접 부여하고 `TryStartBasicAttack`에서 해당 핸들을 실행한다. 기존 콤보의 공격권과 실행 경로를 그대로 사용한다. [필드 몬스터 능력 부여](../../../Source/Lumia/Private/LMCharacter/LMFieldMonsterCharacter.cpp#L180) · [기본 공격 실행](../../../Source/Lumia/Private/LMCharacter/LMFieldMonsterCharacter.cpp#L771)

### 1. 캐릭터와 애니메이션 설정

1. **캐릭터 BP** — 현재 중형·소형 몬스터 BP에는 `Motion Warping` 컴포넌트가 없다. 중형에 적용하려면 `BP_LM_MiddleMob → Components → Add → Motion Warping`을 선택한다.
2. **시퀀스** — `AS_LM_MiddleMob_Attack01~04`는 모두 `Enable Root Motion`이 꺼져 있다. 첫 주먹은 `AS_LM_MiddleMob_Attack01`의 루트 본 움직임을 확인한 뒤 이 값을 켠다.
3. **ABP** — `ABP_LM_MiddleMob`에는 이미 `Root Motion from Montages Only`와 `MonsterState → Alive → DefaultSlot`이 설정돼 있다. 이 슬롯으로 기존 콤보를 재생한다. [중형 몬스터 ABP](../../../Content/LMCharacter/LMMonster/ABP_LM_MiddleMob.uasset) · [Epic 모션 워핑 설정](https://dev.epicgames.com/documentation/unreal-engine/motion-warping-in-unreal-engine)

### 2. 몽타주에 워핑 구간 배치

`AM_LM_MiddleMob_BasicCombo`의 첫 타격창은 약 **0.534초**에 열리고 `DA_LM_MiddleMobLeftPunch`를 사용한다.

1. 준비 동작에 **Add Notify State → ANS_LM_BossAttackWarp**를 넣는다.
2. 워핑 창의 끝을 첫 접촉 프레임에 맞춘다. 기존 타격창과 콤보 섹션 알림의 시점은 유지한다. [중형 몬스터 콤보 AM](../../../Content/LMCharacter/LMMonster/MiddleMob_Animation/AM_LM_MiddleMob_BasicCombo.uasset)

`/Game/LMCharacter/LMBoss/BossAnimation/Notifies/ANS_LM_BossAttackWarp`는 `MotionWarpingComp → Get Owner`로 소유자에게 이벤트를 보낸다. 필드 몬스터에서도 같은 ANS를 쓴다. [워핑 ANS](../../../Content/LMCharacter/LMBoss/BossAnimation/Notifies/ANS_LM_BossAttackWarp.uasset)

| 워핑 ANS의 공통 항목 | 설정 |
| --- | --- |
| `Root Motion Modifier` | `Skew Warp` |
| `Warp Point Anim Provider` | `None` |
| `Warp Target Name` | 해당 워핑 구간의 이름. 비워 두면 GA가 목표를 등록하지 않음 |
| `Rotation Type` | `Default`. 공용 코드가 계산한 목표 Yaw를 따름. [목표 방향 계산](../../../Source/Lumia/Private/LMCharacter/LMBaseCharacter.cpp#L483) |

**몸만 돌릴 때**는 `Warp Rotation`을 켜고 `Warp Translation`을 끈다. 워핑 ANS의 `Attack Data`는 비워도 된다.

**전진하면서 주먹을 맞출 때**는 `Warp Rotation`과 `Warp Translation`을 켠다. 지상 공격은 `Ignore Z Axis`도 켠다.

전진 거리를 보정하려면 **워핑 ANS의 `Attack Data`**에 `DA_LM_MiddleMobLeftPunch`를 지정한다. 공용 코드는 워핑 종료 포즈에서 첫 소켓 쌍(`LM_LeftPunchStart`, `LM_LeftPunchEnd`)의 중점이 목표에 닿도록 이동 거리를 계산한다. [접촉 위치 계산](../../../Source/Lumia/Private/LMCharacter/LMBaseCharacter.cpp#L544)

### 3. GA의 실행 핀 연결

`GA_LM_MiddleMobBasicCombo → EventGraph`를 연다. `Commit Ability`의 반환값을 받는 `Branch`의 **True** 핀과 `Play Attack Montage` 사이에 `Wait Gameplay Event` 두 개를 넣는다.

보스 부모 GA의 캐스트 대상은 `BP_LM_Boss`다. 필드 몬스터에서는 `Get Avatar Actor from Actor Info.Return Value`를 `Cast To LMFieldMonsterCharacter.Object`에 연결한다. [중형 몬스터 GA](../../../Content/GAS/GA/GA_LM_MiddleMobBasicCombo.uasset)

```text
Commit Ability → Branch
  True  → Cast To LMFieldMonsterCharacter
          → Wait Gameplay Event ①   LM.Event.Combat.Warp.Begin
          → Wait Gameplay Event ②   LM.Event.Combat.HitWindow.Begin
          → Play Attack Montage     AM_LM_MiddleMob_BasicCombo
  False → End Ability
```

①과 ②는 각각 **Then** 핀으로 다음 노드를 실행한다. 몽타주 재생 전에 두 이벤트를 구독해야 첫 워핑 구간과 첫 타격창의 시작을 받을 수 있다.

| 두 `Wait Gameplay Event` 노드의 옵션 | 설정 이유 |
| --- | --- |
| `Only Match Exact` 켬 | 지정한 이벤트 태그만 수신 |
| `Only Trigger Once` 끔 | 같은 콤보에서 다음 워핑 구간과 타격창도 수신 |
| `Optional External Target` 비움 | 공격자 자신의 이벤트 수신 |

### 4. 이벤트 수신 핀 연결

이벤트를 받으면 `Event Received` 핀이 실행된다. 두 함수의 호출 대상은 현재 GA(`Self`)다.

| 출력 핀 | 연결할 입력 핀 |
| --- | --- |
| ① `Event Received` | `Register Attack Warp` 실행 핀 |
| ① `Payload` | `Register Attack Warp.Payload` |
| `As LMFieldMonsterCharacter → Get Target Player` | `Register Attack Warp.Target Actor` |
| ② `Event Received` | `Lock Attack Warp` 실행 핀 |
| ② `Payload` | `Lock Attack Warp.Payload` |

`Register Attack Warp.Rotation Only Target`은 `None`으로 둔다. 특정 구간을 회전 전용으로 고정할 때만 그 워프 이름을 지정한다. [필드 몬스터의 표적 조회](../../../Source/Lumia/Public/LMCharacter/LMFieldMonsterCharacter.h#L74)

접촉형 워프는 **타격창이 열릴 때** 목표를 고정한다. 회전 전용 워프는 워핑 구간 동안 목표 방향을 추적한다. GA가 종료·취소되면 등록한 타깃을 정리한다.

다른 몬스터에는 해당 몬스터의 표적과 타격 부위의 소켓 쌍을 연결한다. [워프 등록·고정 코드](../../../Source/Lumia/Private/LMCombat/LMAttackAbility.cpp#L84)

## 증상별 확인 위치

- **직접 실행한 GA는 재생되지만 AI가 선택하지 않을 때** — `DA_LM_BossAbilities`에 부여된 클래스와 `P1NormalPatterns`의 클래스를 대조한다. 선택 태스크가 그 클래스로 `TryStartMelee`를 호출하는지 확인한다.
- **몽타주는 재생되지만 피해가 없을 때** — GA의 기본 `Attack Data`부터 확인한다. 타격창의 `Branching Point`와 섹션 경계, DA의 소켓 쌍·`LMCombatHit` 채널도 확인한다.
- **워핑 구간에서 회전·전진 보정이 없을 때** — 캐릭터의 `Motion Warping` 컴포넌트, AS의 루트 모션, `Warp.Begin` 구독 시점과 `Target Actor`를 확인한다. 전진 보정에는 워핑 ANS의 DA와 첫 소켓 쌍도 필요하다. 다른 동작이 같은 이름의 타깃을 먼저 등록한 경우 공용 GA는 그 타깃을 덮어쓰지 않는다.
