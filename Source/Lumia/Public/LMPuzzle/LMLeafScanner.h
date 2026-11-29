#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LMInterface/LMInteractable.h"
#include "LMLeafScanner.generated.h"

class UBoxComponent;
class ULMInteractionComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
class ALMPlayerController;
class SWidget;

UCLASS()
class LUMIA_API ALMLeafScanner : public AActor, public ILMInteractable
{
	GENERATED_BODY()

public:
	FSimpleMulticastDelegate OnSpecimenVerified;

	// 검사대 전체가 기존 E를 받는다.
	ALMLeafScanner();

	// 정상 순환 뒤 기존 잎맥에 빛을 보내고 검사를 연다.
	void StartScan();

	// 모든 잎끝에 실제로 빛이 도달했는지 반환한다.
	bool IsSolved() const { return bSolved; }

	// 끊어진 가지를 마우스로 이을 수 있는 화면을 연다.
	virtual bool Interact_Implementation(AActor* Interactor) override;

protected:
	// BP에서 잎맥과 연결 부품을 찾는다.
	virtual void BeginPlay() override;

	// 검사대가 사라지면 자신이 연 화면과 입력 상태를 정리한다.
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	// 열린 가지 잇기 화면을 닫고 이전 입력을 돌려준다.
	void CloseView();

	// 드래그가 성공하면 실제 끊어진 가지를 복원하고 빛을 보낸다.
	void JoinBranch();

	// 연결된 실제 가지를 따라 끝까지 빛을 보낸다.
	void SendPulse();

	// 빛이 끝까지 흐른 뒤 계기와 상호작용을 갱신한다.
	void FinishPulse();

	UPROPERTY(VisibleAnywhere, Category="Scan")
	TObjectPtr<UBoxComponent> UseZone;

	UPROPERTY(VisibleAnywhere, Category="Scan")
	TObjectPtr<ULMInteractionComponent> Interaction;

	UPROPERTY(EditDefaultsOnly, Category="Scan", meta=(ClampMin="1"))
	float PulseSpeed = 110.f;

	TArray<UStaticMeshComponent*> Veins;
	TArray<UStaticMeshComponent*> Tips;
	TSharedPtr<SWidget> Screen;
	TWeakObjectPtr<ALMPlayerController> Viewer;
	USceneComponent* Inlet = nullptr;
	UStaticMeshComponent* Link = nullptr;
	UTextRenderComponent* Readout = nullptr;
	bool bPreviousCursor = false;
	int32 LitTips = 0;
	bool bReady = false;
	bool bSolved = false;
	FTimerHandle PulseTimer;
};
