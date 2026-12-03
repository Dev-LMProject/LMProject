#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "LMPostProcessCameraModifier.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class ULMScreenEffectCameraModifier;

// 로컬 플레이어의 스캔 파동을 관리하고 스캔의 강도를 비네트 모듈에 전달한다.
UCLASS()
class LUMIA_API ULMPostProcessCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	// 대상 강조와 파동에 사용할 스캔 머티리얼을 준비한다.
	ULMPostProcessCameraModifier();

	// 지정한 위치에서 스캔 파동을 시작한다. 반경을 생략한 호출은 기존 대상 강조를 사용한다.
	UFUNCTION(BlueprintCallable, Category = "LM|PostProcess|Scan")
	bool StartScanPostProcess(int32 StencilValue, FVector ScanOrigin = FVector::ZeroVector, float ScanRadius = 0.0f);

	// 컴포넌트가 정한 최대 비네트 강도를 이번 스캔에만 적용한다.
	bool StartScanWithStrength(int32 StencilValue, FVector ScanOrigin, float ScanRadius, TOptional<float> Strength);
	
	/** 전달받은 표시 강도(0~1)를 스캔 머티리얼에 적용한다. */
	UFUNCTION(BlueprintCallable, Category = "LM|PostProcess|Scan")
	void UpdateScanPostProcess(float ScanAlpha);

	// 스캔이 소유한 파동과 비네트를 해제한다.
	UFUNCTION(BlueprintCallable, Category = "LM|PostProcess|Scan")
	void StopScanPostProcess();

	// 기존 블루프린트의 시간제 비네트 요청을 비네트 모듈에 전달한다.
	UFUNCTION(BlueprintCallable, Category = "LM|PostProcess|Vignette")
	void PlayVignette(float _VignetteStrength = 0.9f, float _VignetteSeconds = 0.3f);

	// 스캔을 직접 시작하는 호출의 기본 강도다. 플레이어 스캔은 ScanComponent의 값을 전달한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "LM|PostProcess|Scan", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ScanVignetteStrength = 0.55f;

protected:
	// 현재 카메라에 스캔 파동과 대상 강조 머티리얼을 합성한다.
	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

	UPROPERTY(EditDefaultsOnly, Category = "LM|PostProcess|Scan")
	TObjectPtr<UMaterialInterface> ScanMaterial;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ScanMID;

	UPROPERTY(Transient)
	FPostProcessSettings ActivePostProcessSettings;

	TWeakObjectPtr<ULMScreenEffectCameraModifier> ScanVignette;
	TOptional<float> ActiveScanStrength;
	bool bScanPostProcessActive = false;
};
