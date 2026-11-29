#pragma once

#include "Widgets/SCompoundWidget.h"

class UStaticMeshComponent;
class STextBlock;

// 검사대의 실제 잎 모형을 그려서 끊어진 두 끝을 마우스로 잇는다.
class SLMLeafLinkView : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLMLeafLinkView) {}
		SLATE_EVENT(FSimpleDelegate, OnJoined)
		SLATE_EVENT(FSimpleDelegate, OnClosed)
	SLATE_END_ARGS()

	// 검사대 부품을 같은 평면에 투영해 가지와 입력 위치를 함께 정한다.
	void Construct(const FArguments& Args, const FTransform& Stand, const TArray<UStaticMeshComponent*>& Veins, UStaticMeshComponent* Link, const TArray<UActorComponent*>& Outline);

	// 마우스를 잡고 있을 때도 Esc를 받는다.
	virtual bool SupportsKeyboardFocus() const override { return true; }

	// 가지와 두 끝, 마우스가 끄는 선을 그린다.
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Area, const FSlateRect& Clip, FSlateWindowElementList& Draw, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

	// 한쪽 끝을 누르면 연결을 시작한다.
	virtual FReply OnMouseButtonDown(const FGeometry& Area, const FPointerEvent& Mouse) override;

	// 잡은 가지 끝을 포인터까지 늘린다.
	virtual FReply OnMouseMove(const FGeometry& Area, const FPointerEvent& Mouse) override;

	// 다른 쪽 끝에 놓았을 때만 완료를 알린다.
	virtual FReply OnMouseButtonUp(const FGeometry& Area, const FPointerEvent& Mouse) override;

	// 창 전환 등으로 마우스를 놓치면 현재 선만 지운다.
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override;

	// Esc로 검사대를 닫고 월드로 돌아간다.
	virtual FReply OnKeyDown(const FGeometry& Area, const FKeyEvent& Key) override;

private:
	// 실제 보이는 원과 같은 좌표에서 가까운 끝을 찾는다.
	int32 HitEnd(FVector2f Point) const;

	struct FBranch { FVector2f Start, End; FLinearColor Color; float Width; };
	TArray<FBranch> Branches;
	FVector2f Ends[2];
	FVector2f Pointer = FVector2f::ZeroVector;
	int32 HeldEnd = INDEX_NONE;
	TSharedPtr<STextBlock> Hint;
	FSimpleDelegate OnJoined;
	FSimpleDelegate OnClosed;
};
