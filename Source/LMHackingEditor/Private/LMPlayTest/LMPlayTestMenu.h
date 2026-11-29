#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/WeakObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class UAbilitySystemComponent;
class ALMBossMonsterCharacter;
class ALMPlayerCharacter;

// 현재 PIE 플레이어의 공격과 Scan 해금 태그를 조작하는 화면이다.
class SLMPlayTestMenu : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SLMPlayTestMenu) {}
        SLATE_ARGUMENT(TWeakObjectPtr<UAbilitySystemComponent>, AbilitySystem)
        SLATE_ARGUMENT(TWeakObjectPtr<ALMBossMonsterCharacter>, Boss)
        SLATE_ARGUMENT(TWeakObjectPtr<ALMPlayerCharacter>, Player)
        SLATE_EVENT(FSimpleDelegate, OnClose)
    SLATE_END_ARGS()

    // 실제 플레이어 태그를 읽는 해금 스위치와 닫기 버튼을 만든다.
    void Construct(const FArguments& InArgs);

    // 게임 입력 대신 메뉴가 키보드 포커스를 받을 수 있게 한다.
    virtual bool SupportsKeyboardFocus() const override { return true; }

    // 배경을 클릭해도 포커스를 메뉴 안에 유지한다.
    virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
    // 태그의 현재 상태를 표시하고 해당 태그의 수량을 0 또는 1로 바꾼다.
    TSharedRef<SWidget> MakeUnlockSwitch(const FText& Label, const FText& Help, FGameplayTag UnlockTag);

    // 현재 보스가 가진 패턴과 자동 전투를 멈추는 스위치를 만든다.
    TSharedRef<SWidget> MakeBossSection(TWeakObjectPtr<ALMBossMonsterCharacter> Boss, TWeakObjectPtr<ALMPlayerCharacter> Player);

    TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
    FSimpleDelegate OnClose;
    FText PatternStatus;
};
