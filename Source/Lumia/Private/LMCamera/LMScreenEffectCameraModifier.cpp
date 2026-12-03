#include "LMCamera/LMScreenEffectCameraModifier.h"

#include "Camera/PlayerCameraManager.h"
#include "HAL/PlatformTime.h"

namespace
{
	// 등장 시간을 선택한 효과만 현재 강도에서 부드럽게 올라갔다가 사라진다.
	constexpr float GetScreenEffectWeight(float Strength, float FadeSeconds, double SecondsLeft, float RiseSeconds = 0.0f, float StartStrength = 0.0f)
	{
		if (FadeSeconds <= 0.0f) return Strength;
		if (RiseSeconds > 0.0f && SecondsLeft > FadeSeconds)
		{
			const float RiseAlpha = static_cast<float>(FMath::Clamp(1.0 - (SecondsLeft - FadeSeconds) / RiseSeconds, 0.0, 1.0));
			return StartStrength + (Strength - StartStrength) * RiseAlpha * RiseAlpha * (3.0f - 2.0f * RiseAlpha);
		}
		const float FallAlpha = static_cast<float>(FMath::Clamp(SecondsLeft / FadeSeconds, 0.0, 1.0));
		return Strength * (RiseSeconds > 0.0f ? FallAlpha * FallAlpha * (3.0f - 2.0f * FallAlpha) : FallAlpha);
	}

	// 기존 즉시 재생·유지와 새 등장·재피격의 강도 연결을 함께 보호한다.
	static_assert(GetScreenEffectWeight(1.0f, 1.0f, 1.0) == 1.0f);
	static_assert(GetScreenEffectWeight(1.0f, 1.0f, 0.5) == 0.5f);
	static_assert(GetScreenEffectWeight(0.5f, 0.0f, -10.0) == 0.5f);
	static_assert(GetScreenEffectWeight(1.0f, 1.0f, 1.5, 0.5f) == 0.0f);
	static_assert(GetScreenEffectWeight(1.0f, 1.0f, 1.25, 0.5f) == 0.5f);
	static_assert(GetScreenEffectWeight(1.0f, 1.0f, 1.0, 0.5f) == 1.0f);
	static_assert(GetScreenEffectWeight(1.0f, 1.0f, 0.5, 0.5f) == 0.5f);
	static_assert(GetScreenEffectWeight(1.0f, 1.0f, -0.1, 0.5f) == 0.0f);
	static_assert(GetScreenEffectWeight(1.0f, 1.0f, 1.5, 0.5f, 0.25f) == 0.25f);
	static_assert(GetScreenEffectWeight(1.0f, 1.0f, 1.25, 0.5f, 0.25f) == 0.625f);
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

	const double Now = FPlatformTime::Seconds();
	const float RiseSeconds = FadeSeconds > 0.0f && FMath::IsFinite(FadeInSeconds) ? FMath::Clamp(FadeInSeconds, 0.0f, 1.0f) : 0.0f;
	float StartStrength = 0.0f;
	// 연속 피격도 0부터 다시 시작하지 않아 화면이 순간적으로 깜빡이지 않는다.
	if (RiseSeconds > 0.0f)
		if (const FLMScreenEffectRequest* PreviousRequest = Requests.Find(RequestSource))
			StartStrength = GetScreenEffectWeight(PreviousRequest->Strength, PreviousRequest->FadeSeconds, PreviousRequest->EndTime - Now, PreviousRequest->RiseSeconds, PreviousRequest->StartStrength);
	const double EndTime = FadeSeconds > 0.0f ? Now + FadeSeconds + RiseSeconds : 0.0;
	Requests.Add(RequestSource, FLMScreenEffectRequest{FMath::Min(Strength, 1.0f), FadeSeconds, RiseSeconds, StartStrength, EndTime});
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
		// 등장 첫 프레임의 강도 0은 만료가 아니므로 시간과 출처로 수명을 판단한다.
		if (!RequestIt.Key().IsValid() || (Request.FadeSeconds > 0.0f && Request.EndTime <= Now))
		{
			RequestIt.RemoveCurrent();
			continue;
		}
		const float Weight = GetScreenEffectWeight(Request.Strength, Request.FadeSeconds, Request.EndTime - Now, Request.RiseSeconds, Request.StartStrength);
		EffectWeight = FMath::Max(EffectWeight, Weight);
	}

	if (EffectWeight > 0.0f)
		CameraOwner->AddCachedPPBlend(EffectSettings, EffectWeight, VTBlendOrder_Override);
	else if (Requests.IsEmpty())
		DisableModifier(true);
}
