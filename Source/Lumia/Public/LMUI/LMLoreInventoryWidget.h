#pragma once

#include "Blueprint/UserWidget.h"
#include "LMLoreInventoryWidget.generated.h"

class ULMLoreData;
class ULMLoreInventoryRow;
class ULMLoreWidget;
class UButton;
class UScrollBox;
class UTextBlock;
class UWidgetSwitcher;

// 획득한 로어의 제목 목록과 기존 상세 창을 한 화면에서 전환한다.
UCLASS(Abstract, Blueprintable)
class LUMIA_API ULMLoreInventoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 빈 목록에서도 키보드로 닫을 수 있게 한다.
	ULMLoreInventoryWidget(const FObjectInitializer& ObjectInitializer);

	// WBP 연결을 확인하고 수집한 로어를 표시할 행을 채운다.
	bool InitializeInventory();

protected:
	// 외부에서 인벤토리를 제거했을 때도 게임 입력을 복원한다.
	virtual void NativeDestruct() override;

	// 상세 창에서는 목록으로, 목록에서는 플레이로 돌아간다.
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	// WBP에 목록 페이지를 두고 재열람 중에만 상세 페이지를 추가한다.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidgetSwitcher> Pages;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UScrollBox> LoreList;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> EmptyText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> CloseButton;

	// 목록의 각 항목에 적용할 디자이너 행이다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Lore")
	TSubclassOf<ULMLoreInventoryRow> RowClass;

	// 선택한 원본에 지정된 상세 창을 두 번째 페이지에 연다.
	void ReadLore(TWeakObjectPtr<ULMLoreData> LoreData);

	// 현재 상세 창을 제거하고 목록에 키보드 포커스를 돌려준다.
	void ReturnToList(ULMLoreWidget* Detail);

	// 인벤토리를 소유한 컨트롤러에 닫기를 요청한다.
	UFUNCTION()
	void CloseInventory();
};
