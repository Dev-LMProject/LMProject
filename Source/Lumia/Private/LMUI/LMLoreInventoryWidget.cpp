#include "LMUI/LMLoreInventoryWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Animation/WidgetAnimationState.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "InputCoreTypes.h"
#include "LMPlayer/LMLoreInventorySubsystem.h"
#include "LMPlayer/LMPlayerController.h"
#include "LMUI/LMLoreData.h"
#include "LMUI/LMLoreInventoryRow.h"
#include "LMUI/LMLoreWidget.h"
#include "UObject/StrongObjectPtr.h"

// 로어가 한 건도 없어도 인벤토리가 닫기 키를 받게 한다.
ULMLoreInventoryWidget::ULMLoreInventoryWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

// 획득 순서를 유지하고 지정된 카드가 있으면 그 내용부터 표시한다.
bool ULMLoreInventoryWidget::InitializeInventory(ULMLoreData* FirstLore)
{
	// 디자이너 연결이 빠진 창은 열기 전에 취소해 플레이 입력을 유지한다.
	if (!LoreView || !LoreList || !LoreRows || !EmptyText || !CloseButton || !RowClass)
		return false;
	// 디자이너가 목록을 옮길 때 버튼이 스크롤 영역 밖에 연결되는 실수를 바로 알린다.
	if (!ensureMsgf(LoreRows->GetParent() == LoreList, TEXT("LoreRows must be the content of LoreList.")))
		return false;
	const ULMLoreInventorySubsystem* Inventory = UGameInstance::GetSubsystem<ULMLoreInventorySubsystem>(GetGameInstance());
	if (!Inventory) return false;

	// 수집 확정 전 새 카드도 화면에 준비하되, 실제 보관은 열기 성공 후 컨트롤러가 맡는다.
	TArray<TObjectPtr<ULMLoreData>> DisplayLore = Inventory->GetCollectedLore();
	if (IsValid(FirstLore))
		DisplayLore.AddUnique(FirstLore);
	LoreRows->ClearChildren();
	for (ULMLoreData* Entry : DisplayLore)
	{
		if (!IsValid(Entry)) continue;
		ULMLoreInventoryRow* Row = CreateWidget<ULMLoreInventoryRow>(this, RowClass);
		if (!IsValid(Row) || !Row->InitializeRow(Entry, FSimpleDelegate::CreateUObject(this, &ThisClass::ReadLore, TWeakObjectPtr<ULMLoreData>(Entry), TWeakObjectPtr<ULMLoreInventoryRow>(Row))))
			return false;
		if (UVerticalBoxSlot* RowSlot = LoreRows->AddChildToVerticalBox(Row))
			RowSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		// 획득한 카드가 지정되면 다른 카드를 먼저 열지 않고 해당 본문만 준비한다.
		if (Entry == FirstLore || (!FirstLore && !IsValid(ActiveDetail) && Entry->WidgetClass))
		{
			ReadLore(TWeakObjectPtr<ULMLoreData>(Entry), TWeakObjectPtr<ULMLoreInventoryRow>(Row));
			if (bIsClosingInventory) return false;
		}
	}
	// 획득한 카드의 본문을 준비하지 못하면 열기를 취소해 원본 카드를 남긴다.
	if (FirstLore && (SelectedData.Get() != FirstLore || !IsValid(ActiveDetail)))
		return false;

	EmptyText->SetVisibility(LoreRows->HasAnyChildren() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	// 기록이 있으면 원래 카드의 닫기 버튼을 쓰고 빈 목록에만 별도 닫기를 남긴다.
	CloseButton->SetVisibility(IsValid(ActiveDetail) ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RequestCloseInventory);
	if (IsValid(Close) && !CloseDoneHandle.IsValid())
		CloseDoneHandle = OnAnimationFinishedPlaying().AddUObject(this, &ThisClass::OnCloseAnimationFinished);
	return !bIsClosingInventory;
}

// 선택한 기록을 목록에 보이게 하고 카드와 목록 전체를 함께 페이드인한다.
void ULMLoreInventoryWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (!bIsClosingInventory && LoreList && SelectedRow.IsValid())
		LoreList->ScrollWidgetIntoView(SelectedRow.Get(), false);
	// 닫기 페이드를 역재생하므로 열기와 닫기가 같은 위치와 투명도 곡선을 사용한다.
	if (!bIsClosingInventory && IsValid(Close))
		PlayAnimationReverse(Close);
}

