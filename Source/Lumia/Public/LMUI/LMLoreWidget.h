#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LMLoreWidget.generated.h"

class UButton;
class ULMLoreData;
class UScrollBox;
class UTextBlock;
class UVerticalBox;
class UWidgetAnimation;

// 닫힌 화면과 플레이어가 닫기 연출을 마쳤는지 전달한다.
DECLARE_DELEGATE_TwoParams(FLMOnLoreWidgetClosed, UUserWidget*, bool);

// 로어 원본을 채팅 목록으로 표시하고 닫기 입력을 전달한다.
UCLASS()
class LUMIA_API ULMLoreWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 일시정지 중에도 ESC를 받을 수 있도록 포커스를 허용한다.
	ULMLoreWidget(const FObjectInitializer& ObjectInitializer);

	// 로어 원본과 종료 처리를 연결하고 필요하면 닫기 연출을 부모에게 맡긴다.
	bool InitializeLore(ULMLoreData* _LoreData, FLMOnLoreWidgetClosed _OnLoreClosed, FSimpleDelegate _OnCloseRequested = FSimpleDelegate());

	// 열려 있는 카드에서 제목과 본문만 교체하며 같은 기록은 읽던 위치를 유지한다.
	bool UpdateLore(ULMLoreData* _LoreData);

	// 목록이 닫기 연출 도중 다른 기록을 열지 않게 한다.
	bool IsClosingLore() const { return bIsClosingLore; }

	// 화면을 제거하기 전에 로어 원본과 닫기 동작의 연결을 해제한다.
	void ClearLore();

	// 닫기 연출을 마친 뒤 이 창을 연 화면에 알린다.
	UFUNCTION(BlueprintCallable, Category = "LM|Lore")
	void RequestClose();

protected:
	// 디자이너의 텍스트 스타일을 사용해 대화 목록을 구성한다.
	virtual void NativeConstruct() override;

	// 외부에서 화면을 제거한 경우에도 닫기 완료를 전달한다.
	virtual void NativeDestruct() override;

	// 스크롤이나 버튼에 포커스가 있어도 ESC로 창을 닫는다.
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	// DA 제목을 표시할 디자이너 위젯이다.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TitleText;

	// 마우스로 창을 닫을 디자이너 버튼이다.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> CloseButton;

	// 긴 대화를 스크롤할 디자이너 위젯이다.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UScrollBox> MessageScroll;

	// DA의 각 메시지를 순서대로 추가할 디자이너 패널이다.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> MessageList;

	// 디자이너 미리보기와 발신자 글꼴·색상 원본이다.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> PreviewSender;

	// 디자이너 미리보기와 메시지 글꼴·색상 원본이다.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> PreviewMessage;

	// 기존 이동은 재생하지 않고 디자이너가 지정한 마지막 배치만 적용한다.
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> Open;

	// 역재생하면 열리고 정방향으로 재생하면 닫히는 공통 페이드 애니메이션이다.
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> Close;

	// 화면이 열려 있는 동안 사용할 로어 원본이다.
	UPROPERTY(Transient)
	TObjectPtr<ULMLoreData> LoreData;

	FLMOnLoreWidgetClosed OnLoreClosed;
	FSimpleDelegate OnCloseRequested;

	// 닫기 연출 중 반복 입력으로 재생과 정리가 중복되지 않게 한다.
	bool bIsClosingLore = false;

	// 로어를 정리할 때 이 창의 닫기 완료 연결만 해제한다.
	FDelegateHandle CloseDoneHandle;

	// DA의 각 줄을 디자이너 미리보기의 글꼴과 색상으로 만든다.
	void BuildMessages();

	// 닫기 애니메이션의 종료만 골라 창을 닫는다.
	void OnCloseAnimationFinished(FWidgetAnimationState& FinishedAnimation);

	// 이 창을 열었던 쪽에 닫기 완료를 한 번 전달한다.
	void FinishLoreClose(bool bClosedByPlayer);
};
