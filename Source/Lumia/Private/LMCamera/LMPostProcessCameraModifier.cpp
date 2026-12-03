#include "LMCamera/LMPostProcessCameraModifier.h"

#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "LMCamera/LMVignetteCameraModifier.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

// 스캔이 시작될 때만 파동 머티리얼을 카메라에 올린다.
ULMPostProcessCameraModifier::ULMPostProcessCameraModifier()
{
	bDisabled = true;

	// 기존 연결을 기본값으로 유지하며 Modifier BP에서 머테리얼이나 MI로 교체할 수 있다.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DefaultScanMaterial(TEXT("/Game/_BP/LMPuzzle/LMItem/LMArmory/M_LM_ScanHighlight.M_LM_ScanHighlight"));
	ScanMaterial = DefaultScanMaterial.Object;
}

// 블루프린트에서 직접 시작한 스캔은 기존 모디파이어의 강도 설정을 계속 따른다.
bool ULMPostProcessCameraModifier::StartScanPostProcess(int32 StencilValue, FVector ScanOrigin, float ScanRadius)
{
	return StartScanWithStrength(StencilValue, ScanOrigin, ScanRadius, {});
}

// 시전 위치와 범위를 고정하고 실제로 시작한 스캔에만 전용 비네트 강도를 보관한다.
bool ULMPostProcessCameraModifier::StartScanWithStrength(int32 StencilValue, FVector ScanOrigin, float ScanRadius, TOptional<float> Strength)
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
	ActiveScanStrength = Strength;
	ScanVignette = ULMScreenEffectCameraModifier::GetScreenEffect(CameraOwner.Get(), ULMVignetteCameraModifier::StaticClass());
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

	const float CurrentScanAlpha = FMath::Clamp(ScanAlpha, 0.0f, 1.0f);
	ScanMID->SetScalarParameterValue(TEXT("ScanAlpha"), CurrentScanAlpha);
	if (ULMScreenEffectCameraModifier* Vignette = ScanVignette.Get())
		Vignette->SetEffectStrength(CurrentScanAlpha * FMath::Clamp(ActiveScanStrength.Get(ScanVignetteStrength), 0.0f, 1.0f), this);
}

// 스캔이 취소되더라도 다른 상황에서 재생한 비네트는 자기 시간까지 유지한다.
void ULMPostProcessCameraModifier::StopScanPostProcess()
{
	bScanPostProcessActive = false;
	if (ULMScreenEffectCameraModifier* Vignette = ScanVignette.Get())
		Vignette->SetEffectStrength(0.0f, this);
	ScanVignette.Reset();
	ActiveScanStrength.Reset();
	if (IsValid(ScanMID.Get()))
	{
		ScanMID->SetScalarParameterValue(TEXT("ScanAlpha"), 0.0f);
		ActivePostProcessSettings.RemoveBlendable(ScanMID.Get());
	}

	if (ActivePostProcessSettings.WeightedBlendables.Array.IsEmpty())
		DisableModifier(true);
}

// 기존 호출에서도 회피와 같은 시간제 비네트를 제어할 수 있게 한다.
void ULMPostProcessCameraModifier::PlayVignette(float _VignetteStrength, float _VignetteSeconds)
{
	if (ULMScreenEffectCameraModifier* Vignette = ULMScreenEffectCameraModifier::GetScreenEffect(CameraOwner.Get(), ULMVignetteCameraModifier::StaticClass()))
		Vignette->PlayEffect(_VignetteStrength, _VignetteSeconds);
}

// 스캔 머티리얼은 자체 알파를 사용하므로 카메라에는 원래 가중치로 전달한다.
void ULMPostProcessCameraModifier::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings)
{
	Super::ModifyPostProcess(DeltaTime, PostProcessBlendWeight, PostProcessSettings);
	PostProcessSettings = ActivePostProcessSettings;
	PostProcessBlendWeight = ActivePostProcessSettings.WeightedBlendables.Array.IsEmpty() ? 0.0f : 1.0f;
}
