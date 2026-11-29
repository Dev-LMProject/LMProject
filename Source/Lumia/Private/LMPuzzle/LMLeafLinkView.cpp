#include "LMPuzzle/LMLeafLinkView.h"

#include "Components/StaticMeshComponent.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LMLeafLink"
namespace
{
	const FLinearColor Lit(.19f, .91f, .65f);
	const FLinearColor Unlit(.32f, .43f, .46f);
	const FLinearColor Contact(1.f, .78f, .30f);
	constexpr float GrabRadius = 21.f;
}

// 잎 외곽에 맞춰 도면을 한 번 정규화하고 같은 좌표를 그리기와 입력에 사용한다.
void SLMLeafLinkView::Construct(const FArguments& Args, const FTransform& Stand, const TArray<UStaticMeshComponent*>& Veins, UStaticMeshComponent* Link, const TArray<UActorComponent*>& Outline)
{
	OnJoined = Args._OnJoined;
	OnClosed = Args._OnClosed;
	FBox2f Bounds(ForceInit);
	auto Segment = [&](const UStaticMeshComponent* Mesh, FLinearColor Color, float Width)
	{
		const FTransform Local = Mesh->GetComponentTransform().GetRelativeTransform(Stand);
		const FVector A = Local.TransformPosition(FVector(0, 0, -50)), B = Local.TransformPosition(FVector(0, 0, 50));
		return FBranch{{float(A.Y), float(-A.Z)}, {float(B.Y), float(-B.Z)}, Color, Width};
	};
	for (UActorComponent* Part : Outline)
		if (const auto* Mesh = Cast<UStaticMeshComponent>(Part))
			Branches.Add(Segment(Mesh, FLinearColor(.16f, .33f, .32f), 1.5f));
	for (const UStaticMeshComponent* Vein : Veins)
	{
		const auto& Data = Vein->GetCustomPrimitiveData().Data;
		Branches.Add(Segment(Vein, Data.Num() && Data[0] > 0.f ? Lit : Unlit, 4.f));
	}
	const auto Gap = Segment(Link, Contact, 4.f);
	for (const auto& Branch : Branches) { Bounds += Branch.Start; Bounds += Branch.End; }
	Bounds += Gap.Start;
	Bounds += Gap.End;
	const FVector2f Size = Bounds.GetSize();
	const float Scale = FMath::Min(530.f / FMath::Max(Size.X, 1.f), 275.f / FMath::Max(Size.Y, 1.f));
	auto ToPanel = [&](FVector2f Point) { return (Point - Bounds.GetCenter()) * Scale + FVector2f(320, 235); };
	for (auto& Branch : Branches) { Branch.Start = ToPanel(Branch.Start); Branch.End = ToPanel(Branch.End); }
	Ends[0] = ToPanel(Gap.Start);
	Ends[1] = ToPanel(Gap.End);
	ChildSlot
	[
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.014f,.041f,.047f)).Padding(28)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Text(LOCTEXT("Title", "잎맥 검사 · 같은 잎이 든 시료 찾기")).Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton).IsFocusable(false).ContentPadding(FMargin(10, 4)).Text(LOCTEXT("Close", "닫기  (Esc)"))
					.OnClicked_Lambda([this]() { OnClosed.ExecuteIfBound(); return FReply::Handled(); })
				]
			]
			+ SVerticalBox::Slot().FillHeight(1)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(Hint, STextBlock).Justification(ETextJustify::Center).Font(FCoreStyle::GetDefaultFontStyle("Regular", 16))
				.Text(LOCTEXT("Drag", "빛나는 원에서 다른 원까지 끌어 잎맥을 이으세요.\n잎끝 세 곳까지 빛이 닿으면 보관함에서 같은 잎을 찾을 수 있어요."))
			]
		]
	];
}

