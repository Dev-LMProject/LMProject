#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LMInterface/LMInteractable.h"
#include "UObject/SoftObjectPtr.h"
#include "LMTerrariumStory.generated.h"

class ALight;
class UBoxComponent;
class ULMLoreData;
class UAudioComponent;
class USoundBase;
class UTextRenderComponent;
class STextBlock;

UCLASS()
class LUMIA_API ALMTerrariumStory : public AActor
{
	GENERATED_BODY()
public:
	FSimpleMulticastDelegate OnSampleTaken;
	// 입장 감지와 설비의 현장음을 준비한다.
	ALMTerrariumStory();
	// DNA 샘플 수령 이후인지 반환하여 콘솔의 선행 조건을 공유한다.
	bool HasSample() const { return SampleStage != ESampleStage::Sealed; }
	// 복원된 DNA 캡슐을 검사대 배출구로 올린다.
	void PresentSample();
	// 유효한 지원 기체 인증을 콘솔 입력 시점에 보여 준다.
	void Certify();
	// 틀린 순서는 콘솔에서 다시 볼 수 있다고 안내한다.
	void RetryPlates();
	// 차광판 동작에 맞춰 관측 조명과 공개 안내를 시작한다.
	void StartReveal();
	// DNA 수령·배양을 처리하고 열람 가능한 기록은 기존 Lore로 넘긴다.
	UFUNCTION(BlueprintCallable, Category="Terrarium")
	ELMInteractionRequestHandling RequestArchiveAccess(AActor* Device);
protected:
	// 관측 조명을 끄고 봉인 시료의 전시 위치를 기억한다.
	virtual void BeginPlay() override;
	// 배양 중에만 진행도와 챔버 발광을 갱신한다.
	virtual void Tick(float DeltaSeconds) override;
	// 지도 전환 시 자막과 타이머를 해제한다.
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
	friend class FLMDNACultureFlowTest;
	// 처음 입장한 플레이어에게 관측과 보존의 차이를 알린다.
	UFUNCTION()
	void EnterRoom(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* Component, int32 BodyIndex, bool bSweep, const FHitResult& Hit);
	// 공개 후 정비 AI와 세 핵심 기록을 순차적으로 표시한다.
	void AdvanceReading();
	// 기존 Lore 창이 열린 뒤에만 해당 필수 기록을 확보한다.
	void OnRecordOpened(bool bIssueLog);
	// 월드 모니터 BP에 준비된 상태 화면을 선택한다.
	void SetArchivePage(int32 Page) const;
	// 한 번에 한 문장만 표시하고 플레이어 행동이 끝나면 공개 해설을 이어 간다.
	void ShowLine(const FText& Message, bool bGoal = false);
	// 문구만 지워 문장 전환이 전체 안내의 반복음을 끊지 않게 한다.
	void ClearLine();
	// 배양 진행도를 챔버 머티리얼과 표시기에 함께 반영한다.
	void UpdateCulture();
	UPROPERTY(VisibleAnywhere, Category="Presentation")
	TObjectPtr<UBoxComponent> Entrance;
	UPROPERTY(VisibleAnywhere, Category="Presentation")
	TObjectPtr<UAudioComponent> Pump;
	UPROPERTY(VisibleAnywhere, Category="Presentation")
	TObjectPtr<UAudioComponent> Water;
	UPROPERTY(VisibleAnywhere, Category="Presentation")
	TObjectPtr<UAudioComponent> GuideVoice;
	UPROPERTY(EditAnywhere, Category="Presentation")
	TSoftObjectPtr<USoundBase> GuideSound;
	UPROPERTY(VisibleAnywhere, Category="Presentation")
	TObjectPtr<UAudioComponent> CultureAudio;
	UPROPERTY(EditAnywhere, Category="Presentation")
	TSoftObjectPtr<USoundBase> CultureSound;
	UPROPERTY(EditInstanceOnly, Category="Presentation")
	TObjectPtr<AActor> Capsule;
	UPROPERTY(EditInstanceOnly, Category="Presentation")
	TObjectPtr<AActor> CultureSample;
	UPROPERTY(EditAnywhere, Category="Presentation", meta=(ClampMin="0.1", Units="s"))
	float CultureSeconds = 4.f;
	UPROPERTY(EditInstanceOnly, Category="Archive")
	TObjectPtr<AActor> IssueRecord;
	UPROPERTY(EditInstanceOnly, Category="Archive")
	TObjectPtr<AActor> CultureAccess;
	UPROPERTY(EditInstanceOnly, Category="Archive")
	TObjectPtr<AActor> ArchiveAccess;
	UPROPERTY(EditInstanceOnly, Category="Archive")
	TObjectPtr<AActor> SampleAccess;
	UPROPERTY(EditInstanceOnly, Category="Presentation")
	TArray<TObjectPtr<ALight>> ObservationLights;
	UPROPERTY(EditAnywhere, Category="Presentation")
	TObjectPtr<ULMLoreData> RevealReading;
	UPROPERTY(EditAnywhere, Category="Presentation", meta=(ClampMin="0.1", Units="s"))
	float ShutterSeconds = 3.f;
	FVector DisplayPosition;
	float CultureProgress = 0.f;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> CultureSignals;
	UPROPERTY(Transient)
	TObjectPtr<UTextRenderComponent> CultureReadout;
	TSharedPtr<SWidget> Captions;
	TSharedPtr<STextBlock> Speech;
	FTimerHandle ReadingTimer, SpeechTimer;
	int32 ReadingIndex = 0;
	bool bShowingReading = false;
	bool bEntered = false;
	bool bPresented = false;
	bool bRevealed = false;
	bool bPowerReady = false;
	enum class ESampleStage : uint8 { Sealed, Carried, Culturing, Stable };
	ESampleStage SampleStage = ESampleStage::Sealed;
	bool bMaintenance = false;
	bool bRecovery = false;
	bool bCultureRecord = false;
};