// 동일한 카드 클래스는 재사용하여 목록 위치와 카드 틀을 유지한다.
void ULMLoreInventoryWidget::ReadLore(TWeakObjectPtr<ULMLoreData> LoreData, TWeakObjectPtr<ULMLoreInventoryRow> Row)
{
	if (bIsChangingLore || bIsClosingInventory || !LoreData.IsValid() || !Row.IsValid() || !LoreData->WidgetClass || !LoreView)
		return;
	if (IsValid(ActiveDetail) && ActiveDetail->IsClosingLore())
		return;
	if (SelectedData == LoreData && IsValid(ActiveDetail) && ActiveDetail->GetClass() == LoreData->WidgetClass.Get())
		return;
	TGuardValue<bool> ChangingGuard(bIsChangingLore, true);

	if (IsValid(ActiveDetail) && ActiveDetail->GetClass() == LoreData->WidgetClass.Get())
	{
		if (!ActiveDetail->UpdateLore(LoreData.Get())) return;
	}
	else
	{
		// 다른 외형을 쓰는 기록은 새 카드의 준비가 성공한 뒤 기존 카드를 교체한다.
		const TStrongObjectPtr<ULMLoreWidget> NextDetail(CreateWidget<ULMLoreWidget>(this, LoreData->WidgetClass));
		if (bIsClosingInventory || !IsValid(NextDetail.Get()) || !NextDetail->InitializeLore(LoreData.Get(), FLMOnLoreWidgetClosed::CreateWeakLambda(this, [this](UUserWidget*, bool) { CloseInventory(); }), FSimpleDelegate::CreateUObject(this, &ThisClass::RequestCloseInventory)))
			return;
		// 제거될 카드의 Destruct가 기록함 전체를 닫지 않도록 먼저 연결을 해제한다.
		if (IsValid(ActiveDetail))
			ActiveDetail->ClearLore();
		ActiveDetail = NextDetail.Get();
		LoreView->SetContent(ActiveDetail);
		if (bIsClosingInventory || !IsValid(ActiveDetail) || LoreView->GetContent() != NextDetail.Get())
			return;
	}

	if (SelectedRow.IsValid())
		SelectedRow->SetSelected(false);
	SelectedData = LoreData;
	SelectedRow = Row;
	if (SelectedRow.IsValid())
		SelectedRow->SetSelected(true);
}

// 카드의 Close 버튼과 ESC가 기록함 전체의 페이드를 함께 사용한다.
void ULMLoreInventoryWidget::RequestCloseInventory()
{
	if (bIsClosingInventory) return;
	// 반복 입력과 목록 전환을 막고 열리는 중이면 현재 투명도에서 방향만 바꾼다.
	bIsClosingInventory = true;
	if (!IsInViewport()) return;
	if (IsValid(Close) && PlayAnimationForward(Close).IsValid())
		return;
	// 애니메이션 연결이 빠져도 일시정지된 빈 화면이 남지 않게 한다.
	CloseInventory();
}

// 다른 애니메이션 종료는 무시하고 Close 완료에서만 컨트롤러를 정리한다.
void ULMLoreInventoryWidget::OnCloseAnimationFinished(FWidgetAnimationState& FinishedAnimation)
{
	if (bIsClosingInventory && FinishedAnimation.GetAnimation() == Close)
		CloseInventory();
}

// 버튼과 키보드 모두 같은 컨트롤러의 닫기 경로를 사용한다.
void ULMLoreInventoryWidget::CloseInventory()
{
	bIsClosingInventory = true;
	if (ALMPlayerController* LoreController = GetOwningPlayer<ALMPlayerController>())
		LoreController->CloseLoreWidget(this);
}

// 제거 콜백에서도 현재 인벤토리가 소유한 입력만 복원한다.
void ULMLoreInventoryWidget::NativeDestruct()
{
	// 자식 카드의 제거 콜백이 닫기 요청을 중복 전송하지 않도록 끊는다.
	bIsClosingInventory = true;
	if (CloseDoneHandle.IsValid())
	{
		OnAnimationFinishedPlaying().Remove(CloseDoneHandle);
		CloseDoneHandle.Reset();
	}
	if (IsValid(ActiveDetail))
		ActiveDetail->ClearLore();
	ActiveDetail = nullptr;
	SelectedData.Reset();
	SelectedRow.Reset();
	if (CloseButton)
		CloseButton->OnClicked.RemoveDynamic(this, &ThisClass::RequestCloseInventory);
	CloseInventory();
	Super::NativeDestruct();
}

// 한 번의 ESC로 본문과 목록을 함께 닫고 반복 키 입력은 무시한다.
FReply ULMLoreInventoryWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() != EKeys::Escape)
		return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
	if (InKeyEvent.IsRepeat()) return FReply::Handled();
	RequestCloseInventory();
	return FReply::Handled();
}
