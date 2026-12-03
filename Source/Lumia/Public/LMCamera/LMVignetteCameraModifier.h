#pragma once

#include "LMCamera/LMScreenEffectCameraModifier.h"
#include "LMVignetteCameraModifier.generated.h"

// 화면 가장자리를 어둡게 하는 카메라 효과다.
UCLASS()
class LUMIA_API ULMVignetteCameraModifier : public ULMScreenEffectCameraModifier
{
	GENERATED_BODY()

public:
	// 강도 1에서 렌즈 비네트가 최대가 되도록 목표값을 지정한다.
	ULMVignetteCameraModifier()
	{
		EffectSettings.bOverride_VignetteIntensity = true;
		EffectSettings.VignetteIntensity = 1.0f;
	}
};
