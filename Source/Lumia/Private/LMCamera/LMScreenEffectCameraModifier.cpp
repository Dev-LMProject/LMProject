#include "LMCamera/LMScreenEffectCameraModifier.h"

#include "Camera/PlayerCameraManager.h"
#include "HAL/PlatformTime.h"

namespace
{
	// 유지 요청은 강도를 보존하고, 시간제 요청은 남은 시간 비율에 따라 줄인다.
	constexpr float GetScreenEffectWeight(float Strength, float FadeSeconds, double SecondsLeft)
	{
		const double Alpha = FadeSeconds > 0.0f ? FMath::Clamp(SecondsLeft / FadeSeconds, 0.0, 1.0) : 1.0;
		return Strength * static_cast<float>(Alpha);
	}
}

// 요청이 들어오기 전에는 카메라의 후처리 순회에서 건너뛴다.
ULMScreenEffectCameraModifier::ULMScreenEffectCameraModifier()
{
	bDisabled = true;
}

// 엔진의 모디파이어 목록을 그대로 사용해 카메라마다 클래스당 한 인스턴스를 돌려준다.
ULMScreenEffectCameraModifier* ULMScreenEffectCameraModifier::GetScreenEffect(APlayerCameraManager* PlayerCamera, TSubclassOf<ULMScreenEffectCameraModifier> EffectClass)
{
	if (!IsValid(PlayerCamera) || !EffectClass || EffectClass->HasAnyClassFlags(CLASS_Abstract))
	{
		return nullptr;
	}
	if (UCameraModifier* ExistingEffect = PlayerCamera->FindCameraModifierByClass(EffectClass))
		return Cast<ULMScreenEffectCameraModifier>(ExistingEffect);
	return Cast<ULMScreenEffectCameraModifier>(PlayerCamera->AddNewCameraModifier(EffectClass));
}

// 스캔 페이드처럼 호출자가 직접 갱신하는 강도를 보관한다.
void ULMScreenEffectCameraModifier::SetEffectStrength(float Strength, UObject* Source)
{
	SetRequest(Source, Strength, 0.0f);
}

// 슬로 모션에도 화면이 지정된 실제 시간에 돌아오도록 페이드 길이를 기록한다.
void ULMScreenEffectCameraModifier::PlayEffect(float Strength, float Seconds, UObject* Source)
{
	if (!FMath::IsFinite(Strength) || !FMath::IsFinite(Seconds))
	{
		return;
	}
	SetRequest(Source, Seconds > 0.0f ? Strength : 0.0f, Seconds);
}

// 출처를 약하게 참조해 능력이나 액터가 사라지면 해당 요청도 함께 끝나게 한다.
void ULMScreenEffectCameraModifier::SetRequest(UObject* Source, float Strength, float FadeSeconds)
{
	if (!CameraOwner || !FMath::IsFinite(Strength) || (Source && !IsValid(Source)))
	{
		return;
	}
	const TWeakObjectPtr<UObject> RequestSource(Source ? Source : this);
	if (Strength <= 0.0f)
	{
		Requests.Remove(RequestSource);
		if (Requests.IsEmpty())
			DisableModifier(true);
		return;
	}

	const double EndTime = FadeSeconds > 0.0f ? FPlatformTime::Seconds() + FadeSeconds : 0.0;
	Requests.Add(RequestSource, FLMScreenEffectRequest{FMath::Min(Strength, 1.0f), FadeSeconds, EndTime});
	EnableModifier();
}

// 이 모듈만 끄므로 다른 화면 효과는 계속 재생된다.
void ULMScreenEffectCameraModifier::StopEffect()
{
	Requests.Reset();
	DisableModifier(true);
}

// 만료된 요청을 지우고 장면의 원래 카메라 설정 위에 이 효과만 합성한다.
void ULMScreenEffectCameraModifier::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings)
{
	Super::ModifyPostProcess(DeltaTime, PostProcessBlendWeight, PostProcessSettings);
	const double Now = FPlatformTime::Seconds();
	float EffectWeight = 0.0f;
	for (auto RequestIt = Requests.CreateIterator(); RequestIt; ++RequestIt)
	{
		const FLMScreenEffectRequest& Request = RequestIt.Value();
		const float Weight = GetScreenEffectWeight(Request.Strength, Request.FadeSeconds, Request.EndTime - Now);
		if (!RequestIt.Key().IsValid() || Weight <= 0.0f)
		{
			RequestIt.RemoveCurrent();
			continue;
		}
		EffectWeight = FMath::Max(EffectWeight, Weight);
	}

	if (EffectWeight > 0.0f)
		CameraOwner->AddCachedPPBlend(EffectSettings, EffectWeight, VTBlendOrder_Override);
	else
		DisableModifier(true);
}
