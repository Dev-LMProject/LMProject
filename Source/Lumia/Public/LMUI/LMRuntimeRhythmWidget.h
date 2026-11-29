#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "LMUI/LMQTEWidget.h"
#include "LMRuntimeRhythmWidget.generated.h"

class UImage;
class UTextBlock;

// 판정기가 보낸 박자에 맞춰 고정 원과 수축 원을 겹쳐 보여 준다.
UCLASS(Abstract, Blueprintable)
class LUMIA_API ULMRuntimeRhythmWidget : public ULMQTEWidget
{
	GENERATED_BODY()

public:
	// 키가 없는 구간은 숨기고 유효한 노트의 입력 키와 판정 결과를 표시한다.
	UFUNCTION(BlueprintCallable, Category = "LM|QTE")
	void ShowRhythmNote(const FKey& Key, float RingScale, int32 NoteNumber, int32 TotalNotes, int32 SuccessfulNotes, bool bJudged, bool bHit);

protected:
	// 디자이너와 게임에서 두 원이 같은 반지름을 기준으로 그려지게 한다.
	virtual void NativePreConstruct() override;

	UPROPERTY(BlueprintReadOnly, Category = "LM|QTE", meta = (BindWidget))
	TObjectPtr<UImage> TargetRing;

	UPROPERTY(BlueprintReadOnly, Category = "LM|QTE", meta = (BindWidget))
	TObjectPtr<UImage> TimingRing;

	UPROPERTY(BlueprintReadOnly, Category = "LM|QTE", meta = (BindWidget))
	TObjectPtr<UTextBlock> KeyText;

	UPROPERTY(BlueprintReadOnly, Category = "LM|QTE", meta = (BindWidget))
	TObjectPtr<UTextBlock> NoteText;

private:
	int32 ShownNoteNumber = INDEX_NONE;
	bool bShowingJudgment = false;
};
