#pragma once

#include "Blueprint/UserWidget.h"
#include "LMLoreInventoryWidget.generated.h"

class ULMLoreData;
class ULMLoreInventoryRow;
class ULMLoreWidget;
class UButton;
class UScrollBox;
class USizeBox;
class UTextBlock;
class UVerticalBox;
class UWidgetAnimation;

// 왼쪽 기존 로어 카드와 오른쪽 수집 목록을 한 화면에 유지한다.
UCLASS(Abstract, Blueprintable)
class LUMIA_API ULMLoreInventoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 빈 목록에서도 키보드로 닫을 수 있게 한다.
	ULMLoreInventoryWidget(const FObjectInitializer& ObjectInitializer);

	// WBP 연결을 확인하고 지정된 카드가 선택된 수집 목록을 준비한다.
	bool InitializeInventory(ULMLoreData* FirstLore = nullptr);

protected:
	// 화면 구성이 끝나면 처음 선택한 카드가 목록에 보이도록 스크롤한다.
	virtual void NativeConstruct() override;

	// 외부에서 인벤토리를 제거했을 때도 게임 입력을 복원한다.
	virtual void NativeDestruct() override;

	// 목록과 본문 어디에 포커스가 있어도 기록함 전체를 닫는다.
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	// 기존 로어 카드 위젯을 담는 왼쪽 영역이다.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<USizeBox> LoreView;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UScrollBox> LoreList;

	// 오른쪽 ScrollBox 안에 기록 버튼을 세로로 나열한다.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> LoreRows;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> EmptyText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> CloseButton;

	// 목록의 각 항목에 적용할 디자이너 행이다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Lore")
	TSubclassOf<ULMLoreInventoryRow> RowClass;

	UPROPERTY(Transient)
	TObjectPtr<ULMLoreWidget> ActiveDetail;

	// 카드와 목록을 함께 사라지게 하는 디자이너의 Close 애니메이션이다.
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> Close;

	FDelegateHandle CloseDoneHandle;

	TWeakObjectPtr<ULMLoreData> SelectedData;
	TWeakObjectPtr<ULMLoreInventoryRow> SelectedRow;
	bool bIsChangingLore = false;
	bool bIsClosingInventory = false;

	// 목록을 유지한 채 왼쪽 카드의 원본과 선택 표시만 교체한다.
	void ReadLore(TWeakObjectPtr<ULMLoreData> LoreData, TWeakObjectPtr<ULMLoreInventoryRow> Row);

	// 입력을 한 번만 받아 기록함 전체의 닫기 연출을 시작한다.
	UFUNCTION()
	void RequestCloseInventory();

	// 전체 페이드가 끝난 뒤에만 화면을 제거하고 게임 입력을 복원한다.
	void OnCloseAnimationFinished(FWidgetAnimationState& FinishedAnimation);

	// 인벤토리를 소유한 컨트롤러에 닫기를 요청한다.
	UFUNCTION()
	void CloseInventory();
};
