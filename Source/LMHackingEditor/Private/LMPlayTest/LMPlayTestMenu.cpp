#include "LMPlayTest/LMPlayTestMenu.h"

#include "AbilitySystemComponent.h"
#include "LMCharacter/LMBossMonsterCharacter.h"
#include "LMCharacter/LMPlayerCharacter.h"
#include "LMCombat/LMAttackAbility.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LMPlayTestMenu"

// 게임에서 획득한 상태도 같은 스위치에 표시하도록 ASC를 직접 참조한다.
void SLMPlayTestMenu::Construct(const FArguments& InArgs)
{
    // 화면이 플레이어 수명을 늘리지 않도록 ASC는 약한 참조로 보관한다.
    AbilitySystem = InArgs._AbilitySystem;
    OnClose = InArgs._OnClose;

    ChildSlot
    [
        SNew(SBorder)
        .BorderImage(FAppStyle::GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(0.02f, 0.02f, 0.02f, 0.55f))
        .Cursor(EMouseCursor::Default)
        .HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(12)
        [
            SNew(SBox).WidthOverride(380)
            [
                SNew(SBorder).BorderImage(FAppStyle::GetBrush("Brushes.Panel")).Padding(16)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().VAlign(VAlign_Center)
                        [
                            SNew(STextBlock).Text(LOCTEXT("Title", "PIE 테스트")).Font(FAppStyle::GetFontStyle("BoldFont"))
                        ]
                        + SHorizontalBox::Slot().AutoWidth()
                        [
                            SNew(SButton).Text(LOCTEXT("Close", "닫기 (F7)"))
                            .OnClicked_Lambda([this]()
                            {
                                OnClose.ExecuteIfBound();
                                return FReply::Handled();
                            })
                        ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 6)
                    [
                        MakeUnlockSwitch(LOCTEXT("Attack", "일반 공격 해금"), LOCTEXT("AttackHelp", "일반 공격·강공격·낙하 공격의 해금 상태를 바꿉니다."), LMGameplayTags::Unlock_Weapon_Sword)
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 6)
                    [
                        MakeUnlockSwitch(LOCTEXT("Special", "특수기 해금"), LOCTEXT("SpecialHelp", "특수기 해금 상태를 바꿉니다. 실제 발동에는 콤보 진행 상태가 필요합니다."), LMGameplayTags::Unlock_Attack_Special)
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 6)
                    [
                        MakeUnlockSwitch(LOCTEXT("Scan", "Scan 해금"), LOCTEXT("ScanHelp", "Scan 해금 상태를 바꿉니다. OFF로 전환하면 진행 중인 Scan도 종료합니다."), LMGameplayTags::InputTag_Scan)
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
                    [
                        MakeBossSection(InArgs._Boss, InArgs._Player)
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
                    [
                        SNew(STextBlock).Text(LOCTEXT("Session", "설정은 현재 PIE 세션에 적용됩니다."))
                    ]
                ]
            ]
        ]
    ];
}

// 모드는 보스가 보관해 메뉴를 닫아도 유지하고, 시전이 성공하면 즉시 게임 입력을 돌려준다.
TSharedRef<SWidget> SLMPlayTestMenu::MakeBossSection(TWeakObjectPtr<ALMBossMonsterCharacter> Boss, TWeakObjectPtr<ALMPlayerCharacter> Player)
{
    TSharedRef<SVerticalBox> Section = SNew(SVerticalBox);
    Section->AddSlot().AutoHeight()
    [
        SNew(STextBlock).Text(LOCTEXT("BossTitle", "보스 패턴 테스트")).Font(FAppStyle::GetFontStyle("BoldFont"))
    ];
    if (!Boss.IsValid() || !Player.IsValid())
    {
        Section->AddSlot().AutoHeight().Padding(0, 4)[SNew(STextBlock).Text(LOCTEXT("NoBoss", "현재 테스트할 보스가 없습니다."))];
        return Section;
    }

    Section->AddSlot().AutoHeight().Padding(0, 4)
    [
        SNew(SCheckBox)
        .IsEnabled_Lambda([Boss, Player]() { return Boss.IsValid() && Player.IsValid(); })
        .IsChecked_Lambda([Boss]() { return Boss.IsValid() && Boss->IsPatternTestMode() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
        .OnCheckStateChanged_Lambda([this, Boss, Player](ECheckBoxState State)
        {
            if (Boss.IsValid() && Player.IsValid())
                Boss->SetPatternTestPlayer(State == ECheckBoxState::Checked ? Player.Get() : nullptr);
            PatternStatus = FText::GetEmpty();
        })
        [
            SNew(STextBlock).Text(LOCTEXT("BossTestSwitch", "테스트 모드 (자동 추적·공격 중단)"))
        ]
    ];
    TSharedRef<SScrollBox> List = SNew(SScrollBox);
    Section->AddSlot().AutoHeight()[SNew(SBox).MaxDesiredHeight(190)[List]];
    for (const TSubclassOf<ULMAttackAbility> Pattern : Boss->GetAssignedAttackPatterns())
    {
        FString Name = Pattern->GetName();
        Name.RemoveFromEnd(TEXT("_C"));
        if (Name.RemoveFromStart(TEXT("GA_LM_Boss")))
        {
            Name.RemoveFromStart(TEXT("_"));
            Name.RemoveFromStart(TEXT("Attack"));
            Name.RemoveFromStart(TEXT("_"));
        }
        List->AddSlot().Padding(0, 2)
        [
            SNew(SButton)
            .Text(FText::Format(LOCTEXT("PlayPattern", "{0} 재생"), FText::FromString(FName::NameToDisplayString(Name, false))))
            .IsEnabled_Lambda([Boss, Player]() { return Boss.IsValid() && Player.IsValid() && Boss->IsPatternTestMode() && Boss->bCombatReady && !Boss->bInPhaseBreak; })
            .OnClicked_Lambda([this, Boss, Player, Pattern]()
            {
                if (Boss.IsValid() && Player.IsValid() && Boss->PlayTestPattern(Player.Get(), Pattern))
                    OnClose.ExecuteIfBound();
                else
                    PatternStatus = LOCTEXT("UnavailablePattern", "지금은 시전할 수 없습니다. 진행 중인 동작과 플레이어 시야를 확인하세요.");
                return FReply::Handled();
            })
        ];
    }
    Section->AddSlot().AutoHeight()
    [
        SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]() { return PatternStatus; })
        .Visibility_Lambda([this]() { return PatternStatus.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
    ];
    return Section;
}

// 자식 버튼이 처리하지 않은 배경 클릭은 게임 뷰포트까지 전달하지 않는다.
FReply SLMPlayTestMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
    return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse);
}

// 게임에서 이미 획득한 해금도 OFF로 바꿀 수 있게 태그 수량을 설정한다.
TSharedRef<SWidget> SLMPlayTestMenu::MakeUnlockSwitch(const FText& Label, const FText& Help, FGameplayTag UnlockTag)
{
    const TWeakObjectPtr<UAbilitySystemComponent> PlayerTags = AbilitySystem;
    return SNew(SCheckBox)
        .ToolTipText(Help)
        .IsEnabled_Lambda([PlayerTags]() { return PlayerTags.IsValid(); })
        .IsChecked_Lambda([PlayerTags, UnlockTag]()
        {
            return PlayerTags.IsValid() && PlayerTags->HasMatchingGameplayTag(UnlockTag) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
        })
        .OnCheckStateChanged_Lambda([PlayerTags, UnlockTag](ECheckBoxState NewState)
        {
            if (!PlayerTags.IsValid()) return;

            const bool bEnabled = NewState == ECheckBoxState::Checked;
            PlayerTags->SetLooseGameplayTagCount(UnlockTag, bEnabled ? 1 : 0);
            if (bEnabled || !PlayerTags.IsValid()) return;

            // 입력에 연결된 Scan만 취소해 능력 종료 시 강조 효과를 정리한다.
            if (UnlockTag == LMGameplayTags::InputTag_Scan)
            {
                FScopedAbilityListLock AbilityListLock(*PlayerTags.Get());
                for (const FGameplayAbilitySpec& Spec : PlayerTags->GetActivatableAbilities())
                {
                    if (Spec.IsActive() && Spec.GetDynamicSpecSourceTags().HasTagExact(UnlockTag))
                        PlayerTags->CancelAbilityHandle(Spec.Handle);
                }
                return;
            }

            // 진행 중인 콤보는 해금 조건을 다시 검사하지 않으므로 OFF에서 관련 실행을 끝낸다.
            if (UnlockTag == LMGameplayTags::Unlock_Weapon_Sword || PlayerTags->HasMatchingGameplayTag(LMGameplayTags::State_Attack_Special))
            {
                const FGameplayTagContainer AttackTags(LMGameplayTags::Ability_Attack);
                PlayerTags->CancelAbilities(&AttackTags);
            }
        })
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(8, 4)
            [
                SNew(STextBlock).Text(Label)
            ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 4)
            [
                SNew(STextBlock).Text_Lambda([PlayerTags, UnlockTag]()
                {
                    return PlayerTags.IsValid() && PlayerTags->HasMatchingGameplayTag(UnlockTag) ? LOCTEXT("On", "ON") : LOCTEXT("Off", "OFF");
                })
            ]
        ];
}

#undef LOCTEXT_NAMESPACE
