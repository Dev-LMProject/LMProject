#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "LMPostProcessCameraModifier.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;

/** 호출자가 전달한 효과 상태를 로컬 플레이어의 화면에 합성한다. */
UCLASS()
class LUMIA_API ULMPostProcessCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	// 스캔 머티리얼과 비네트 전용 후처리 설정을 준비한다.
	ULMPostProcessCameraModifier();

	// 지정한 위치에서 스캔 파동을 시작한다. 반경을 생략한 호출은 기존 대상 강조를 사용한다.
	UFUNCTION(BlueprintCallable, Category = "LM|PostProcess|Scan")
	bool StartScanPostProcess(int32 StencilValue, FVector ScanOrigin = FVector::ZeroVector, float ScanRadius = 0.0f);
	
	/** 전달받은 표시 강도(0~1)를 스캔 머티리얼에 적용한다. */
	UFUNCTION(BlueprintCallable, Category = "LM|PostProcess|Scan")
	void UpdateScanPostProcess(float ScanAlpha);

	// 스캔이 소유한 파동과 비네트를 해제한다.
	UFUNCTION(BlueprintCallable, Category = "LM|PostProcess|Scan")
	void StopScanPostProcess();

	// 화면 가장자리를 어둡게 한 뒤 실제 시간에 따라 되돌린다. 강도나 시간이 0이면 이 효과를 해제한다.
	UFUNCTION(BlueprintCallable, Category = "LM|PostProcess|Vignette")
	void PlayVignette(float _VignetteStrength = 0.9f, float _VignetteSeconds = 0.3f);

	// 스캔 시작 시 화면 가장자리를 어둡게 하는 최대 가중치다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "LM|PostProcess|Scan", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ScanVignetteStrength = 0.55f;

protected:
	// 현재 카메라에 스캔 머티리얼과 비네트를 각각의 가중치로 합성한다.
	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

	UPROPERTY(EditDefaultsOnly, Category = "LM|PostProcess|Scan")
	TObjectPtr<UMaterialInterface> ScanMaterial;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ScanMID;

	UPROPERTY(Transient)
	FPostProcessSettings ActivePostProcessSettings;

	UPROPERTY(Transient)
	FPostProcessSettings VignetteSettings;

	bool bScanPostProcessActive = false;
	float CurrentScanAlpha = 0.0f;
	float VignetteStrength = 0.0f;
	float VignetteSeconds = 0.0f;
	double VignetteEndTime = 0.0;
};
