#include "LMPuzzle/LMDNALinkView.h"

#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LMDNALink"

namespace
{
	const FLinearColor Cyan(.16f, .85f, 1.f);
	const FLinearColor Muted(.29f, .41f, .52f);
	const FLinearColor Amber(1.f, .65f, .22f);
	const FLinearColor PairColors[] = {{.18f,.88f,1.f}, {.46f,.65f,1.f}, {.72f,.55f,1.f}, {.34f,1.f,.74f}};

	// DNA 상보 결합 규칙으로 반대편의 세 글자 표시를 만든다.
	FString Complement(const FString& Code)
	{
		FString Result;
		for (TCHAR Base : Code)
		{
			switch (Base)
			{
			case 'A': Result += 'T'; break;
			case 'T': Result += 'A'; break;
			case 'C': Result += 'G'; break;
			case 'G': Result += 'C'; break;
			default: return FString();
			}
		}
		return Result;
	}

	// 왼쪽 0~3, 오른쪽 4~7의 단자 위치를 화면과 입력이 공유한다.
	FVector2f NodePoint(int32 Node)
	{
		return FVector2f(Node < 4 ? 284.f : 676.f, 220.f + (Node % 4) * 80.f);
	}

	// 연결선은 부드럽게 휘어 단자와 중앙 복원 그림을 이어 준다.
	FVector2f WirePoint(FVector2f Start, FVector2f End, float Along)
	{
		const float Back = 1.f - Along;
		const float Direction = End.X >= Start.X ? 110.f : -110.f;
		return Start * (Back * Back * Back) + (Start + FVector2f(Direction,0)) * (3.f * Back * Back * Along) + (End - FVector2f(Direction,0)) * (3.f * Back * Along * Along) + End * (Along * Along * Along);
	}
}

// 이전 실행의 진행을 비우고 모호하지 않은 네 쌍만 준비한다.
bool FLMDNALinkState::Initialize(const TArray<FString>& Codes)
{
	Left.Reset();
	Right.Reset();
	Joined.Reset();
	if (Codes.Num() != 4) return false;
	for (int32 Index = 0; Index < Codes.Num(); ++Index)
		if (Codes[Index].Len() != 3 || Complement(Codes[Index]).Len() != 3 || Codes.Find(Codes[Index]) != Index) return false;
	Left = Codes;
	for (int32 Index : {2, 0, 3, 1}) Right.Add(Complement(Left[Index]));
	Joined.Init(INDEX_NONE, 4);
	return true;
}

// 잘못된 입력은 기존 정답을 바꾸지 않으며 중복 성공도 세지 않는다.
bool FLMDNALinkState::TryConnect(int32 LeftIndex, int32 RightIndex)
{
	if (!Left.IsValidIndex(LeftIndex) || !Right.IsValidIndex(RightIndex) || !Joined.IsValidIndex(LeftIndex)) return false;
	if (Joined[LeftIndex] != INDEX_NONE || Joined.Contains(RightIndex) || Complement(Left[LeftIndex]) != Right[RightIndex]) return false;
	Joined[LeftIndex] = RightIndex;
	return true;
}

// 그림과 완료 조건이 같은 진행 수를 사용한다.
int32 FLMDNALinkState::GetCount() const
{
	int32 Count = 0;
	for (int32 Target : Joined)
		if (Target != INDEX_NONE) ++Count;
	return Count;
}

// 고정 논리 크기를 바깥 ScaleBox가 화면에 맞게 줄여 입력과 그림을 일치시킨다.
void SLMDNALinkView::Construct(const FArguments& Args)
{
	LinkState = Args._LinkState;
	OnLinked = Args._OnLinked;
	OnCompleted = Args._OnCompleted;
	OnClosed = Args._OnClosed;
	check(LinkState.IsValid() && LinkState->Left.Num() == 4);
	if (LinkState->IsComplete()) CompleteTime = FSlateApplication::Get().GetCurrentTime();
	ChildSlot
	[
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.012f,.022f,.039f)).Padding(36)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)
				[SNew(STextBlock).Text(LOCTEXT("Title", "유전자 복원")).Font(FCoreStyle::GetDefaultFontStyle("Bold", 28)).ColorAndOpacity(FLinearColor(.82f,.95f,1.f))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[SNew(SButton).IsFocusable(false).ContentPadding(FMargin(16,8)).Text(LOCTEXT("Close", "닫기  Esc")).OnClicked_Lambda([this]() { Close(); return FReply::Handled(); })]
			]
		]
	];
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SLMDNALinkView::Animate));
}

