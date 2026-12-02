#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LMInterface/LMInteractable.h"
#include "UObject/SoftObjectPtr.h"
#include "LMDNAScanner.generated.h"

class UBoxComponent;
class ULMInteractionComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
class ALMPlayerController;
class ALMPlayerCameraManager;
class ULevelSequence;
class ULevelSequencePlayer;
class SWidget;
class USoundBase;
struct FLMDNALinkState;

UCLASS()
class LUMIA_API ALMDNAScanner : public AActor, public ILMInteractable
{
	GENERATED_BODY()

public:
	FSimpleMulticastDelegate OnSpecimenVerified;

	// 검사대 전체가 기존 E를 받는다.
	ALMDNAScanner();

	// 준비된 DNA 경로에 신호를 보내고 복원 입력을 연다.
	void StartScan();

	// 모든 DNA 확인 지점에 신호가 도달했는지 반환한다.
	bool IsSolved() const { return bSolved; }

	// DNA 서열 네 쌍을 연결하는 복원 화면을 연다.
	virtual bool Interact_Implementation(AActor* Interactor) override;
	// 복원 후 같은 검사대의 E 입력을 샘플 수령으로 넘긴다.
	virtual ELMInteractionRequestHandling HandleInteractionRequest_Implementation(AActor* RequestActor) override;

protected:
	// BP에서 DNA 경로를 찾고 밸브 없이 검사대를 준비한다.
	virtual void BeginPlay() override;

	// 검사대가 사라지면 자신이 연 화면과 입력 상태를 정리한다.
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	// 일시정지된 퍼즐에서도 연결 성공음을 재생한다.
	void PlayLinkSound();

	// DNA 복원 화면을 닫고 이전 입력을 돌려준다.
	void CloseView();

	// 네 쌍을 모두 복원했을 때 월드 신호와 샘플 배출로 이어 준다.
	void FinishLinks();

	// 시퀀스 종료·중단 시 이 검사대가 잠근 플레이 조작을 돌려준다.
	UFUNCTION()
	void OnRestoreEnded(ULevelSequence* EndedScene, bool bFinished);

	// 연결된 실제 DNA 경로를 따라 신호를 보낸다.
	void SendPulse();

	// 빛이 끝까지 흐른 뒤 계기와 상호작용을 갱신한다.
	void FinishPulse();

	UPROPERTY(VisibleAnywhere, Category="Scan")
	TObjectPtr<UBoxComponent> UseZone;

	UPROPERTY(VisibleAnywhere, Category="Scan")
	TObjectPtr<ULMInteractionComponent> Interaction;

	UPROPERTY(EditDefaultsOnly, Category="Scan", meta=(ClampMin="1"))
	float PulseSpeed = 110.f;

	// 세 글자 서열 네 개는 서로 달라야 하며 A/T/C/G만 사용한다.
	UPROPERTY(EditDefaultsOnly, EditFixedSize, Category="DNA Puzzle", meta=(DisplayName="DNA Sequences"))
	TArray<FString> PairCodes = {TEXT("ATG"), TEXT("CCA"), TEXT("GTC"), TEXT("TAC")};

	// 맵 사전 로딩 목록에서 준비한 연결 성공음이다.
	UPROPERTY(EditDefaultsOnly, Category="DNA Puzzle")
	TSoftObjectPtr<USoundBase> LinkSound;

	UPROPERTY(EditDefaultsOnly, Category="DNA Puzzle")
	TSoftObjectPtr<ULevelSequence> RestoreScene;

	TWeakObjectPtr<ALMPlayerCameraManager> SceneCamera;
	TWeakObjectPtr<ULevelSequencePlayer> ScenePlayer;

	TSharedPtr<FLMDNALinkState> LinkState;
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
