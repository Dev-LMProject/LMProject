#include "LMUI/LMRuntimeRhythmWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Materials/MaterialInstanceDynamic.h"

#define LOCTEXT_NAMESPACE "LMRuntimeRhythmWidget"

namespace
{
	const FLinearColor ReadyColor(1.0f, 0.63f, 0.23f);
	const FLinearColor HitColor(0.26f, 1.0f, 0.72f);
	const FLinearColor MissColor(1.0f, 0.29f, 0.24f);
	const FName RingColorParameter(TEXT("RingColor"));

	// 기존 QTE 링 머티리얼의 반지름은 고정하고 이미지마다 선 굵기와 색을 지정한다.
	void SetUpRing(UImage* Ring, float Thickness, const FLinearColor& Color)
	{
		if (!Ring) return;
		if (UMaterialInstanceDynamic* Material = Ring->GetDynamicMaterial())
		{
			Material->SetScalarParameterValue(TEXT("TimeLeft"), 1.0f);
			Material->SetScalarParameterValue(TEXT("MinRadius"), 0.44f);
			Material->SetScalarParameterValue(TEXT("MaxRadius"), 0.44f);
			Material->SetScalarParameterValue(TEXT("Thickness"), Thickness);
			Material->SetScalarParameterValue(TEXT("Feather"), 0.006f);
			Material->SetVectorParameterValue(RingColorParameter, Color);
		}
	}
}

// 같은 중심에 그린 기준선이 두꺼워 판정 순간에도 두 원의 겹침을 읽을 수 있다.
void ULMRuntimeRhythmWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	SetUpRing(TargetRing, 0.030f, ReadyColor);
	SetUpRing(TimingRing, 0.012f, FLinearColor::White);
}

// 위젯 자체의 시계 없이 현재 재생 위치에 해당하는 크기와 판정을 그대로 그린다.
void ULMRuntimeRhythmWidget::ShowRhythmNote(const FKey& Key, float RingScale, int32 NoteNumber, int32 TotalNotes, int32 SuccessfulNotes, bool bJudged, bool bHit)
{
	if (!Key.IsValid())
	{
		SetVisibility(ESlateVisibility::Collapsed);
		ShownNoteNumber = INDEX_NONE;
		return;
	}
	if (!TimingRing || !TargetRing || !KeyText || !NoteText) return;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	TimingRing->SetRenderScale(FVector2D(RingScale));

	// 같은 노트의 키와 점수는 판정 때만 바뀌므로 매 프레임 글자를 다시 조판하지 않는다.
	if (ShownNoteNumber == NoteNumber && bShowingJudgment == bJudged) return;
	ShownNoteNumber = NoteNumber;
	bShowingJudgment = bJudged;

	const bool bMouseKey = Key == EKeys::LeftMouseButton || Key == EKeys::RightMouseButton;
	FText KeyLabel = Key.GetDisplayName(false);
	if (bMouseKey)
		KeyLabel = Key == EKeys::LeftMouseButton ? LOCTEXT("LeftMouse", "좌클릭") : LOCTEXT("RightMouse", "우클릭");
	KeyText->SetText(KeyLabel);
	KeyText->SetRenderScale(FVector2D(bMouseKey ? 0.64f : 1.0f));

	const FLinearColor& FeedbackColor = bJudged ? (bHit ? HitColor : MissColor) : ReadyColor;
	if (UMaterialInstanceDynamic* Material = TargetRing->GetDynamicMaterial())
		Material->SetVectorParameterValue(RingColorParameter, FeedbackColor);
	NoteText->SetColorAndOpacity(bJudged ? FeedbackColor : FLinearColor::White);
	if (bJudged)
	{
		const FText Status = bHit ? LOCTEXT("Hit", "✓ 성공") : LOCTEXT("Miss", "× 실패");
		NoteText->SetText(FText::Format(LOCTEXT("Result", "{0}   ·   적중 {1}/{2}"), Status, SuccessfulNotes, TotalNotes));
	}
	else
		NoteText->SetText(FText::Format(LOCTEXT("Beat", "박자 {0}/{1}   ·   적중 {2}"), NoteNumber, TotalNotes, SuccessfulNotes));
}

#undef LOCTEXT_NAMESPACE
