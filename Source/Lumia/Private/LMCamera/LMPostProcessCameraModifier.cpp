#include "LMCamera/LMPostProcessCameraModifier.h"

#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// 시간제 비네트가 사라지는 동안에도 진행 중인 스캔의 강도는 유지한다.
	constexpr float GetVignetteWeight(float ScanWeight, float PulseStrength, float PulseSeconds, double SecondsLeft)
	{
		const double PulseAlpha = PulseSeconds > 0.0f ? FMath::Clamp(SecondsLeft / PulseSeconds, 0.0, 1.0) : 0.0;
		return FMath::Max(ScanWeight, PulseStrength * static_cast<float>(PulseAlpha));
	}
	static_assert(GetVignetteWeight(0.5f, 1.0f, 1.0f, 0.75) == 0.75f);
	static_assert(GetVignetteWeight(0.5f, 1.0f, 1.0f, -0.1) == 0.5f);
	static_assert(GetVignetteWeight(0.0f, 1.0f, 0.0f, 0.0) == 0.0f);
}

// 비네트는 렌즈 강도 하나만 덮어쓰고 장면의 나머지 후처리를 따른다.
ULMPostProcessCameraModifier::ULMPostProcessCameraModifier()
{
	bDisabled = true;
	VignetteSettings.bOverride_VignetteIntensity = true;
	VignetteSettings.VignetteIntensity = 1.0f;

	// 기존 연결을 기본값으로 유지하며 Modifier BP에서 머테리얼이나 MI로 교체할 수 있다.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DefaultScanMaterial(TEXT("/Game/_BP/LMPuzzle/LMItem/LMArmory/M_LM_ScanHighlight.M_LM_ScanHighlight"));
	ScanMaterial = DefaultScanMaterial.Object;
}

// 이번 스캔의 시전 위치와 범위를 카메라 후처리에 적용한다.
bool ULMPostProcessCameraModifier::StartScanPostProcess(int32 StencilValue, FVector ScanOrigin, float ScanRadius)
{
	const APlayerController* PlayerController = IsValid(CameraOwner.Get())
		? CameraOwner->GetOwningPlayerController() : nullptr;
	if (!IsValid(PlayerController) || !PlayerController->IsLocalController() ||
		StencilValue < 1 || StencilValue > 255 || ScanOrigin.ContainsNaN() || !FMath::IsFinite(ScanRadius) || ScanRadius < 0.0f)
	{
		return false;
	}

	const UMaterial* Material = IsValid(ScanMaterial.Get()) ? ScanMaterial->GetMaterial() : nullptr;
	if (!IsValid(Material) || Material->MaterialDomain != MD_PostProcess)
	{
		UE_LOG(LogTemp, Warning, TEXT("Assign a post-process material or material instance to ScanMaterial."));
		return false;
	}

	if (!IsValid(ScanMID.Get()))
	{
		ScanMID = UMaterialInstanceDynamic::Create(ScanMaterial.Get(), this);
	}
	if (!IsValid(ScanMID.Get()))
	{
		return false;
	}

	// 시전 위치는 고정하고 파동의 진행은 GA가 갱신하는 ScanAlpha를 따른다.
	ScanMID->SetVectorParameterValue(TEXT("ScanOrigin"), FLinearColor(ScanOrigin));
	ScanMID->SetScalarParameterValue(TEXT("ScanMaxRadius"), ScanRadius);
	ScanMID->SetScalarParameterValue(TEXT("ScanStencilValue"), static_cast<float>(StencilValue));
	ActivePostProcessSettings.AddBlendable(ScanMID.Get(), 1.0f);
	bScanPostProcessActive = true;
	UpdateScanPostProcess(1.0f);
	EnableModifier();
	return true;
}

// 파동과 화면 가장자리가 같은 스캔 페이드를 사용하게 한다.
void ULMPostProcessCameraModifier::UpdateScanPostProcess(float ScanAlpha)
{
	if (!bScanPostProcessActive || !IsValid(ScanMID.Get()) || !FMath::IsFinite(ScanAlpha))
	{
		return;
	}

	CurrentScanAlpha = FMath::Clamp(ScanAlpha, 0.0f, 1.0f);
	ScanMID->SetScalarParameterValue(TEXT("ScanAlpha"), CurrentScanAlpha);
}

// 스캔이 취소되더라도 다른 상황에서 재생한 비네트는 자기 시간까지 유지한다.
void ULMPostProcessCameraModifier::StopScanPostProcess()
{
	bScanPostProcessActive = false;
	CurrentScanAlpha = 0.0f;
	if (IsValid(ScanMID.Get()))
	{
		ScanMID->SetScalarParameterValue(TEXT("ScanAlpha"), 0.0f);
		ActivePostProcessSettings.RemoveBlendable(ScanMID.Get());
	}

	// 스캔 종료가 다른 효과까지 중단하지 않도록 남은 효과를 확인한다.
	if (ActivePostProcessSettings.WeightedBlendables.Array.IsEmpty() && FPlatformTime::Seconds() >= VignetteEndTime)
		DisableModifier(true);
}

// 회피 슬로 모션 중에도 요청한 실제 시간에 화면이 복귀하도록 종료 시각을 기록한다.
void ULMPostProcessCameraModifier::PlayVignette(float _VignetteStrength, float _VignetteSeconds)
{
	if (!CameraOwner || !FMath::IsFinite(_VignetteStrength) || !FMath::IsFinite(_VignetteSeconds))
	{
		return;
	}

	VignetteStrength = FMath::Clamp(_VignetteStrength, 0.0f, 1.0f);
	VignetteSeconds = VignetteStrength > 0.0f ? FMath::Max(_VignetteSeconds, 0.0f) : 0.0f;
	VignetteEndTime = FPlatformTime::Seconds() + VignetteSeconds;
	if (VignetteSeconds > 0.0f)
		EnableModifier();
}

// 카메라의 원래 비네트 값에서 목표 강도로 섞어 스캔 파동의 가중치를 보존한다.
void ULMPostProcessCameraModifier::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings)
{
	Super::ModifyPostProcess(DeltaTime, PostProcessBlendWeight, PostProcessSettings);
	PostProcessSettings = ActivePostProcessSettings;
	PostProcessBlendWeight = ActivePostProcessSettings.WeightedBlendables.Array.IsEmpty() ? 0.0f : 1.0f;

	const float ScanWeight = CurrentScanAlpha * FMath::Clamp(ScanVignetteStrength, 0.0f, 1.0f);
	const float VignetteWeight = GetVignetteWeight(ScanWeight, VignetteStrength, VignetteSeconds, VignetteEndTime - FPlatformTime::Seconds());
	if (VignetteWeight > 0.0f)
		CameraOwner->AddCachedPPBlend(VignetteSettings, VignetteWeight, VTBlendOrder_Override);
	else if (PostProcessBlendWeight == 0.0f)
		DisableModifier(true);
}
