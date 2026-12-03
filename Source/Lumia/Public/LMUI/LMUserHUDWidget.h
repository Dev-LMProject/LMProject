#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LMUserHUDWidget.generated.h"

class AActor;
class ULMInteractionHUDWidget;
class ALMPlayerState;
class APawn;
class UTextBlock;
class UAbilitySystemComponent;
struct FGameplayTag;

// 기존 상호작용 목록을 유지하면서 선택 대상의 화면 표식도 표시한다.
UCLASS(Abstract, Blueprintable)
class LUMIA_API ULMUserHUDWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // Designer에서 InteractionHUD라는 이름으로 배치한 기존 자식 위젯을 반환한다.
    ULMInteractionHUDWidget* GetInteractionHUD() const;

    // 기존 HUD의 안내 글자를 재사용하고 마지막 획득부터 표시 시간을 다시 센다.
    void ShowLorePickupNotice(const FText& LoreTitle);

    // 표적점의 화면 위치와 고정 색상을 갱신하며 대상이 없으면 표식을 숨긴다.
    void UpdateFocusMarker(AActor* FocusTarget, bool bLocked = false);

    // 현재 스냅샷을 표시하며 새 외형 위젯을 연결한 직후에도 사용할 수 있다.
    UFUNCTION(BlueprintCallable, Category = "LM|Special")
    void RefreshSpecialGauge();

    // 쿨타임 중 들어온 스캔 입력을 HUD에 표시한다.
    void ShowScanRetry();

protected:
    // 기존 HUD 생성이 끝나면 게이지 변경 및 플레이어 소유 알림을 연결한다.
    virtual void NativeConstruct() override;

    // HUD 재생성 때 같은 알림이 중복 등록되지 않도록 정리한다.
    virtual void NativeDestruct() override;

    // BP는 표시 허용 이후 위젯을 만들고 외형 인터페이스로 네 표시값을 전달한다.
    UFUNCTION(BlueprintImplementableEvent, Category = "LM|Special")
    void UpdateSpecialGauge(bool bShowGauge, float ChargeRatio, bool bUnlocked, bool bFull, bool bCanPrepare);

    // 게이지 진행률과 현재 밝기 효과를 스캔 위젯에 전달한다.
    UFUNCTION(BlueprintImplementableEvent, Category = "LM|Scan")
    void UpdateScanButton(float FillRatio, bool bCoolingDown, bool bShowReadyFlash, bool bShowRetryFlash);

private:
    // 현재 플레이어의 스캔 쿨타임 변경 알림을 연결한다.
    void BindScanCooldown();

    // HUD가 사라지거나 플레이어 연결이 바뀌면 알림과 타이머를 해제한다.
    void UnbindScanCooldown();

    // 스캔 태그가 추가되거나 사라지면 표시와 갱신 타이머를 조정한다.
    void HandleScanCooldownChanged(const FGameplayTag ChangedTag, int32 TagCount);

    // 실제 쿨타임과 짧은 밝기 효과를 읽어 현재 표시값을 보낸다.
    void RefreshScanButton();

    TWeakObjectPtr<UAbilitySystemComponent> ScanAbilitySystem;
    FDelegateHandle ScanCooldownHandle;
    FTimerHandle ScanRefreshTimer;
    double ScanFlashEnd = 0.0;
    double ScanRetryEnd = 0.0;
    bool bScanCoolingDown = false;

    // 획득 안내만 숨겨 기존 HUD와 게임 입력을 유지한다.
    void HideLorePickupNotice();

    // 디자이너는 기존 HUD에서 이 TextBlock의 위치·글꼴·색을 편집한다.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> LorePickupText;

    FTimerHandle LorePickupTimer;

    // 현재 플레이어 상태로 구독을 바꾸고 첫 표시값을 즉시 전달한다.
    void BindSpecialGauge();

    // 이전 플레이어 상태의 구독만 제거한다.
    void UnbindSpecialGauge();

    // 소유 캐릭터가 준비된 경우에도 초기 표시 연결을 놓치지 않는다.
    UFUNCTION()
    void HandleGaugePawnChanged(APawn* OldPawn, APawn* NewPawn);

    TWeakObjectPtr<ALMPlayerState> GaugePlayerState;
    FDelegateHandle GaugeChangedHandle;

    // 기존 상호작용 HUD 연결이므로 이름과 타입을 유지한다.
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<ULMInteractionHUDWidget> InteractionHUD;

    // Designer에서 이름이 FocusMarker인 자식 UserWidget이 이 변수에 연결된다.
    // Optional이므로 아직 표식을 배치하지 않은 기존 HUD도 사용할 수 있다.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UUserWidget> FocusMarker;
};
