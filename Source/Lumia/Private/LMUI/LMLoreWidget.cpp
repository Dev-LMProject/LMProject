#include "LMUI/LMLoreWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Animation/WidgetAnimationState.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "InputCoreTypes.h"
#include "LMUI/LMLoreData.h"

// 일시정지된 상태에서도 위젯이 키 포커스를 받을 수 있게 한다.
ULMLoreWidget::ULMLoreWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

// 필수 연결을 확인하고 단독 열람과 부모 화면의 닫기 동작을 구분한다.
bool ULMLoreWidget::InitializeLore(ULMLoreData* _LoreData, FSimpleDelegate _OnLoreClosed, FSimpleDelegate _OnCloseRequested)
{
	// 필수 위젯이나 원본이 빠진 경우 빈 창을 표시한 채 일시정지하지 않는다.
	if (!IsValid(_LoreData) || !_OnLoreClosed.IsBound() || !IsValid(WidgetTree) || !IsValid(TitleText) || !IsValid(CloseButton) || !IsValid(MessageScroll) || !IsValid(MessageList) || !IsValid(PreviewSender) || !IsValid(PreviewMessage))
	{
		return false;
	}

	LoreData = _LoreData;
	OnLoreClosed = MoveTemp(_OnLoreClosed);
	OnCloseRequested = MoveTemp(_OnCloseRequested);

	// BP가 부모 이벤트를 호출하지 않아도 C++에서 닫기 연출의 종료를 받는다.
	if (IsValid(Close) && !CloseDoneHandle.IsValid())
		CloseDoneHandle = OnAnimationFinishedPlaying().AddUObject(this, &ThisClass::OnCloseAnimationFinished);

	return true;
}

// 카드 인스턴스와 열기 연출을 유지하고 변경된 원본의 내용만 다시 채운다.
bool ULMLoreWidget::UpdateLore(ULMLoreData* _LoreData)
{
	if (!IsValid(_LoreData) || !IsValid(LoreData) || !OnLoreClosed.IsBound() || bIsClosingLore)
		return false;
	if (LoreData == _LoreData) return true;
	LoreData = _LoreData;
	BuildMessages();
	return true;
}

// 화면 제거로 인한 재진입 전에 닫기 완료 연결과 로어 원본을 해제한다.
void ULMLoreWidget::ClearLore()
{
	if (CloseDoneHandle.IsValid())
	{
		OnAnimationFinishedPlaying().Remove(CloseDoneHandle);
		CloseDoneHandle.Reset();
	}

	LoreData = nullptr;
	OnLoreClosed.Unbind();
	OnCloseRequested.Unbind();
	bIsClosingLore = false;
}

// 닫기 연출을 시작하고 재생할 수 없으면 바로 화면을 정리한다.
void ULMLoreWidget::RequestClose()
{
	if (!IsValid(LoreData) || bIsClosingLore) return;

	// 인벤토리 안에서는 카드만 따로 움직이지 않고 부모 화면이 함께 사라지게 한다.
	if (OnCloseRequested.IsBound())
	{
		// 닫기 콜백이 이 카드를 제거해도 실행 중인 델리게이트는 유지한다.
		FSimpleDelegate CloseRequest = OnCloseRequested;
		CloseRequest.Execute();
		return;
	}

	// 연출 중 반복된 닫기 요청을 막고 열기 연출과 속성 제어가 겹치지 않게 한다.
	bIsClosingLore = true;
	PauseOpenAnimation();

	// 중지 콜백에서 화면이 이미 정리됐다면 닫기 연출을 다시 시작하지 않는다.
	if (!IsValid(LoreData) || !bIsClosingLore) return;
	if (IsValid(Close))
	{
		const FWidgetAnimationHandle CloseHandle = PlayAnimation(Close);
		if (CloseHandle.IsValid()) return;
	}

	// 애니메이션이 없거나 재생을 시작하지 못해도 게임이 멈춘 채 남지 않는다.
	FinishLoreClose();
}

// Stop은 시작 위치로 되돌리므로 현재 화면을 유지하는 Pause를 사용한다.
void ULMLoreWidget::PauseOpenAnimation()
{
	if (IsValid(Open) && IsAnimationPlaying(Open))
		PauseAnimation(Open);
}

