# 테라리움 DNA 퍼즐 — main 배치와 문구 편집 가이드

문서 기준: 2026-11-30 · UE 5.8.4 · 현재 DNA 복원·배양 구현

기존 기술위키: [DNA 복원·배양 퍼즐 · 구조와 디자이너 설정](https://app.notion.com/p/425b2fadd6f38121a9a8c1133f957c5a)

## 1. 누가 어디까지 작업하나

**디자이너는 3번 배치 → 4번 문구·디자인 → 7번 진행 점검 순서로 따라 한다.** 5번은 C++ 담당자용이며, 6번은 아직 제공되지 않는 기능이다.

| 구분 | 작업할 곳 | 가능한 작업 |
|---|---|---|
| 에디터 — 맵 설정 | Outliner에서 액터 선택 → Details | 위치·부모 관계·입력 영역·액터 연결·감압판 순서·배양 시간 |
| 에디터 — BP·UMG·데이터 | 콘텐츠 브라우저에서 해당 애셋 열기 | 공통 외형, 콘솔 상태 글자, 모니터 디자인, 공개 설명·긴 기록 |
| C++ — 개발자 작업 | 5번의 소스 파일·함수 | 고정된 행동 안내와 DNA 화면, 퍼즐 규칙·일부 시간, 새 편집 항목 추가 |

현재 문구는 **C++·BP·기록 데이터로 나뉜다.** 모든 문구를 액터 Details에서 바꾸는 기능은 아직 없으며 String Table은 사용하지 않는다. `안내 문구`나 `Room Text Table`이라는 새 항목을 찾지 않는다.

이 문서는 배치된 액터와 설정값을 안내한다. 디자이너가 C++를 수정하거나 새 클래스를 만들어야 기존 퍼즐을 옮길 수 있는 것은 아니다. 다만 작업 프로젝트에는 현재 DNA 기능의 코드·에디터 모듈·BP·관련 애셋이 같은 버전으로 준비되어 있어야 한다.

## 2. 플레이 흐름과 현재 진행 조건

**입장 안내 → DNA 네 쌍 연결 → 검사대 E로 샘플 수령 → 콘솔 E로 불빛 확인 → 감압판 순서 입력 → 관측창 공개·설명 → 배양대 E로 DNA 투입 → 배양 완료 후 E로 복원 기록 열람**

| 순간 | 실제로 바뀌는 것 |
|---|---|
| DNA 네 쌍 복원 | 검사대에서 수령용 캡슐이 배출되고 모니터가 Page1로 전환 |
| 검사대에서 E로 샘플 수령 | 캡슐이 숨겨지고 샘플 보유 상태가 됨. 콘솔 사용 가능 |
| 감압판 정답 성공 | 배양 전력 공급, 차광판 이동, 관측 조명 켜짐 |
| 공개 대기 시간 경과 | 모니터 Page2 전환 후 공개 설명 진행 |
| 배양대에서 E | 샘플·전력 조건을 만족하면 배양용 캡슐 표시, 진행률·발광 변화 |
| 배양 안정 후 E | 기존 Lore 창으로 복원 기록 열람 |

**설명을 다 듣는 것은 권장 체험 순서다. 현재 투입 조건에는 설명 종료가 포함되지 않는다.** 전력이 켜진 뒤에는 설명 중에도 DNA를 투입할 수 있다. 배양 완료 시 모니터가 별도의 새 페이지로 바뀌는 기능도 없다. 이 차이는 6번에 따로 정리했다.

## 3. 언리얼 에디터 — main 배치 따라하기

### 3-1. 원본 맵과 애셋 준비

1. 플레이를 종료하고 편집 중인 내용을 저장한다.
2. 이번 이관의 원본으로 `Map_Demo1`을 연다.
3. Outliner에서 `LM_DNAScanner`, `LM_TerrariumControl`, `LM_TerrariumStory`를 검색해 방의 동작 액터를 찾는다. 선택 후 `F`로 해당 위치로 이동할 수 있다.

| 용도 | 위치 |
|---|---|
| 이번 이관의 원본 배치 | `/Game/BigStarStation/Maps/Map_Demo1` |
| 별도로 저장된 독립 방 | `/Game/_BP/LMPuzzle/LMItem/LMTerrarium/LMMaps/LV_LM_TerrariumRoom` |
| 공용 BP·모니터·샘플·기록 | `/Game/_BP/LMPuzzle/LMItem/LMTerrarium` |
| 기록 데이터 | 위 폴더의 `LMRecords` |

두 원본 맵의 인스턴스 수정은 자동 동기화되지 않는다. 한 번의 이관에서는 하나의 맵을 기준으로 삼는다. 아래 액터 이름은 **Outliner의 배치 이름**이며, 콘텐츠 브라우저의 BP 이름과 다를 수 있다.

### 3-2. 설정된 액터 묶음을 복사

| 묶음 | 선택할 액터 | 하는 일 |
|---|---|---|
| 진행 관리자 | `LM_TerrariumStory` | 입장 안내·샘플·전력·배양·공개 설명 |
| DNA 검사대 | `LM_DNAScanner` + `LM_DNASample` | DNA 화면과 배출·수령 |
| 콘솔과 판 | `LM_TerrariumControl` + `LM_PressurePlate_A/B/C` | 시범·순서 판정 |
| 배양 장치 | `LM_SampleDisplay` + `LM_CultureAccess` + `LM_DNACultureSample` | 실물 배양대·E 입력·배양 캡슐 |
| 기록 모니터 | `LM_ArchiveAccess` + 해당 모니터 외형 | 월드 화면과 E 기록 열람 |
| 공개 장치 | `LM_Terrarium_Shutter_0` + 관측 조명 + 유리·생태공간 | 숨겨진 풍경 공개 |
| 정비 기록 | `LM_IssueRecord` 또는 main의 대응 기록 장치 | 정비·지원 기체 기록. 퍼즐 선행 잠금 조건은 아님 |

1. Outliner에서 동작 액터와 필요한 자식 액터를 함께 선택한다. 접힌 부모만 선택하고 캡슐·입력 장치를 빠뜨리지 않는다.
2. `Ctrl+C`로 복사한다. `Ctrl+X`로 원본을 옮기지 않는다.
3. main 맵을 열고 퍼즐이 들어갈 레벨을 작업 레벨로 지정한다. 서브레벨을 쓰면 Levels 창에서 해당 레벨을 Current로 지정한다.
4. `Ctrl+V`로 함께 붙여넣는다. 같은 이름 뒤에 숫자가 붙으면 새 방의 액터를 기준으로 구분한다.
5. 3-3의 표대로 참조를 지정하고, 그다음 디자인한 위치로 이동한다.

**`LM_ArchiveAccess`의 `ArchiveScreen`과 `LM_CultureAccess`의 `CultureReadout`은 기존 배치 인스턴스에 추가된 부품이다.** 공용 `BP_LM_ArchiveControl`을 새로 놓는 것만으로 이 둘이 생기지는 않는다. 기존 맵의 완성된 액터를 복사한다.

핵심 동작 액터는 **같은 레벨(ULevel)**에 둔다. Persistent Level과 별도 서브레벨에 나눠 놓으면 같은 화면에 보여도 연결 조건에 걸릴 수 있다. Outliner 폴더는 정리용이며 레벨이나 부모 관계를 대신하지 않는다.

기존 물통·밸브·`LM_BackupGrower`는 현재 진행에 필요하지 않다. 디자인한 방의 벽·바닥·생태 배경은 활용하고, 기존 방의 건축물 전체를 겹쳐 가져올 필요는 없다.

### 3-3. 콘솔과 Story의 Details 연결

**먼저 `LM_TerrariumControl` 선택 → Details.** 항목이 보이지 않으면 검색창에 속성 이름을 넣고, 스포이트로 main에 붙여넣은 대상을 지정한다.

| Details 항목 | 지정할 대상 |
|---|---|
| Terrarium → `DNA Scanner` | 같은 방의 `LM_DNAScanner` |
| Terrarium → `Story` | 같은 방의 `LM_TerrariumStory` |
| Terrarium → `Plate Order` | 3개. 기본은 **0=B, 1=A, 2=C** |
| `Shutter` | 같은 방의 차광판 |

판은 서로 다른 액터 3개를 지정한다. 같은 판을 두 콘솔에서 공유하지 않는다.

**다음으로 `LM_TerrariumStory` 선택 → Details.**

| 카테고리·항목 | 지정할 대상·값 |
|---|---|
| Archive → `Sample Access` | `LM_DNAScanner` |
| Presentation → `Capsule` | 수령용 `LM_DNASample` |
| Archive → `Culture Access` | `LM_CultureAccess` |
| Presentation → `Culture Sample` | 배양용 `LM_DNACultureSample` |
| Archive → `Archive Access` | `LM_ArchiveAccess` |
| Archive → `Issue Record` | 해당 정비 기록 장치 |
| Presentation → `Observation Lights` | 공개 시 켤 관측 조명. 원본은 3개 |
| Presentation → `Reveal Reading` | `LMRecords/DA_LM_Narration` |
| Presentation → `Culture Seconds` | 배양 시간. 기본 **4초** |
| Presentation → `Shutter Seconds` | 공개 설명 전 대기. 기본 **3초** |

**수령용 캡슐과 배양용 캡슐은 서로 다른 액터다.** `Capsule`과 `Culture Sample`에 같은 액터를 지정하지 않는다.

**마지막으로 기록 장치 선택 → 컴포넌트 목록의 `LMInteraction` → `Lore Data`.**

| 장치 | 연결할 기록 |
|---|---|
| `LM_ArchiveAccess` | `DA_LM_Archive` |
| `LM_CultureAccess` | `DA_LM_Backup` |
| `LM_IssueRecord` | `DA_LM_Maintenance` |

데이터의 Advanced → `Widget Class`는 기존 Lore 창 설정을 유지한다. 스캔 힌트를 사용할 장치는 `Scan Clue Actor`도 새 방의 해당 소품으로 맞춘다. 스캔은 필수 진행 조건이 아니다.

Owner는 실행 시 기존 기능이 연결한다. 배치를 위해 임의의 Owner를 설정할 필요는 없다. 액터 참조는 신호 전달, 부모·자식 관계는 함께 이동하는 공간 관계다.

### 3-4. 디자인한 방에 위치 맞추기

추천 동선은 **입구·검사대 → 중앙 콘솔·판 → 관측창 → 옆 배양대·모니터**다. 정확한 좌표는 방 디자인에 맞추되 아래 조건을 유지한다.

| 대상 | 에디터에서 할 일 | 유지할 조건 |
|---|---|---|
| Story | `Entrance` 박스를 입구 동선에 배치 | 플레이어가 통과할 수 있는 Trigger 영역 |
| 검사대 | 액터 전체와 부착 캡슐을 함께 이동 | `UseZone`이 장치 앞 플레이어 자리까지 닿음 |
| 수령 캡슐 | 배출구의 최종 표시 위치에 배치 | 루트 `Movable`. 시작 때 상대 Z가 64cm 낮아지고 복원 후 1.6초 동안 올라옴 |
| 콘솔 | 판 3개의 시범 불빛이 보이는 위치 | `UseZone` 접근 가능, 시야를 막는 소품 없음 |
| 감압판 | 액터 전체를 바닥 높이와 동선에 맞춤 | `Surface`, `StepZone`, `ContactStrip` 유지. 판 위를 다른 충돌 바닥이 덮지 않음 |
| 배양대 | `SampleDisplay`와 자식 장치를 함께 이동 | `CultureAccess`, `DNACultureSample` 부착 유지. E 영역과 상태 글자가 장치 앞에 위치 |
| 모니터 | 외형·입력 장치·화면 위치를 함께 맞춤 | `LM_ArchiveAccess`의 `Sphere`, `ArchiveScreen` 유지 |
| 관측창 | 유리와 생태공간을 미리 배치하고 차광판으로 가림 | 성공 시 새로 생성되는 풍경이 아니라 가림판 뒤의 기존 공간이 드러남 |
| 관측 조명 | 공개할 생태공간을 비추게 배치 | 새 조명은 Story의 `Observation Lights`에도 등록. 일반 실내 조명까지 전부 넣지 않음 |

감압판의 내부 `Surface`만 옮겨 방의 위치를 맞추지 않는다. 눌림 BP가 Surface의 상대 Z를 11↔1로 이동하고 상대 회전을 0으로 맞춘다. 판 위에 별도 충돌 바닥을 얹으면 플레이어가 그 바닥을 밟는 것으로 처리되어 감압판 입력이 안 될 수 있다.

다음 부품은 외형을 바꾸더라도 유지한다.

| 장치 | 보존할 부품·태그 |
|---|---|
| 검사대 | `Inlet`, `JoinedBranch`, `Readout`, `Vein`, `Tip` 태그. 월드 연출 Tip은 3개, 화면 정답은 4쌍 |
| 배양대 | `CultureReadout` 태그를 가진 TextRender 부품 |
| 배양용 캡슐 | 캡슐 자체 컴포넌트의 `CultureSignal` 태그와 Custom Primitive Data 0번을 쓰는 배양 재질 |

검사대 내부 신호 메시·연결 위치를 재구성하면 빛의 흐름과 시간이 달라질 수 있다. 본체 전체 이동과 내부 부품 재설계는 구분한다. `Leaf` 같은 이전 이름이 내부 객체 경로에 남아 있어도 임의로 태그·참조를 지우지 않는다.

### 3-5. DNA 문제와 감압판 순서 설정

**DNA:** 콘텐츠 브라우저 → `BP_LM_DNAScanner` → Class Defaults → DNA Puzzle → `DNA Sequences`.

- 정확히 4개, 각 값은 대문자 A/T/C/G로 된 세 글자, 중복 없음.
- 기본값: `ATG`, `CCA`, `GTC`, `TAC`. 반대편 상보 서열과 정답은 자동 구성된다.
- 네 쌍 완료 후 샘플 배출로 이어진다. Esc로 닫아도 같은 플레이 안에서는 맞춘 연결이 남는다.
- 현재 이 설정은 BP 기본값이다. 같은 BP를 쓰는 다른 방에도 적용된다. 맵 액터에서 방별 문제를 편집하는 항목은 현재 없다.
- Scan → `Pulse Speed`는 실물 검사대의 신호 속도다. 기본 110이며 UI 완료 대기 시간과 별개다.

**감압판:** main의 `LM_TerrariumControl` → Terrarium → `Plate Order`.

1. 원하는 정답 순서대로 판 3개를 지정한다. 기본은 B→A→C.
2. 콘솔의 시범은 이 배열 순서를 따른다. 판을 다른 위치로 옮겨도 정답은 지정한 액터 순서다.
3. 시범이 끝난 뒤 입력할 수 있다. 플레이어가 실제 해당 판 위에 서야 밟힘으로 처리된다.
4. 오답이면 다시 입력하거나 콘솔에서 시범을 다시 볼 수 있다. 판 사이에는 내려설 공간을 둔다.

현재 시범 시간은 한 판 점등 0.75초, 간격 0.3초다. 이 시간은 C++ 수정 항목이다.

### 3-6. 차광판과 배양 장치 설정

차광판은 닫힌 위치에 두고 루트 Mobility를 `Movable`로 유지한다. 기본 이동은 **현재 상대 위치에서 Z +650cm, 3초**다. 위쪽에 이동 공간을 두고 부모의 기울기로 이동 방향이 바뀌지 않게 한다.

이동을 바꾸려면 `BP_LM_TerrariumPuzzle → EventGraph → ShowPanel → Complete → MoveComponentTo`의 목표 위치·시간을 조정한다. Story의 `Shutter Seconds`는 별도의 공개 대기 시간이므로, 실제 이동 시간과 함께 맞춘다. **Shutter Seconds만 변경해도 차광판 속도가 달라지는 것은 아니다.**

배양은 `LM_SampleDisplay` 외형이 아니라 `LM_CultureAccess`의 E 입력으로 시작한다. `Culture Sample`과 `CultureSignal`이 유지되어야 하며, 완료 시간은 Story의 `Culture Seconds`로 조절한다. 완료 후 같은 장치에서 E로 `DA_LM_Backup` 기록을 연다.

외부 전투실의 진입문은 별도 연결이다. 테라리움 액터 복사만으로 엘리트 전투 완료와 새 방의 문이 자동 연동되지는 않는다. 기존 각성 완료 경로의 `FinishRoom`을 기준으로 main의 문 연결을 담당자와 맞추며, 일반 몬스터 정리 알림으로 바꾸지 않는다.

## 4. 언리얼 에디터 — 문구와 디자인 편집

### 4-1. 바꾸려는 화면부터 고르기

| 바꿀 내용 | 정확한 편집 위치 | 적용 범위·주의 |
|---|---|---|
| 관측창 공개 후 자동 설명 | `LMRecords/DA_LM_Narration → Lines → Sender / Message` | 배열 순서대로 표시. 현재 한 문장 6초 기준 |
| E로 읽는 보존·경비 기록 | `DA_LM_Archive → Title / Lines` | ArchiveAccess의 Lore Data가 실제 원본 |
| 배양 완료 후 E로 읽는 복원 기록 | `DA_LM_Backup → Title / Lines` | 이름은 Backup이지만 현재 내용은 DNA 배양 기록 |
| 정비·지원 기체 기록 | `DA_LM_Maintenance → Title / Lines` | 정비 장치의 Lore Data 연결도 확인 |
| 기록 장치의 E 이름 | 해당 액터 → `LMInteraction → Interaction / UI → Interaction Name` | 배치별 편집 가능. 검사대 완료 후 이름은 코드가 바꾸므로 구분 |
| 검사대의 고정 제목·사용법 표지 | `BP_LM_DNAScanner → Components → Title / ControlHint → Text` | 공통 BP에 반영. 실행 중 갱신되는 Readout과 구분 |
| 실물 모니터 글자·디자인 | `WBP_LM_ArchiveScreen → Designer → ArchivePages → Page0/1/2 → Message0/1/2` | 공통 WBP를 사용하는 화면에 반영 |
| 콘솔 상태 문구 | `BP_LM_TerrariumPuzzle → EventGraph → ShowPanel → 각 상태의 SetText` | PanelText 기본 Text만 바꾸면 실행 중 덮어씀 |
| 입장·샘플 수령·오답·배양 시작 자막 | **현재 C++ 고정 문구 — 5번 참조** | 액터 Details 편집 항목 없음 |
| 검사대 연결 수·완료, 배양 진행률·상태 | **현재 C++ 고정 문구 — 5번 참조** | Readout 기본 Text만 편집해도 런타임 문장은 바뀌지 않음 |
| DNA 퍼즐 화면의 제목·설명·성공·오답·디자인 | **현재 C++ Slate UI — 5번 참조** | 별도의 UMG 편집용 DNA WBP 없음 |

**실물 모니터 화면, E로 여는 Lore 기록 창, DNA 드래그 화면은 서로 다른 화면이다.** `WBP_LM_ArchiveScreen`을 편집해도 DNA 드래그 화면은 바뀌지 않는다.

### 4-2. 방마다 다른 긴 기록을 쓰는 순서

1. `LMRecords`에서 해당 Data Asset을 Duplicate한다. 새 게임 클래스를 만드는 작업은 아니다.
2. 방의 용도가 드러나는 LM 규칙 이름을 정한다. 예: `DA_LM_MainTerrariumNarration`.
3. 복제한 데이터의 `Title`, `Lines → Sender / Message`를 편집하고 저장한다.
4. 공개 설명이면 해당 방 Story의 `Reveal Reading`, E 기록이면 해당 장치 `LMInteraction → Lore Data`에 복제본을 지정한다.
5. 맵도 저장한다. 공용 원본을 수정하면 원본을 참조하는 다른 방도 함께 바뀐다.

공개 설명에는 다음 세 사실을 유지한다: **시설은 인류의 생존 환경을 보존했다 / 경비의 식별 오류로 정상 지원 기체를 공격했다 / 보존 DNA로 유기체 복원을 시작할 수 있다.** 배양 완료 기록은 그 가능성을 확인하고 후속 인류 지원 임무로 이어진다.

### 4-3. 실물 모니터 편집 순서

1. main의 `LM_ArchiveAccess` 선택 → `ArchiveScreen` 컴포넌트 → Widget Class가 `WBP_LM_ArchiveScreen`인지 본다.
2. 해당 WBP를 열고 Designer의 Hierarchy에서 `ArchivePages`를 찾는다.
3. Page0/1/2 안의 Message0/1/2를 선택해 Text, 글꼴, 색, 여백을 편집한다.
4. 기본 Active Widget Index는 0으로 둔다. 에디터에서 Compile·Save 후 사용한다.

| 페이지 | 전환 시점 | 현재 전달하는 내용 |
|---|---|---|
| Page0 | 초기 | DNA 복원 대기 |
| Page1 | 검사대에서 샘플 배출 | 샘플 수령·콘솔·전력 복구 안내 |
| Page2 | 관측창 공개 | 유효 인증·경비 오판·DNA 배양 안내 |

최상위는 `ArchivePages` **WidgetSwitcher**로 유지한다. 그 바깥을 새 Canvas/Border로 감싸거나 페이지 순서를 바꾸면 현재 전환 방식과 맞지 않는다. 레이아웃은 페이지 안에서 편집한다. 배양 완료 시 별도 Page3으로 바뀌는 기능은 없다.

실물 안내판은 `F_LM_TerrariumPanel` 글꼴을 사용한다. 추가한 문자의 일부가 표시되지 않으면 글꼴 Import Options의 문자 목록과 Reimport를 함께 다룬다. DNA 화면의 기본 글꼴과는 별도다.

## 5. C++ — 개발자가 수정할 위치와 전달 방법

**디자이너의 기존 방 이관에는 이 절의 수정이 필요하지 않다.** 에디터에 없는 문구·UI·규칙을 바꿀 때 개발자가 사용하는 안내다. 소스 경로는 프로젝트 루트 기준이다.

### 5-1. 클래스·함수별 담당

| 클래스·파일 | 역할 | 수정할 함수·위치 |
|---|---|---|
| `ALMDNAScanner` — `Source/Lumia/Private/LMPuzzle/LMDNAScanner.cpp` | E 입력, DNA 화면 열기·닫기, 검사대 표시와 완료 알림 | `Interact_Implementation`, `CloseView`, `SendPulse`, `FinishPulse` |
| `FLMDNALinkState` — `Source/Lumia/Private/LMPuzzle/LMDNALinkView.h/.cpp` | 네 쌍 상태와 상보 정답 판정 | `Initialize`, `TryConnect`, `Complement` |
| `SLMDNALinkView` — 같은 View 파일 | DNA 화면의 글자·배치·색·드래그·완료 연출 | `Construct`, `OnPaint`, `NodePoint`, `WirePoint`, `Animate`, `Complete` |
| `ALMTerrariumPuzzle` — `Source/Lumia/Private/LMPuzzle/LMTerrariumPuzzle.cpp` | 콘솔 활성화와 감압판 시범·순서 판정 | `BeginPlay`, `EnableConsole`, `PlayNextLight`, `PressPlate` |
| `ALMTerrariumStory` — `Source/Lumia/Private/LMPuzzle/LMTerrariumStory.cpp` | 샘플·전력·배양 상태와 자막·기록 흐름 | `PresentSample`, `RequestArchiveAccess`, `StartReveal`, `AdvanceReading`, `UpdateCulture` |

BP는 실물 동작을 맡는다. `BP_LM_TerrariumPuzzle`의 ShowPanel/SetPlateLight, `BP_LM_PressurePlate`의 실제 밟힘, `BP_LM_ArchiveControl`의 E 요청 전달을 보존한다. 긴 기록은 기존 Lore 경로를 재사용한다.

### 5-2. 고정 문구만 바꾸는 순서

1. 아래 표에서 표시되는 화면·상황에 해당하는 함수를 찾는다.
2. `LOCTEXT`, `NSLOCTEXT`, `TEXT` 또는 포맷 문자열의 **표시 문장**을 수정한다. 텍스트 식별 키·상태 조건·이벤트 호출은 문안 변경만으로 바꾸지 않는다.
3. `{0}`, `{1}`, `%d`처럼 현재 코드가 실제 값으로 채우는 표시는 유지한다. 표시의 개수와 순서를 바꿔야 하면 호출 인자도 함께 맞춘다.
4. 해당 C++ 변경을 프로젝트의 승인·빌드 절차에 따라 반영한다. BP/맵만 저장해서 C++ 변경이 적용되는 것은 아니다.
5. 디자이너에게 변경된 문구 위치와 사용 조건을 전달한다. 아직 없는 Details 항목을 사용하라고 안내하지 않는다.

| 문구·동작 | C++ 위치 |
|---|---|
| 방 입장 안내 | Story의 `EnterRoom` |
| 샘플 배출 안내 | Story의 `PresentSample` |
| 감압판 시작·오답 안내 | Story의 `Certify`, `RetryPlates` |
| 샘플 수령·샘플 없음·전력 없음·배양 시작 | Story의 `RequestArchiveAccess` |
| 공개 설명 후 다음 행동 | Story의 `AdvanceReading` |
| 배양 완료 자막·상태·진행률 | Story의 `Tick`, `UpdateCulture` |
| 행동·공개 자막의 표시 시간 | Story의 `CaptionSeconds` — 현재 6초 |
| 검사대 진행 수·연결 확인·샘플 수령 이름 | Scanner의 `CloseView`, `SendPulse`, `FinishPulse` |
| DNA UI 문구·배치·색 | View의 `Construct`, `OnPaint`와 배치·색상 함수·상수 |
| DNA UI 크기 | Scanner의 960×640 설정과 View의 그리기·입력 좌표를 함께 조정 |
| 감압판 시범 시간 | Puzzle의 `PlayNextLight` — 점등 0.75초 / 간격 0.3초 |
| 샘플 배출 높이·시간 | Story의 `BeginPlay`, `PresentSample` — 64cm / 1.6초 |

### 5-3. 액터 Details 문구 편집을 추가할 경우 — 미구현 변경안

기존 클래스에서 처리할 수 있지만 **현재 제공되는 기능은 아니다.** 별도 구현 승인 후 다음 연결을 함께 해야 한다.

1. 기존 `LMDNAScanner.h`, `LMTerrariumStory.h`에 의미가 명확한 편집용 `FText` 항목을 추가하고 현재 문장을 기본값으로 둔다.
2. 대응 `.cpp`의 표시 호출이 고정 문장 대신 해당 액터 값을 사용하게 바꾼다. 상태 변경 때 다시 고정 문구로 덮어쓰는 곳도 교체한다.
3. Scanner가 DNA 화면을 열 때 해당 인스턴스의 문구를 전달하고, 기존 View가 그 값을 표시하게 연결한다.
4. 콘솔의 상태 글자는 기존 BP의 인스턴스 편집 가능한 Text 변수와 ShowPanel의 SetText를 연결한다.
5. 디자이너용 항목 이름·분류·포맷 값 설명을 정한 뒤 위키의 편집 위치도 실제 구현에 맞춰 바꾼다.

새 클래스나 String Table을 추가하는 방식은 사용하지 않는 제안이다. 이 절의 내용을 읽었다고 main 액터에 해당 항목이 이미 생긴 것은 아니다.

## 6. 아직 구현되지 않은 부분

| 항목 | 현재 동작 | 추가하려면 필요한 작업 |
|---|---|---|
| 모든 안내 문구를 각 액터 Details에서 방별 편집 | 일부는 C++ 고정, 일부는 공용 BP·UMG·Lore 데이터 | 5-3의 편집 속성과 모든 사용처 연결 |
| 공개 설명 종료 전 DNA 투입 차단 | 샘플 보유와 전력이 충족되면 설명 중에도 투입 가능 | 개발자가 배양 요청 조건에 설명 종료 상태를 연결 |
| 배양 완료 후 모니터 새 정보 자동 표시 | 모니터 Page2는 관측창 공개 때 전환. 완료는 배양 상태 글자와 E 기록으로 전달 | 개발자가 완료 시점 전환을 추가하고, UMG 담당자가 완료 페이지 구성 |
| DNA 문제를 맵 액터마다 별도 지정 | DNA Sequences는 BP Class Defaults 설정 | 개발자가 인스턴스 편집 범위를 추가 |
| DNA 드래그 화면을 UMG Designer에서 자유 편집 | 기존 C++ Slate 화면 사용 | 별도 UI 편집 구조 변경 필요 |
| 맵 재로드·게임 재실행 후 퍼즐 진행 유지 | 진행은 현재 플레이 중 메모리에 보관 | 별도 저장·복원 기능 필요 |

위 항목은 현재 기능과 구분하기 위한 목록이다. 이번 문서 정리가 기능 구현을 포함하지는 않는다. 특히 **모니터 표시 시점과 설명 종료 조건은 배치만으로 바뀌지 않는다.**

## 7. 배치 후 진행 점검과 문제 찾기

다음 목록은 **디자이너가 이관한 방에서 따라갈 절차**다. 실행 결과 보고가 아니다.

- [ ] 새 방 입구를 지나면 입장 안내가 나온다.
- [ ] 검사대 E로 DNA 화면이 열리고 네 쌍 완료 후 캡슐이 배출된다.
- [ ] 검사대에서 E로 실제 수령한 뒤 콘솔이 활성화된다.
- [ ] 시범이 Plate Order 순서로 나오고, 시범 종료 후 같은 순서로 밟으면 성공한다.
- [ ] 차광판·관측 조명·공개 설명·모니터 화면이 연결된다.
- [ ] 배양대 E로 샘플이 투입되고 진행률·발광이 변한다.
- [ ] 배양 안정 후 E로 복원 기록을 읽는다.
- [ ] main의 전투실에서 새 퍼즐방까지 실제 동선이 이어진다.

| 증상 | 먼저 볼 설정 |
|---|---|
| 검사대 E가 안 뜸 | UseZone, DNA Sequences 형식, 필수 태그 부품. 수령 후 비활성화는 정상 흐름 |
| DNA 완료 후 캡슐이 안 나옴 | 콘솔의 DNA Scanner·Story·Plate Order, Story의 Capsule, 같은 레벨 여부 |
| 샘플은 보이는데 못 받음 | Sample Access가 같은 Scanner인지, UseZone 접근 가능한지 |
| 콘솔이 비활성 | 검사대에서 E로 실제 샘플을 수령했는지 |
| 밟아도 입력 안 됨 | 시범 종료, StepZone, 실제 발밑이 감압판인지, Plate Order 포함 여부 |
| 성공했는데 창이 안 열림 | Shutter 연결, 루트 Movable, 이동 공간 |
| 창은 열리는데 설명·조명이 없음 | Reveal Reading, Observation Lights, Shutter Seconds |
| 배양 E가 안 됨 | Culture Access·Culture Sample, CultureSignal, 샘플 보유·전력 |
| 완료 후 기록이 안 열림 | CultureAccess의 Lore Data와 데이터의 Widget Class |
| 모니터가 바뀌지 않음 | 복사 누락된 ArchiveScreen, Widget Class, 루트 WidgetSwitcher·페이지 순서 |
| 바꾼 글자가 플레이 때 원래대로 돌아옴 | 4-1에서 정적 Text와 런타임 C++/BP 문구의 원본을 구분 |

**배치·입력·외형은 에디터에서, 현재 고정된 문구·UI·규칙 변경은 개발자에게 전달한다.** 전달할 때는 액터 이름, 플레이 단계, 표시된 문구, 원하는 문구 또는 동작을 함께 적는다.
