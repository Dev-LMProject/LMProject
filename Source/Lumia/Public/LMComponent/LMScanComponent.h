// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/PrimitiveComponent.h"
#include "LMScanComponent.generated.h"

class UMeshComponent;
class ULMPostProcessCameraModifier;
class USoundBase;

//스캔된 객체의 태두리를 따기 위한 메시 정보 구조체
struct FLMScanMeshState
{
	// 메시와 스캔 전용 글자의 원래 렌더링 설정을 수명을 늘리지 않고 기억한다.
	TWeakObjectPtr<UMeshComponent> Mesh;

	bool bRenderCustomDepth = false;
	int32 StencilValue = 0;

	ERendererStencilMask WriteMask =
		ERendererStencilMask::ERSM_Default;
};
UCLASS(ClassGroup=(Scan), meta=(BlueprintSpawnableComponent))
class LUMIA_API ULMScanComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	ULMScanComponent();
	// 시전 지점을 기준으로 스캔 대상을 찾고 화면 연출을 시작한다.
	UFUNCTION(BlueprintCallable,Category="Scan")
	bool StartScan();
	UFUNCTION(BlueprintCallable, Category = "Scan")
	bool UpdateScanIntensity(float Alpha);
	UFUNCTION(BlueprintCallable,Category="Scan")
	void StopScan();
	bool InitializeScan(ULMPostProcessCameraModifier* InPostProcessModifier);

	// 스캔이 실제로 시작됐을 때 로컬에서 한 번 재생한다. 비워 두면 소리를 생략한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Scan")
	TSoftObjectPtr<USoundBase> ScanSound;

	// 스캔 파동이 시작할 때의 비네트 강도다. 페이드 시간은 스캔 능력의 ScanDuration을 따른다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Scan|Vignette", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ScanVignetteStrength = 0.55f;
protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	UPROPERTY(EditDefaultsOnly, Category = "Scan", meta = (ClampMin = "1.0", Units = "cm"))
	float ScanRadius = 2000.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Scan", meta = (ClampMin = "1", ClampMax = "255"))
	int32 ScanStencilValue = 1;

private:
	bool bIsScanning = false;

	// 시전 지점 주위에서 스캔할 장치와 단서를 찾는다.
	TArray<AActor*> CollectScanTargets(const FVector& ScanOrigin) const;
	TArray<FLMScanMeshState> SavedMeshStates;

	void HighlightActor(AActor* Target, int32 Stencil);
	void RestoreHighlights();
	
	TWeakObjectPtr<ULMPostProcessCameraModifier> PostProcessModifier;
};
