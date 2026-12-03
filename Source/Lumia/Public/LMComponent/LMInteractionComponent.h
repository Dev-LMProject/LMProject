// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Components/ActorComponent.h"
#include "LMInterface/LMInteractable.h"
#include "LMInteractionComponent.generated.h"
class UPrimitiveComponent;
class ULMInteractorComponent;
class ULMLoreData;
class ALMPlayerController;
struct FHitResult;

struct FGameplayTag;

DECLARE_MULTICAST_DELEGATE(FLMInteractionTagsChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLMOnLoreReadClosed);

UENUM(BlueprintType)
enum class EInteractionFailure:uint8 {

	Succsess=0,
	NotHasAllRequireTags,
	CantAccessActor,
	IsBusy,
	ExecutionFailed,
	InvalidActionTags,
	NotHasInterface
};

USTRUCT(BlueprintType)
struct FLMInteractionResult
{
	GENERATED_BODY()
	//인터렉션 가능 여부
	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	bool bCanInteraction=false;
	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	EInteractionFailure Failure=EInteractionFailure::Succsess;
	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	FGameplayTagContainer HasTags;
	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	FGuid InteractionId; 
};
UCLASS(ClassGroup=(Interaction), meta=(BlueprintSpawnableComponent))
class LUMIA_API ULMInteractionComponent : public UActorComponent, public ILMInteractable
{
    GENERATED_BODY()

public:
    // Tick을 비활성화하고 상호작용 식별자와 진행 상태를 초기화한다.
    ULMInteractionComponent();

    // 숨겨진 후보도 태그가 맞게 바뀌면 HUD가 다시 표시할 수 있게 알린다.
    FLMInteractionTagsChanged InteractionTagsChanged;
    // 기존 기록 UI가 실제로 열렸을 때만 기록 획득 장치에 알린다.
    FSimpleMulticastDelegate OnLoreOpened;

    // 이 장치에서 연 기록을 플레이어가 닫고 조작권을 돌려받으면 알린다.
    UPROPERTY(BlueprintAssignable, Category = "Interaction|Lore")
    FLMOnLoreReadClosed OnLoreReadClosed;

    // 요청 태그가 비어 있지 않고 대상의 태그에 모두 포함되는지 반환한다.
    bool MatchesInteractionTags(const FGameplayTagContainer& ActionTags) const;

    // 근접 UI에서 숨기고 상호작용 키로 직접 조작하는 장치인지 반환한다.
    bool IsPromptHidden() const;

    // 대상이 가진 상호작용 태그의 복사본을 반환한다.
    UFUNCTION(BlueprintGetter, Category="Interaction|GameplayTags")
    FGameplayTagContainer GetInteractionTags() const { return HasTagContainer; }

    // 대상의 태그를 변경하고 태그 변경 델리게이트를 발행한다.
    UFUNCTION(BlueprintSetter, Category="Interaction|GameplayTags")
    void SetInteractionTags(FGameplayTagContainer InTags);

    // 요청자·태그·인터페이스·진행 상태를 검사하고 Interact를 실행한다.
    UFUNCTION(BlueprintCallable, Category="Interaction")
	FLMInteractionResult RequestInteraction(AActor* RequestActor, UPARAM(ref) FGameplayTagContainer& ActionTags);

    // 상호작용 식별자를 반환한다.
    FORCEINLINE FGuid GetId() const { return InteractionId; }
    // 상호작용 진행 여부를 반환한다.
	bool GetIsBusy() const;

    // 상호작용 진행 상태를 설정한다.
    UFUNCTION(BlueprintCallable, Category="Interaction")
    FORCEINLINE void SetIsBusy(const bool bUsedCond) { bIsBusy = bUsedCond; }

    // BP 감지 콜리전을 연결하고 충돌 설정·겹침 이벤트·현재 감지를 갱신한다.
    UFUNCTION(BlueprintCallable, Category="Interaction")
    void SetDetectionCollision(UPrimitiveComponent* InCollision);
	
	// 스캔 시 이 대상의 강조 색상을 고르는 번호이며, 0이면 LMScanComponent의 기본 스캔 번호를 사용한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Scan", meta = (ClampMin = "0", ClampMax = "255"))
	int32 ScanColorId = 0;

	// 같은 장치의 단서로 함께 강조할 레벨 액터. 하위 액터까지 탐색하지 않는다.
	UPROPERTY(EditInstanceOnly, Category = "Interaction|Scan")
	TObjectPtr<AActor> ScanClueActor;
	
	// 플레이어가 가까이 갔을 때 상호작용 목록에 표시할 이름이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction|UI")
	FText InteractionName;

	// 지정하면 기존 상호작용 요청으로 이 로어의 대화 창을 연다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction|Lore")
	TObjectPtr<ULMLoreData> LoreData = nullptr;

    // 연결된 유효한 감지 콜리전을 반환한다.
    UPrimitiveComponent* GetDetectionCollision() const;

    // 현재 겹친 플레이어를 확인하고 대상 액터의 등록·해제를 갱신한다.
    void RefreshDetectedInteractor();

protected:
    UPROPERTY(EditAnywhere, BlueprintGetter=GetInteractionTags, BlueprintSetter=SetInteractionTags,
        Category="Interaction|GameplayTags")
    FGameplayTagContainer HasTagContainer;
	// 요청 문맥과 현재 조건을 검사한다. 내부 재검사는 자기 전달 가드만 제외한다.
	FLMInteractionResult EvaluateInteraction(AActor* RequestActor, const FGameplayTagContainer& ActionTags, bool bIgnoreDispatchGuard = false);
    // 종료 상태를 초기화하고 연결된 감지 콜리전을 설정한다.
    virtual void BeginPlay() override;
    // 종료 상태를 설정하고 감지 이벤트와 대상 등록을 정리한다.
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    // 겹침 이벤트를 해제하고 기록된 플레이어의 대상 목록에서 자신을 제거한다.
    void ClearDetection();

    FGuid InteractionId;
    bool bIsBusy = false;
    bool bIsEndingPlay = false;
	bool bIsDispatchingRequest = false;
	
    UPROPERTY(Transient)
    TObjectPtr<UPrimitiveComponent> DetectionCollision;

    // 싱글 플레이 대상이므로 현재 감지한 플레이어 하나만 기록한다.
    TWeakObjectPtr<ULMInteractorComponent> DetectedInteractor;

	// 대상이 종료될 때 자신이 연 로어 창만 닫도록 컨트롤러를 기억한다.
	TWeakObjectPtr<ALMPlayerController> LoreController;

    // 감지 콜리전의 겹침이 시작되면 플레이어 감지를 갱신한다.
    UFUNCTION()
    void OnDetectionBeginOverlap(
        UPrimitiveComponent* OverlappedComponent,
        AActor* OtherActor,
        UPrimitiveComponent* OtherComp,
        int32 OtherBodyIndex,
        bool bFromSweep,
        const FHitResult& SweepResult);

    // 감지 콜리전의 겹침이 끝나면 남은 겹침을 기준으로 감지를 갱신한다.
    UFUNCTION()
    void OnDetectionEndOverlap(
        UPrimitiveComponent* OverlappedComponent,
        AActor* OtherActor,
        UPrimitiveComponent* OtherComp,
        int32 OtherBodyIndex);
};