// 버튼 입력과 DA 내용을 연결한 뒤 열기 애니메이션을 재생한다.
void ULMLoreWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 생성 콜백에서 세션이 이미 닫혔다면 새 목록을 만들지 않는다.
	if (!IsValid(LoreData)) return;
	if (IsValid(CloseButton))
		CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RequestClose);

	BuildMessages();
	// 화면이 구성된 뒤에만 열기 연출을 시작한다.
	if (IsValid(LoreData) && !bIsClosingLore && IsValid(Open))
		PlayAnimation(Open);
}

// 외부 제거에서도 남은 화면 소유권과 일시정지를 정리한다.
void ULMLoreWidget::NativeDestruct()
{
	if (IsValid(CloseButton))
		CloseButton->OnClicked.RemoveDynamic(this, &ThisClass::RequestClose);

	// 외부에서 제거됐다면 보이지 않는 화면의 연출을 기다리지 않고 즉시 복원한다.
	if (IsValid(LoreData))
		FinishLoreClose();

	Super::NativeDestruct();
}

// 닫기 애니메이션이 끝나면 이 창을 열었던 쪽으로 돌아간다.
void ULMLoreWidget::OnCloseAnimationFinished(FWidgetAnimationState& FinishedAnimation)
{
	// 열기 등 다른 애니메이션의 종료는 닫기 완료로 취급하지 않는다.
	if (bIsClosingLore && FinishedAnimation.GetAnimation() == Close)
		FinishLoreClose();
}

// 닫기 콜백에서 위젯이 제거되어도 같은 요청을 두 번 전달하지 않는다.
void ULMLoreWidget::FinishLoreClose()
{
	bIsClosingLore = false;
	FSimpleDelegate Closed = MoveTemp(OnLoreClosed);
	Closed.ExecuteIfBound();
}

// 자식 위젯에 포커스가 있어도 ESC를 닫기 요청으로 처리한다.
FReply ULMLoreWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		// 누르고 있는 키가 닫기 요청을 반복하지 않게 한다.
		if (!InKeyEvent.IsRepeat())
			RequestClose();
		return FReply::Handled();
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

// 미리보기 글자 스타일을 복사해 DA의 대화를 작성 순서대로 표시한다.
void ULMLoreWidget::BuildMessages()
{
	// 미리보기 위젯을 제거하기 전에 디자이너에서 지정한 스타일을 복사한다.
	const FSlateFontInfo SenderFont = PreviewSender->GetFont();
	const FSlateColor SenderColor = PreviewSender->GetColorAndOpacity();
	const FSlateFontInfo MessageFont = PreviewMessage->GetFont();
	const FSlateColor MessageColor = PreviewMessage->GetColorAndOpacity();
	TitleText->SetText(LoreData->Title);
	MessageList->ClearChildren();

	for (const FLMLoreLine& Line : LoreData->Lines)
	{
		// 각 메시지는 원본 순서를 유지하고 긴 본문은 창 너비에 맞게 줄바꿈한다.
		UTextBlock* SenderText = WidgetTree->ConstructWidget<UTextBlock>();
		UTextBlock* MessageText = WidgetTree->ConstructWidget<UTextBlock>();
		if (!IsValid(SenderText) || !IsValid(MessageText))
			continue;

		SenderText->SetText(Line.Sender);
		SenderText->SetFont(SenderFont);
		SenderText->SetColorAndOpacity(SenderColor);
		MessageList->AddChildToVerticalBox(SenderText);

		MessageText->SetText(Line.Message);
		MessageText->SetFont(MessageFont);
		MessageText->SetColorAndOpacity(MessageColor);
		MessageText->SetAutoWrapText(true);
		if (UVerticalBoxSlot* MessageSlot = MessageList->AddChildToVerticalBox(MessageText))
			MessageSlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 20.0f));
	}

	// 다시 열 때 이전 스크롤 위치가 아닌 첫 메시지부터 보여준다.
	if (IsValid(MessageScroll))
		MessageScroll->ScrollToStart();
}
