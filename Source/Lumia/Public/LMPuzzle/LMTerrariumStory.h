#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LMInterface/LMInteractable.h"
#include "LMTerrariumStory.generated.h"

class ALight;
class UBoxComponent;
class ULMLoreData;
class UAudioComponent;
class STextBlock;

UCLASS()
class LUMIA_API ALMTerrariumStory : public AActor
{
	GENERATED_BODY()
public:
	// 입장 감지와 설비의 현장음을 준비한다.
	ALMTerrariumStory();
	// 순환을 복구한 정비 AI의 말을 표시한다.
	void RestoreCirculation();
	// 검사 표본과 같은 종의 봉인 캡슐을 시료함 위로 올린다.
	void PresentSample();
	// 유효한 지원 기체 인증을 콘솔 입력 시점에 보여 준다.
	void Certify();
	// 차광판 동작에 맞춰 관측 조명과 공개 안내를 시작한다.
	void StartReveal();
	// 기존 E의 사전 요청에서 시료·출구를 처리하고 열람 가능한 기록은 Lore로 넘긴다.
	UFUNCTION(BlueprintCallable, Category="Terrarium")
	ELMInteractionRequestHandling RequestArchiveAccess(AActor* Device);
protected:
	// 관측 조명을 끄고 봉인 시료의 전시 위치를 기억한다.
	virtual void BeginPlay() override;
	// 재배 중에만 새순을 원래 배치 크기까지 키운다.
	virtual void Tick(float DeltaSeconds) override;
	// 지도 전환 시 자막과 타이머를 해제한다.
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
	// 처음 입장한 플레이어에게 관측과 보존의 차이를 알린다.
	UFUNCTION()
	void EnterRoom(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* Component, int32 BodyIndex, bool bSweep, const FHitResult& Hit);
	// 공개 후 정비 AI와 세 핵심 기록을 순차적으로 표시한다.
	void AdvanceReading();
	// 기존 Lore 창이 열린 뒤에만 해당 필수 기록을 확보한다.
	void OnRecordOpened(bool bIssueLog);
	// 월드 모니터 BP에 준비된 상태 화면을 선택한다.
	void SetArchivePage(int32 Page) const;
	// 목표와 스토리 자막을 별도 줄에 표시한다.
	void ShowLine(const FText& Message, bool bGoal = false);
	// 이동 단말에서 확인할 남은 일과 완료 상태를 표시한다.
	FText ExitGoal() const;
	bool IsTravelReady() const;
	UPROPERTY(VisibleAnywhere, Category="Presentation")
	TObjectPtr<UBoxComponent> Entrance;
	UPROPERTY(VisibleAnywhere, Category="Presentation")
	TObjectPtr<UAudioComponent> Pump;
	UPROPERTY(VisibleAnywhere, Category="Presentation")
	TObjectPtr<UAudioComponent> Water;
	UPROPERTY(EditInstanceOnly, Category="Presentation")
	TObjectPtr<AActor> Capsule;
	UPROPERTY(EditInstanceOnly, Category="Presentation")
	TObjectPtr<AActor> PlantedSprout;
	UPROPERTY(EditInstanceOnly, Category="Presentation")
	TObjectPtr<ALight> GrowLight;
	UPROPERTY(EditAnywhere, Category="Presentation", meta=(ClampMin="0.1", Units="s"))
	float GrowthSeconds = 4.f;
	UPROPERTY(EditInstanceOnly, Category="Archive")
	TObjectPtr<AActor> IssueRecord;
	UPROPERTY(EditInstanceOnly, Category="Archive")
	TObjectPtr<AActor> PlantingAccess;
	UPROPERTY(EditInstanceOnly, Category="Archive")
	TObjectPtr<AActor> ArchiveAccess;
	UPROPERTY(EditInstanceOnly, Category="Archive")
	TObjectPtr<AActor> SampleAccess;
	UPROPERTY(EditInstanceOnly, Category="Archive")
	TObjectPtr<AActor> ExitAccess;
	// 기록을 읽은 뒤 이동 단말의 E로 열 목적지다.
	UPROPERTY(EditInstanceOnly, Category="Travel")
	TSoftObjectPtr<UWorld> NextMap;
	UPROPERTY(EditInstanceOnly, Category="Presentation")
	TArray<TObjectPtr<ALight>> ObservationLights;
	UPROPERTY(EditAnywhere, Category="Presentation")
	TObjectPtr<ULMLoreData> RevealReading;
	UPROPERTY(EditAnywhere, Category="Presentation", meta=(ClampMin="0.1", Units="s"))
	float ShutterSeconds = 3.f;
	FVector DisplayPosition;
	FVector GrownScale;
	float GrowthProgress = 0.f;
	TSharedPtr<SWidget> Captions;
	TSharedPtr<STextBlock> Speech;
	TSharedPtr<STextBlock> Goal;
	FTimerHandle ReadingTimer, SpeechTimer, GoalTimer;
	int32 ReadingIndex = 0;
	bool bEntered = false;
	bool bPresented = false;
	bool bRevealed = false;
	enum class ESampleStage : uint8 { Sealed, Carried, Growing, Grown };
	ESampleStage SampleStage = ESampleStage::Sealed;
	bool bMaintenance = false;
	bool bRecovery = false;
	bool bGrowthRecord = false;
};
