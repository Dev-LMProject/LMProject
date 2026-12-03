#pragma once

#include "Widgets/SCompoundWidget.h"

// 검사대가 화면을 닫아도 네 쌍의 복원 진행을 보관한다.
struct FLMDNALinkState
{
	// 서로 다른 세 글자 DNA 서열 네 개만 받아 반대편 단자를 구성한다.
	bool Initialize(const TArray<FString>& Codes);
	// 올바른 상보 서열이며 두 단자 모두 비어 있을 때만 연결한다.
	bool TryConnect(int32 LeftIndex, int32 RightIndex);
	// 올바르게 연결된 쌍의 수를 반환한다.
	int32 GetCount() const;
	// 정확히 네 쌍을 모두 복원했는지 반환한다.
	bool IsComplete() const { return GetCount() == 4; }

	TArray<FString> Left;
	TArray<FString> Right;
	TArray<int32> Joined;
};

// 단자 네 쌍과 중앙 DNA 복원 상태를 표시하는 검사 화면이다.
class SLMDNALinkView : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLMDNALinkView) {}
		SLATE_ARGUMENT(TSharedPtr<FLMDNALinkState>, LinkState)
		SLATE_EVENT(FSimpleDelegate, OnLinked)
		SLATE_EVENT(FSimpleDelegate, OnCompleted)
		SLATE_EVENT(FSimpleDelegate, OnClosed)
	SLATE_END_ARGS()

	// 기존 검사대의 진행 상태를 받아 화면과 입력을 연결한다.
	void Construct(const FArguments& Args);
	// 검사 화면에서 Esc 입력을 받는다.
	virtual bool SupportsKeyboardFocus() const override { return true; }
	// 단자·연결 신호·복원된 DNA를 같은 좌표계에 그린다.
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Area, const FSlateRect& Clip, FSlateWindowElementList& Draw, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	// 아직 연결하지 않은 단자에서 드래그를 시작한다.
	virtual FReply OnMouseButtonDown(const FGeometry& Area, const FPointerEvent& Mouse) override;
	// 마우스를 따라 선을 이동하고 놓을 단자를 강조한다.
	virtual FReply OnMouseMove(const FGeometry& Area, const FPointerEvent& Mouse) override;
	// 반대편 단자에서 놓으면 네 쌍 상태에 연결을 요청한다.
	virtual FReply OnMouseButtonUp(const FGeometry& Area, const FPointerEvent& Mouse) override;
	// 포커스를 잃으면 진행을 보존하고 잡고 있던 선만 취소한다.
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override;
	// Esc를 누르면 완료 여부에 맞춰 검사대를 닫는다.
	virtual FReply OnKeyDown(const FGeometry& Area, const FKeyEvent& Key) override;

private:
	// 카드와 단자 원을 포함한 넓은 영역으로 입력을 받는다.
	int32 HitNode(FVector2f Point) const;
	// 이미 연결된 단자는 다시 잡지 못하게 한다.
	bool IsJoined(int32 Node) const;
	// 게임 일시정지 중에도 UI 신호를 갱신하고 완료 연출 뒤 반환한다.
	EActiveTimerReturnType Animate(double Now, float Delta);
	// 마지막 입력과 닫기 요청이 겹쳐도 완료는 한 번만 알린다.
	void Complete();
	// 완성한 퍼즐은 완료 처리하고 미완성 퍼즐은 진행을 보존한다.
	void Close();

	TSharedPtr<FLMDNALinkState> LinkState;
	FSimpleDelegate OnLinked;
	FSimpleDelegate OnCompleted;
	FSimpleDelegate OnClosed;
	FVector2f Pointer = FVector2f::ZeroVector;
	int32 HeldNode = INDEX_NONE;
	int32 LastPair = INDEX_NONE;
	double LastLinkTime = -1.;
	double WrongUntil = -1.;
	double CompleteTime = -1.;
	bool bSentComplete = false;
};