// 패널의 정상·선택·오답·완료 상태를 색과 문자로 함께 표현한다.
int32 SLMDNALinkView::OnPaint(const FPaintArgs& Args, const FGeometry& Area, const FSlateRect& Clip, FSlateWindowElementList& Draw, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	const int32 Ink = SCompoundWidget::OnPaint(Args, Area, Clip, Draw, Layer, Style, bEnabled) + 1;
	const double Now = FSlateApplication::Get().GetCurrentTime();
	const int32 Count = LinkState->GetCount();
	auto Box = [&](FVector2f Position, FVector2f Size, FLinearColor Color)
	{
		FSlateDrawElement::MakeBox(Draw, Ink, Area.ToPaintGeometry(Size, FSlateLayoutTransform(Position)), FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Color);
	};
	auto Text = [&](FVector2f Position, const FString& Words, int32 Size, FLinearColor Color)
	{
		FSlateDrawElement::MakeText(Draw, Ink + 3, Area.ToPaintGeometry(FVector2f(400,40), FSlateLayoutTransform(Position)), Words, FCoreStyle::GetDefaultFontStyle("Regular", Size), ESlateDrawEffect::None, Color);
	};
	auto Line = [&](const TArray<FVector2f>& Points, FLinearColor Color, float Width)
	{
		FSlateDrawElement::MakeLines(Draw, Ink + 1, Area.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Width);
	};
	auto Circle = [&](FVector2f Center, float Radius, FLinearColor Color, float Width)
	{
		TArray<FVector2f> Points;
		for (int32 Step = 0; Step <= 32; ++Step)
		{
			const float Angle = Step * UE_TWO_PI / 32.f;
			Points.Add(Center + FVector2f(FMath::Cos(Angle),FMath::Sin(Angle)) * Radius);
		}
		Line(Points, Color, Width);
	};
	Box({36,91}, {888,1}, FLinearColor(.13f,.29f,.37f));
	Text({36,104}, TEXT("B-07  /  보존 유전 정보"), 14, Muted);
	Text({693,104}, FString::Printf(TEXT("복원 연결   %d / 4"), Count), 16, Cyan);
	Box({36,139}, {888,42}, FLinearColor(.025f,.052f,.073f));
	Text({57,149}, TEXT("결합 규칙    A ↔ T     C ↔ G"), 18, FLinearColor(.73f,.86f,.93f));
	Text({614,151}, TEXT("맞는 서열끼리 연결하세요"), 15, Muted);

	// 이미 맞춘 선은 유지하고 최근 연결에만 짧은 신호를 흘린다.
	for (int32 Pair = 0; Pair < 4; ++Pair)
	{
		if (LinkState->Joined[Pair] == INDEX_NONE) continue;
		const FVector2f Start = NodePoint(Pair), End = NodePoint(LinkState->Joined[Pair] + 4);
		TArray<FVector2f> Curve;
		for (int32 Step = 0; Step <= 32; ++Step) Curve.Add(WirePoint(Start, End, Step / 32.f));
		Line(Curve, PairColors[Pair] * FLinearColor(.48f,.48f,.48f,1.f), 2.f);
		if (Pair == LastPair && Now - LastLinkTime < .65)
			Circle(WirePoint(Start, End, FMath::Clamp(float((Now - LastLinkTime) / .65),0.f,1.f)), 5.f, PairColors[Pair], 4.f);
	}
	if (HeldNode != INDEX_NONE)
	{
		TArray<FVector2f> Curve;
		for (int32 Step = 0; Step <= 24; ++Step) Curve.Add(WirePoint(NodePoint(HeldNode), Pointer, Step / 24.f));
		Line(Curve, Amber, 3.f);
	}

	// 중앙 DNA는 연결 개수에 따라 아래에서부터 네 구간이 복원된다.
	for (int32 Section = 0; Section < 4; ++Section)
	{
		const bool bRestored = Section < Count;
		const FLinearColor Color = bRestored ? Cyan : FLinearColor(.1f,.2f,.27f);
		for (int32 Side : {-1, 1})
		{
			TArray<FVector2f> Strand;
			for (int32 Step = 0; Step <= 20; ++Step)
			{
				const float Along = (Section + Step / 20.f) / 4.f;
				Strand.Add({480.f + Side * 55.f * FMath::Sin(Along * UE_PI * 4.f), 500.f - 300.f * Along});
			}
			Line(Strand, Color, bRestored ? 3.f : 1.5f);
		}
		for (int32 Rung = 1; Rung < 5; ++Rung)
		{
			const float Along = (Section + Rung / 5.f) / 4.f;
			const float Half = 55.f * FMath::Sin(Along * UE_PI * 4.f);
			Line({{480.f-Half,500.f-300.f*Along},{480.f+Half,500.f-300.f*Along}}, Color, 1.2f);
		}
	}
	for (int32 Node = 0; Node < 8; ++Node)
	{
		const bool bLeft = Node < 4;
		const int32 Row = Node % 4;
		const bool bDone = IsJoined(Node);
		const bool bHover = HitNode(Pointer) == Node && !bDone && HeldNode != Node;
		const int32 Pair = bLeft ? Row : LinkState->Joined.Find(Row);
		const FLinearColor Color = bDone ? PairColors[Pair] : (HeldNode == Node || bHover ? Amber : Muted);
		const FVector2f Point = NodePoint(Node);
		Box({bLeft ? 36.f : 660.f, Point.Y-29}, {264,58}, bDone ? FLinearColor(.025f,.075f,.09f) : FLinearColor(.025f,.039f,.059f));
		Box({bLeft ? 36.f : 920.f,Point.Y-29}, {4,58}, Color);
		Text({bLeft ? 55.f : 706.f,Point.Y-21}, bLeft ? LinkState->Left[Row] : LinkState->Right[Row], 24, bDone ? Color : FLinearColor(.85f,.9f,.94f));
		Text({bLeft ? 155.f : 814.f,Point.Y-10}, bDone ? TEXT("연결 완료") : TEXT("연결 대기"), 12, Color);
		Circle(Point, bHover ? 15.f : 12.f, Color, 2.5f);
		if (bDone) Circle(Point, 5.f, Color, 4.f);
	}
	Box({36,538}, {888,2}, FLinearColor(.06f,.14f,.2f));
	if (Count > 0) Box({36,538}, {888.f*Count/4.f,2}, Cyan);
	const bool bWrong = Now < WrongUntil;
	const FString Hint = Count == 4 ? TEXT("유전 정보 복원 완료 · 봉인 샘플을 준비합니다") : bWrong ? TEXT("맞지 않는 서열입니다. A–T, C–G 규칙을 확인하세요.") : TEXT("한쪽 단자를 잡아 맞는 반대편 단자에 놓으세요.");
	Text({54,560}, Hint, 19, bWrong ? Amber : FLinearColor(.78f,.88f,.94f));
	Text({54,597}, TEXT("맞춘 연결은 유지됩니다.  ·  Esc  닫기"), 13, Muted);
	return Ink + 3;
}

