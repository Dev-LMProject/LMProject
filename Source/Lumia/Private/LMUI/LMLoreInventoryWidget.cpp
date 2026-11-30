#include "LMUI/LMLoreInventoryWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/NativeWidgetHost.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/GameInstance.h"
#include "InputCoreTypes.h"
#include "LMPlayer/LMLoreInventorySubsystem.h"
#include "LMPlayer/LMPlayerController.h"
#include "LMUI/LMLoreData.h"
#include "LMUI/LMLoreWidget.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LMLoreInventory"

// 로어가 한 건도 없어도 인벤토리가 닫기 키를 받게 한다.
ULMLoreInventoryWidget::ULMLoreInventoryWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

// 목록을 유지한 채 상세 창만 바꿀 수 있도록 두 화면의 부모를 만든다.
TSharedRef<SWidget> ULMLoreInventoryWidget::RebuildWidget()
{
	if (!WidgetTree)
		Initialize();
	if (!Pages)
	{
		Pages = WidgetTree->ConstructWidget<UWidgetSwitcher>();
		WidgetTree->RootWidget = Pages;
		Pages->AddChild(WidgetTree->ConstructWidget<UNativeWidgetHost>());
	}

	CastChecked<UNativeWidgetHost>(Pages->GetWidgetAtIndex(0))->SetContent(BuildLoreList());
	return Super::RebuildWidget();
}

// 게임 인스턴스가 보관한 원본으로 목록을 채워 레벨 이동 뒤에도 같은 제목을 선택하게 한다.
TSharedRef<SWidget> ULMLoreInventoryWidget::BuildLoreList()
{
	const ULMLoreInventorySubsystem* Inventory = UGameInstance::GetSubsystem<ULMLoreInventorySubsystem>(GetGameInstance());
	TSharedRef<SScrollBox> Rows = SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
	if (!Inventory || Inventory->GetCollectedLore().IsEmpty())
		Rows->AddSlot()[SNew(STextBlock).Text(LOCTEXT("Empty", "아직 수집한 로어가 없습니다."))];
	else
	{
		for (ULMLoreData* Entry : Inventory->GetCollectedLore())
		{
			if (!IsValid(Entry)) continue;
			Rows->AddSlot().Padding(0, 2)
			[
				SNew(SButton).HAlign(HAlign_Left).ContentPadding(FMargin(14, 9))
				.OnClicked_UObject(this, &ThisClass::ReadLore, TWeakObjectPtr<ULMLoreData>(Entry))
				[
					SNew(STextBlock).AutoWrapText(true).Text(Entry->Title.IsEmpty() ? LOCTEXT("Untitled", "제목 없는 기록") : Entry->Title)
				]
			];
		}
	}

	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.022f, .014f, .029f, .96f)).Padding(FMargin(40, 28))
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(LOCTEXT("Title", "로어 인벤토리")).Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).ContentPadding(FMargin(12, 6)).Text(LOCTEXT("Close", "닫기 (Esc)")).OnClicked_UObject(this, &ThisClass::CloseInventory)
			]
		]
		+ SVerticalBox::Slot().FillHeight(1)[Rows]
	];
}

// 위젯과 데이터가 준비됐을 때만 목록에서 상세 창으로 전환한다.
FReply ULMLoreInventoryWidget::ReadLore(TWeakObjectPtr<ULMLoreData> LoreData)
{
	if (!IsInViewport() || !LoreData.IsValid() || !LoreData->WidgetClass || Pages->GetNumWidgets() != 1)
		return FReply::Handled();

	ULMLoreWidget* Detail = CreateWidget<ULMLoreWidget>(this, LoreData->WidgetClass);
	if (!IsInViewport() || !IsValid(Detail) || !Detail->InitializeLore(LoreData.Get(), FSimpleDelegate::CreateUObject(this, &ThisClass::ReturnToList, Detail)))
		return FReply::Handled();

	// 상세 창의 생성 이벤트가 화면을 닫은 경우 포커스를 다시 가져오지 않는다.
	Pages->AddChild(Detail);
	if (IsInViewport() && Detail->GetParent() == Pages)
	{
		Pages->SetActiveWidget(Detail);
		Detail->SetFocus();
	}
	return FReply::Handled();
}

// 목록의 스크롤 위치와 일시정지를 유지한 채 상세 창만 제거한다.
void ULMLoreInventoryWidget::ReturnToList(ULMLoreWidget* Detail)
{
	if (!IsValid(Detail)) return;
	Detail->ClearLore();
	if (!IsInViewport()) return;

	// 외부에서 상세 창을 먼저 제거했어도 남은 목록에 포커스를 돌려준다.
	if (Detail->GetParent() == Pages)
	{
		Pages->SetActiveWidgetIndex(0);
		Detail->RemoveFromParent();
	}
	if (Pages->GetNumWidgets() == 1)
		SetFocus();
}

// 버튼과 키보드 모두 같은 컨트롤러의 닫기 경로를 사용한다.
FReply ULMLoreInventoryWidget::CloseInventory()
{
	if (ALMPlayerController* LoreController = GetOwningPlayer<ALMPlayerController>())
		LoreController->CloseLoreWidget(this);
	return FReply::Handled();
}

// 제거 콜백에서도 현재 인벤토리가 소유한 입력만 복원한다.
void ULMLoreInventoryWidget::NativeDestruct()
{
	CloseInventory();
	Super::NativeDestruct();
}

// 한 번의 키 입력으로 한 단계만 닫고 상세 창에서는 기존 닫기 연출을 재생한다.
FReply ULMLoreInventoryWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() != EKeys::Escape)
		return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
	if (InKeyEvent.IsRepeat()) return FReply::Handled();
	if (ULMLoreWidget* Detail = Cast<ULMLoreWidget>(Pages->GetActiveWidget()))
	{
		Detail->RequestClose();
		return FReply::Handled();
	}
	return CloseInventory();
}

#undef LOCTEXT_NAMESPACE
