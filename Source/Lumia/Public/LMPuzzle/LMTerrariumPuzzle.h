#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LMInterface/LMInteractable.h"
#include "UObject/SoftObjectPtr.h"
#include "LMTerrariumPuzzle.generated.h"

class UBoxComponent;
class USoundBase;
class ULMInteractionComponent;
class ALMDNAScanner;
class ALMTerrariumStory;

// 기존 BP 열거값을 유지하고 DNA 복원·전력 상태에 맞는 문구를 고른다.
UENUM(BlueprintType)
enum class ELMTerrariumPanel : uint8 { BrokenFilter, NoReturnPressure, Ready, Confirmed, Complete };

UCLASS()
class LUMIA_API ALMTerrariumPuzzle : public AActor, public ILMInteractable
{
	GENERATED_BODY()

public:
	// 기존 E 상호작용을 받을 콘솔 감지 영역을 만든다.
	ALMTerrariumPuzzle();

	// 이전 밸브 BP의 호출을 보존하되 폐기한 퍼즐 입력은 받지 않는다.
	UFUNCTION(BlueprintCallable, Category="Terrarium", meta=(DefaultToSelf="Valve"))
	bool TryTurnValve(AActor* Valve, bool& bTurned);

	// 감압판 BP가 실제로 밟힌 순간을 콘솔에 전달한다.
	UFUNCTION(BlueprintCallable, Category="Terrarium")
	void PressPlate(AActor* Plate);

	// DNA 샘플을 받은 뒤 콘솔에서 불빛 순서를 재생한다.
	virtual bool Interact_Implementation(AActor* Interactor) override;

protected:
	// 같은 방의 스캐너·스토리·감압판을 연결한다.
	virtual void BeginPlay() override;
	// 방을 떠날 때 이벤트와 불빛 타이머를 해제한다.
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// DNA 복원과 전력 상태의 문구를 콘솔 BP에 표시한다.
	UFUNCTION(BlueprintImplementableEvent, Category="Terrarium")
	void ShowPanel(ELMTerrariumPanel Panel);

	// 콘솔 BP가 지정한 판의 불빛을 켜거나 끈다.
	UFUNCTION(BlueprintImplementableEvent, Category="Terrarium")
	void SetPlateLight(AActor* Plate, bool bOn);

private:
	enum class EPlatePhase : uint8 { Ready, Showing, Input, Done };

	// 샘플을 수령한 뒤에만 감압판 콘솔을 활성화한다.
	void EnableConsole();

	// 타이머가 순서대로 한 판씩 점등하고 마지막 소등 뒤 입력을 연다.
	void PlayNextLight();

	UPROPERTY(EditInstanceOnly, Category="Terrarium")
	TObjectPtr<ALMDNAScanner> DNAScanner;

	UPROPERTY(EditInstanceOnly, Category="Terrarium")
	TObjectPtr<ALMTerrariumStory> Story;

	UPROPERTY(EditInstanceOnly, Category="Terrarium")
	TArray<TObjectPtr<AActor>> PlateOrder;

	UPROPERTY(EditDefaultsOnly, Category="Terrarium|Sound")
	TSoftObjectPtr<USoundBase> PlateSound;

	TArray<TObjectPtr<AActor>> PressedPlates;
	FTimerHandle LightTimer;
	EPlatePhase PlatePhase = EPlatePhase::Ready;
	int32 LightStep = 0;

	UPROPERTY(VisibleAnywhere, Category="Interaction")
	TObjectPtr<UBoxComponent> UseZone;

	UPROPERTY(VisibleAnywhere, Category="Interaction")
	TObjectPtr<ULMInteractionComponent> Interaction;

};