// 양쪽 카드 전체를 입력 영역으로 사용해 작은 점만 정확히 누를 필요를 없앤다.
int32 SLMDNALinkView::HitNode(FVector2f Point) const
{
	for (int32 Node = 0; Node < 8; ++Node)
	{
		const FVector2f Center = NodePoint(Node);
		const float LeftEdge = Node < 4 ? 36.f : 660.f;
		if (Point.X >= LeftEdge && Point.X <= LeftEdge+264.f && FMath::Abs(Point.Y-Center.Y) <= 29.f) return Node;
	}
	return INDEX_NONE;
}

// 오른쪽 단자도 같은 연결 목록에서 사용 여부를 찾는다.
bool SLMDNALinkView::IsJoined(int32 Node) const
{
	return Node < 4 ? LinkState->Joined[Node] != INDEX_NONE : LinkState->Joined.Contains(Node-4);
}

// 게임이 멈춘 동안에도 열린 검사 화면의 피드백만 갱신한다.
EActiveTimerReturnType SLMDNALinkView::Animate(double Now, float Delta)
{
	Invalidate(EInvalidateWidgetReason::Paint);
	if (CompleteTime >= 0. && Now-CompleteTime >= .85)
	{
		Complete();
		return EActiveTimerReturnType::Stop;
	}
	return EActiveTimerReturnType::Continue;
}

