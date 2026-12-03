#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Engine/Scene.h"
#include "LMScreenEffectCameraModifier.generated.h"

class APlayerCameraManager;

// 자식 클래스의 후처리 설정 하나를 재생한다. 같은 효과를 요청한 출처별로 강도와 시간을 보관한다.
UCLASS(Abstract, Blueprintable)
class LUMIA_API ULMScreenEffectCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	// 첫 요청을 받을 때까지 카메라 갱신을 생략한다.
	ULMScreenEffectCameraModifier();

	// 이 카메라에서 같은 클래스의 효과를 찾아 재사용하고 첫 호출에서만 등록한다.
	UFUNCTION(BlueprintCallable, Category = "LM|PostProcess", meta = (DeterminesOutputType = "EffectClass"))
	static ULMScreenEffectCameraModifier* GetScreenEffect(APlayerCameraManager* PlayerCamera, TSubclassOf<ULMScreenEffectCameraModifier> EffectClass);

	// 이 출처의 강도를 유지한다. 0을 전달하면 이 출처의 요청만 해제한다.
	UFUNCTION(BlueprintCallable, Category = "LM|PostProcess", meta = (DefaultToSelf = "Source", AdvancedDisplay = "Source"))
	void SetEffectStrength(float Strength, UObject* Source = nullptr);

	// 선택한 등장 시간 뒤 실제 시간 기준 초 동안 0으로 줄인다. 재호출은 현재 강도에서 이어진다.
	UFUNCTION(BlueprintCallable, Category = "LM|PostProcess", meta = (DefaultToSelf = "Source", AdvancedDisplay = "Source"))
	void PlayEffect(float Strength = 1.0f, float Seconds = 0.3f, UObject* Source = nullptr);

	// 이 효과에 들어온 모든 요청을 즉시 해제한다.
	UFUNCTION(BlueprintCallable, Category = "LM|PostProcess")
	void StopEffect();

protected:
	// 자식 블루프린트에서 이 효과가 바꿀 속성의 오버라이드와 목표값을 지정한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|PostProcess")
	FPostProcessSettings EffectSettings;

	// 0이면 기존 즉시 재생을 유지한다. 시간제 효과에만 부드러운 등장과 퇴장을 적용한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|PostProcess", meta = (ClampMin = "0.0", ClampMax = "1.0", Units = "s"))
	float FadeInSeconds = 0.0f;

	// 살아 있는 요청 중 가장 강한 값을 이 효과의 후처리 설정에 적용한다.
	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

private:
	struct FLMScreenEffectRequest
	{
		float Strength;
		float FadeSeconds;
		float RiseSeconds;
		float StartStrength;
		double EndTime;
	};

	// 같은 출처의 이전 요청을 교체한다. 유지 요청은 페이드 시간이 0이다.
	void SetRequest(UObject* Source, float Strength, float FadeSeconds);

	TMap<TWeakObjectPtr<UObject>, FLMScreenEffectRequest> Requests;
};
