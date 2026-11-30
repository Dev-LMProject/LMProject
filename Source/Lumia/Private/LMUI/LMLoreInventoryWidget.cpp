#include "LMUI/LMLoreInventoryWidget.h"

#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/GameInstance.h"
#include "InputCoreTypes.h"
#include "LMPlayer/LMLoreInventorySubsystem.h"
#include "LMPlayer/LMPlayerController.h"
#include "LMUI/LMLoreData.h"
#include "LMUI/LMLoreInventoryRow.h"
#include "LMUI/LMLoreWidget.h"

// 로어가 한 건도 없어도 인벤토리가 닫기 키를 받게 한다.
ULMLoreInventoryWidget::ULMLoreInventoryWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

// 디자이너의 목록에 원본을 획득 순서대로 연결한 뒤 화면을 열 수 있게 한다.
bool ULMLoreInventoryWidget::InitializeInventory()
{
	// 디자이너 연결이 빠진 창은 열기 전에 취소해 플레이 입력을 유지한다.
	if (!Pages || Pages->GetChildrenCount() != 1 || !LoreList || !EmptyText || !CloseButton || !RowClass)
		return false;
	const ULMLoreInventorySubsystem* Inventory = UGameInstance::GetSubsystem<ULMLoreInventorySubsystem>(GetGameInstance());
	if (!Inventory) return false;

	LoreList->ClearChildren();
	for (ULMLoreData* Entry : Inventory->GetCollectedLore())
	{
		if (!IsValid(Entry)) continue;
		ULMLoreInventoryRow* Row = CreateWidget<ULMLoreInventoryRow>(this, RowClass);
		if (!IsValid(Row) || !Row->InitializeRow(Entry, FSimpleDelegate::CreateUObject(this, &ThisClass::ReadLore, TWeakObjectPtr<ULMLoreData>(Entry))))
			return false;
		LoreList->AddChild(Row);
	}

	EmptyText->SetVisibility(LoreList->HasAnyChildren() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseInventory);
	return true;
}

// 위젯과 데이터가 준비됐을 때만 목록에서 상세 창으로 전환한다.
void ULMLoreInventoryWidget::ReadLore(TWeakObjectPtr<ULMLoreData> LoreData)
{
	if (!IsInViewport() || !LoreData.IsValid() || !LoreData->WidgetClass || Pages->GetNumWidgets() != 1)
		return;

	ULMLoreWidget* Detail = CreateWidget<ULMLoreWidget>(this, LoreData->WidgetClass);
	if (!IsInViewport() || !IsValid(Detail) || !Detail->InitializeLore(LoreData.Get(), FSimpleDelegate::CreateUObject(this, &ThisClass::ReturnToList, Detail)))
		return;

	// 상세 창의 생성 이벤트가 화면을 닫은 경우 포커스를 다시 가져오지 않는다.
	Pages->AddChild(Detail);
	if (IsInViewport() && Detail->GetParent() == Pages)
	{
		Pages->SetActiveWidget(Detail);
		Detail->SetFocus();
	}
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
void ULMLoreInventoryWidget::CloseInventory()
{
	if (ALMPlayerController* LoreController = GetOwningPlayer<ALMPlayerController>())
		LoreController->CloseLoreWidget(this);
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
	if (ULMLoreWidget* Detail = Cast<ULMLoreWidget>(Pages ? Pages->GetActiveWidget() : nullptr))
		Detail->RequestClose();
	else
		CloseInventory();
	return FReply::Handled();
}
