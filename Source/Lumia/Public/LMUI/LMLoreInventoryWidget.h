#pragma once

#include "Blueprint/UserWidget.h"
#include "LMLoreInventoryWidget.generated.h"

class ULMLoreData;
class ULMLoreWidget;
class UWidgetSwitcher;

// 획득한 로어의 제목 목록과 기존 상세 창을 한 화면에서 전환한다.
UCLASS(NotBlueprintable)
class LUMIA_API ULMLoreInventoryWidget final : public UUserWidget
{
	GENERATED_BODY()

public:
	// 빈 목록에서도 키보드로 닫을 수 있게 한다.
	ULMLoreInventoryWidget(const FObjectInitializer& ObjectInitializer);

protected:
	// 목록을 첫 페이지에 배치하고 재열람할 상세 창이 들어갈 자리를 준비한다.
	virtual TSharedRef<SWidget> RebuildWidget() override;

	// 외부에서 인벤토리를 제거했을 때도 게임 입력을 복원한다.
	virtual void NativeDestruct() override;

	// 상세 창에서는 목록으로, 목록에서는 플레이로 돌아간다.
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UWidgetSwitcher> Pages;

	// 획득 순서대로 선택할 수 있는 제목 버튼을 만든다.
	TSharedRef<SWidget> BuildLoreList();

	// 선택한 원본에 지정된 상세 창을 두 번째 페이지에 연다.
	FReply ReadLore(TWeakObjectPtr<ULMLoreData> LoreData);

	// 현재 상세 창을 제거하고 목록에 키보드 포커스를 돌려준다.
	void ReturnToList(ULMLoreWidget* Detail);

	// 인벤토리를 소유한 컨트롤러에 닫기를 요청한다.
	FReply CloseInventory();
};
