#pragma once

#include "LMCamera/LMScreenEffectCameraModifier.h"
#include "LMGrayscaleCameraModifier.generated.h"

// 장면의 밝기 차이를 유지하면서 색을 빼는 카메라 효과다.
UCLASS()
class LUMIA_API ULMGrayscaleCameraModifier : public ULMScreenEffectCameraModifier
{
	GENERATED_BODY()

public:
	// 강도 1에서 RGB 채도가 0이 되도록 목표값을 지정한다.
	ULMGrayscaleCameraModifier()
	{
		EffectSettings.bOverride_ColorSaturation = true;
		EffectSettings.ColorSaturation = FVector4(0.0f, 0.0f, 0.0f, 1.0f);
	}
};