// 창 제거 중 다른 콜백이 들어와도 샘플 배출 요청을 중복하지 않는다.
void SLMDNALinkView::Complete()
{
	if (bSentComplete) return;
	bSentComplete = true;
	OnCompleted.ExecuteIfBound();
}

// 마지막 연결 직후 Esc를 눌러도 완료한 진행을 잃지 않는다.
void SLMDNALinkView::Close()
{
	if (LinkState->IsComplete()) Complete();
	else OnClosed.ExecuteIfBound();
}

// 어느 쪽에서 시작하든 같은 네 쌍 판정을 사용한다.
FReply SLMDNALinkView::OnMouseButtonDown(const FGeometry& Area, const FPointerEvent& Mouse)
{
	if (Mouse.GetEffectingButton() != EKeys::LeftMouseButton || LinkState->IsComplete()) return FReply::Handled();
	Pointer = FVector2f(Area.AbsoluteToLocal(Mouse.GetScreenSpacePosition()));
	const int32 PickedNode = HitNode(Pointer);
	if (PickedNode == INDEX_NONE || IsJoined(PickedNode)) return FReply::Handled();
	HeldNode = PickedNode;
	return FReply::Handled().CaptureMouse(AsShared()).SetUserFocus(AsShared());
}

// 캡처한 마우스가 창 밖으로 나가도 놓는 순간까지 추적한다.
FReply SLMDNALinkView::OnMouseMove(const FGeometry& Area, const FPointerEvent& Mouse)
{
	Pointer = FVector2f(Area.AbsoluteToLocal(Mouse.GetScreenSpacePosition()));
	Invalidate(EInvalidateWidgetReason::Paint);
	return HeldNode == INDEX_NONE ? FReply::Unhandled() : FReply::Handled();
}

// 같은 편·빈 공간·오답에 놓으면 현재 선만 취소하고 정답 진행을 보존한다.
FReply SLMDNALinkView::OnMouseButtonUp(const FGeometry& Area, const FPointerEvent& Mouse)
{
	if (Mouse.GetEffectingButton() != EKeys::LeftMouseButton || HeldNode == INDEX_NONE) return FReply::Handled();
	Pointer = FVector2f(Area.AbsoluteToLocal(Mouse.GetScreenSpacePosition()));
	const int32 TargetNode = HitNode(Pointer);
	const bool bOpposite = TargetNode != INDEX_NONE && (HeldNode < 4) != (TargetNode < 4);
	const int32 LeftIndex = HeldNode < 4 ? HeldNode : TargetNode;
	const int32 RightIndex = HeldNode < 4 ? TargetNode-4 : HeldNode-4;
	HeldNode = INDEX_NONE;
	const double Now = FSlateApplication::Get().GetCurrentTime();
	if (bOpposite && LinkState->TryConnect(LeftIndex, RightIndex))
	{
		LastPair = LeftIndex;
		LastLinkTime = Now;
		WrongUntil = -1.;
		if (LinkState->IsComplete()) CompleteTime = Now;
		// 새 정답 연결에만 알리므로 오답과 중복 입력에는 소리를 내지 않는다.
		OnLinked.ExecuteIfBound();
	}
	else WrongUntil = Now + 1.6;
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled().ReleaseMouseCapture();
}

// 포커스가 사라지면 정답은 그대로 두고 드래그만 해제한다.
void SLMDNALinkView::OnMouseCaptureLost(const FCaptureLostEvent& Event)
{
	SCompoundWidget::OnMouseCaptureLost(Event);
	HeldNode = INDEX_NONE;
}

// Esc 닫기에서도 기존 검사대의 커서·일시정지 복원을 사용한다.
FReply SLMDNALinkView::OnKeyDown(const FGeometry& Area, const FKeyEvent& Key)
{
	if (Key.GetKey() != EKeys::Escape) return SCompoundWidget::OnKeyDown(Area, Key);
	Close();
	return FReply::Handled().ReleaseMouseCapture();
}

#undef LOCTEXT_NAMESPACE