// 가지 위에 두 단자를 고리로 표시하고 드래그하는 동안에만 연결선을 그린다.
int32 SLMLeafLinkView::OnPaint(const FPaintArgs& Args, const FGeometry& Area, const FSlateRect& Clip, FSlateWindowElementList& Draw, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	const int32 Ink = SCompoundWidget::OnPaint(Args, Area, Clip, Draw, Layer, Style, bEnabled) + 1;
	const FPaintGeometry Canvas = Area.ToPaintGeometry();
	auto Line = [&](int32 Z, TArray<FVector2f> Points, FLinearColor Color, float Width) { FSlateDrawElement::MakeLines(Draw, Z, Canvas, MoveTemp(Points), ESlateDrawEffect::None, Color, true, Width); };
	for (const auto& Branch : Branches)
		Line(Ink, {Branch.Start, Branch.End}, Branch.Color, Branch.Width);
	if (HeldEnd != INDEX_NONE)
		Line(Ink + 1, {Ends[HeldEnd], Pointer}, Contact, 4.f);
	for (int32 I = 0; I < 2; ++I)
	{
		const bool bTarget = HeldEnd != INDEX_NONE && HeldEnd != I && HitEnd(Pointer) == I;
		TArray<FVector2f> Ring;
		for (int32 Step = 0; Step <= 32; ++Step)
		{
			const float Angle = Step * UE_TWO_PI / 32.f;
			Ring.Add(Ends[I] + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * (bTarget ? 17.f : 12.f));
		}
		Line(Ink + 2, MoveTemp(Ring), bTarget ? FLinearColor::White : Contact, 3.f);
	}
	return Ink + 2;
}

// 가장 가까운 단자에 손가락 한 마디 정도의 여유를 둔다.
int32 SLMLeafLinkView::HitEnd(FVector2f Point) const
{
	const int32 Closest = FVector2f::DistSquared(Ends[0], Point) <= FVector2f::DistSquared(Ends[1], Point) ? 0 : 1;
	return FVector2f::DistSquared(Ends[Closest], Point) <= FMath::Square(GrabRadius) ? Closest : INDEX_NONE;
}

// 왼쪽 버튼으로 어느 쪽 끝에서도 시작할 수 있다.
FReply SLMLeafLinkView::OnMouseButtonDown(const FGeometry& Area, const FPointerEvent& Mouse)
{
	if (Mouse.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
	Pointer = FVector2f(Area.AbsoluteToLocal(Mouse.GetScreenSpacePosition()));
	HeldEnd = HitEnd(Pointer);
	if (HeldEnd == INDEX_NONE) return FReply::Handled();
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled().CaptureMouse(AsShared()).SetUserFocus(AsShared());
}

// 영역 바깥으로 끌더라도 마우스를 놓을 때까지 같은 선을 추적한다.
FReply SLMLeafLinkView::OnMouseMove(const FGeometry& Area, const FPointerEvent& Mouse)
{
	if (HeldEnd == INDEX_NONE) return FReply::Unhandled();
	Pointer = FVector2f(Area.AbsoluteToLocal(Mouse.GetScreenSpacePosition()));
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled();
}

// 다른 단자에서 놓은 경우에만 한 번 연결하고 그 외에는 다시 시도하게 한다.
FReply SLMLeafLinkView::OnMouseButtonUp(const FGeometry& Area, const FPointerEvent& Mouse)
{
	if (Mouse.GetEffectingButton() != EKeys::LeftMouseButton || HeldEnd == INDEX_NONE) return FReply::Handled();
	const bool bJoined = HitEnd(FVector2f(Area.AbsoluteToLocal(Mouse.GetScreenSpacePosition()))) == 1 - HeldEnd;
	HeldEnd = INDEX_NONE;
	Invalidate(EInvalidateWidgetReason::Paint);
	if (bJoined)
		OnJoined.ExecuteIfBound();
	else
		Hint->SetText(LOCTEXT("Retry", "잎맥이 아직 끊겨 있어요. 한쪽 원에서 시작해 반대쪽 원 안에서 놓으세요."));
	return FReply::Handled().ReleaseMouseCapture();
}

// 포커스를 잃어도 이전 드래그가 다음 입력에 남지 않는다.
void SLMLeafLinkView::OnMouseCaptureLost(const FCaptureLostEvent& Event)
{
	SCompoundWidget::OnMouseCaptureLost(Event);
	HeldEnd = INDEX_NONE;
	Invalidate(EInvalidateWidgetReason::Paint);
}

// 창을 닫으면 월드의 검사대에서 그대로 다시 시작할 수 있다.
FReply SLMLeafLinkView::OnKeyDown(const FGeometry& Area, const FKeyEvent& Key)
{
	if (Key.GetKey() != EKeys::Escape) return SCompoundWidget::OnKeyDown(Area, Key);
	OnClosed.ExecuteIfBound();
	return FReply::Handled().ReleaseMouseCapture();
}
#undef LOCTEXT_NAMESPACE
