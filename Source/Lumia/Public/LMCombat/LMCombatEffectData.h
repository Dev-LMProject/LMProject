#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "LMCombatEffectData.generated.h"

class UNiagaraSystem;
class UCameraShakeBase;
class ULMAttackData;
class USoundBase;
class USoundAttenuation;

// 같은 공용 DA에서 고를 사망 효과 종류이며 엘리트는 미들 설정을 상속한다.
UENUM(BlueprintType)
enum class ELMDeathEffect : uint8
{
	None,
	Small,
	Middle
};

// 전투 시작 시 함께 준비할 공용 연출만 묶으며 개체별 전투 상태를 보관하지 않는다.
UCLASS(BlueprintType)
class LUMIA_API ULMCombatEffectData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// 애셋 이름과 고정 타입으로 스캔·쿠킹·비동기 로드에 같은 ID를 사용한다.
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Effects", meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<UNiagaraSystem> MonsterStrike;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Effects", meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<UNiagaraSystem> NormalHit;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Effects", meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<UNiagaraSystem> CriticalHit;

	// 소프트 참조로 유지해 현재 Combat 번들과 향후 구간 프리로드가 같은 효과를 준비한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Death", meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<UNiagaraSystem> SmallDeath;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Death", meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<UNiagaraSystem> MiddleDeath;

	// 사망·발걸음·공격음을 같은 Combat 번들에서 준비하며 엘리트는 미들 소리를 공유한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Monster Sounds|Death", meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<USoundBase> SmallDeathSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Monster Sounds|Death", meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<USoundBase> MiddleDeathSound;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Monster Sounds|Death", meta = (ClampMin = "0.0", ClampMax = "2.2"))
	float MonsterDeathVolume = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Monster Sounds|Step", meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<USoundBase> SmallStepA;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Monster Sounds|Step", meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<USoundBase> SmallStepB;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Monster Sounds|Step", meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<USoundBase> MiddleStep;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Monster Sounds|Step", meta = (ClampMin = "0.0", ClampMax = "2.2"))
	float MonsterStepVolume = 0.7f;

	// 기존 물기·왼주먹·오른주먹 공격 DA를 키로 사용해 애니메이션 이름에 의존하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Monster Sounds|Attack", meta = (AssetBundles = "Combat"))
	TMap<TObjectPtr<ULMAttackData>, TSoftObjectPtr<USoundBase>> MonsterAttackSounds;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Monster Sounds|Attack", meta = (ClampMin = "0.0", ClampMax = "2.2"))
	float MonsterAttackVolume = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Monster Sounds", meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<USoundAttenuation> MonsterSoundAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Effects", meta = (AssetBundles = "Combat"))
	TSoftClassPtr<UCameraShakeBase> CriticalShake;

	// 실제 피해가 난 일반 공격에 사용할 좌우 셰이크다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Effects", meta = (AssetBundles = "Combat"))
	TSoftClassPtr<UCameraShakeBase> NormalShake;

	// 실제 패링 성공에만 사용하는 소리와 대각선 진동을 시작 전에 준비한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Parry", meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<USoundBase> ParrySound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Parry", meta = (AssetBundles = "Combat"))
	TSoftClassPtr<UCameraShakeBase> ParryShake;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Parry", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float ParrySoundVolume = 0.8f;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Parry", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float ParryStopRate = 0.03f;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Parry", meta = (ClampMin = "0.0", ClampMax = "0.15", Units = "s"))
	float ParryStopSeconds = 0.05f;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Parry", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float ParrySlowRate = 0.35f;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Parry", meta = (ClampMin = "0.0", ClampMax = "1.0", Units = "s"))
	float ParrySlowSeconds = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Parry", meta = (ClampMin = "0.0", ClampMax = "12.0", Units = "deg"))
	float ParryZoom = 5.0f;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Parry", meta = (ClampMin = "0.05", ClampMax = "0.6", Units = "s"))
	float ParryCameraSeconds = 0.30f;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Parry", meta = (ClampMin = "0.0", ClampMax = "12.0", Units = "deg"))
	float ParryAimAngle = 6.0f;

	// 여기에 지정한 공격 데이터만 일반 셰이크를 사용하며 치명타는 기존 공통 규칙을 따른다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LM|Effects", meta = (AssetBundles = "Combat"))
	TArray<TSoftObjectPtr<ULMAttackData>> NormalShakeAttacks;

	// 프로젝트 원본 효과의 크기와 색을 재생할 때마다 다시 설정한다.
	UPROPERTY(EditDefaultsOnly, Category = "LM|Effects", meta = (ClampMin = "0.01", ClampMax = "5.0"))
	float NormalHitScale = 0.45f;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Effects", meta = (ClampMin = "0.01", ClampMax = "5.0"))
	float CriticalHitScale = 0.7f;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Effects", meta = (ClampMin = "0.01", ClampMax = "5.0"))
	float MonsterStrikeScale = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "LM|Effects")
	FLinearColor HitColor = FLinearColor(1.0f, 0.65f, 0.2f, 1.0f);

	UPROPERTY(EditDefaultsOnly, Category = "LM|Effects")
	FLinearColor StrikeColor = FLinearColor(1.0f, 0.3f, 0.05f, 1.0f);
};
