#include "LMUI/LMLoreInventoryRow.h"

#include "Components/Button.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "LMUI/LMLoreData.h"

#define LOCTEXT_NAMESPACE "LMLoreInventoryRow"

// WBP에서 지정한 스타일을 유지하면서 제목과 선택 동작을 설정한다.
bool ULMLoreInventoryRow::InitializeRow(const ULMLoreData* LoreData, FSimpleDelegate _OnSelected)
{
	if (!SelectButton || !TitleText || !IsValid(LoreData)) return false;

	TitleText->SetText(LoreData->Title.IsEmpty() ? LOCTEXT("Untitled", "제목 없는 기록") : LoreData->Title);
	OnSelected = MoveTemp(_OnSelected);
	NormalTitleColor = TitleText->GetColorAndOpacity();
	SetSelected(false);
	SelectButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectLore);
	return true;
}

// 표시선은 숨겨도 폭을 유지하여 선택할 때 제목 위치가 흔들리지 않게 한다.
void ULMLoreInventoryRow::SetSelected(bool bSelected)
{
	if (SelectedMark)
		SelectedMark->SetVisibility(bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	if (TitleText)
		TitleText->SetColorAndOpacity(bSelected ? FSlateColor(SelectedColor) : NormalTitleColor);
}

// 수명 검사를 포함한 선택 콜백으로 로어를 연다.
void ULMLoreInventoryRow::SelectLore()
{
	OnSelected.ExecuteIfBound();
}

#undef LOCTEXT_NAMESPACE
