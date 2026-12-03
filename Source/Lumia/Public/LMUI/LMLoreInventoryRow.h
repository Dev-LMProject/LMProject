#pragma once

#include "Blueprint/UserWidget.h"
#include "LMLoreInventoryRow.generated.h"

class ULMLoreData;
class UButton;
class UBorder;
class UTextBlock;

// 디자이너가 배치한 버튼과 제목에 한 건의 로어를 연결한다.
UCLASS(Abstract, Blueprintable)
class LUMIA_API ULMLoreInventoryRow : public UUserWidget
{
	GENERATED_BODY()

public:
	// 제목을 표시하고 버튼을 누르면 연결된 로어를 열게 한다.
	bool InitializeRow(const ULMLoreData* LoreData, FSimpleDelegate _OnSelected);

	// 현재 읽는 기록에만 디자이너의 표시선과 강조색을 적용한다.
	void SetSelected(bool bSelected);

private:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> SelectButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> SelectedMark;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Lore|Style")
	FLinearColor SelectedColor = FLinearColor(1.0f, 0.38f, 0.0f, 1.0f);

	FSlateColor NormalTitleColor;

	FSimpleDelegate OnSelected;

	// 행의 버튼이 선택됐음을 목록에 알린다.
	UFUNCTION()
	void SelectLore();
};
