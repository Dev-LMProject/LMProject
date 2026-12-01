#include "LMUI/LMUserHUDWidget.h"
// 화면 픽셀을 위젯 부모의 로컬 좌표로 바꾸는 함수가 선언되어 있다.
#include "Blueprint/SlateBlueprintLibrary.h"
// Canvas 안에서 표식의 위치를 바꾸는 UCanvasPanelSlot의 정의다.
#include "Components/CanvasPanelSlot.h"
// 부모 패널의 Geometry를 읽을 때 필요한 UPanelWidget의 정의다.
#include "Components/PanelWidget.h"
// 월드 위치를 화면 픽셀로 투영하는 PlayerController 함수를 사용한다.
#include "GameFramework/PlayerController.h"
// 대상 컴포넌트가 없을 때 사용할 표적점을 구한다.
#include "LMCamera/LMTargetQueryLibrary.h"
#include "LMComponent/LMTargetComponent.h"
#include "LMUI/LMInteractionHUDWidget.h"
#include "LMPlayer/LMPlayerState.h"
#include "LMCombat/LMCombatAttributeSet.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "LMGameplayTags/LMGameplayTags.h"

// BP의 기존 Construct가 끝난 뒤 표시값을 초기화한다.
void ULMUserHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	HideLorePickupNotice();
	if (APlayerController* OwnerController = GetOwningPlayer())
		OwnerController->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandleGaugePawnChanged);
	BindSpecialGauge();
	BindScanCooldown();
}

// 사라지는 HUD를 향한 콜백을 제거하고 기존 파괴 처리를 이어간다.
void ULMUserHUDWidget::NativeDestruct()
{
	// HUD가 사라진 뒤 이전 획득 안내 타이머가 호출되지 않도록 해제한다.
	if (UWorld* NoticeWorld = GetWorld())
		NoticeWorld->GetTimerManager().ClearTimer(LorePickupTimer);
	if (APlayerController* OwnerController = GetOwningPlayer())
		OwnerController->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandleGaugePawnChanged);
	UnbindSpecialGauge();
	UnbindScanCooldown();
	Super::NativeDestruct();
}

// 기존 PlayerState의 ASC에 연결하고 진행 중인 쿨타임도 즉시 표시한다.
void ULMUserHUDWidget::BindScanCooldown()
{
	const APlayerController* OwnerController = GetOwningPlayer();
	const ALMPlayerState* ScanPlayer = OwnerController ? OwnerController->GetPlayerState<ALMPlayerState>() : nullptr;
	UAbilitySystemComponent* PlayerASC = ScanPlayer ? ScanPlayer->GetAbilitySystemComponent() : nullptr;
	if (PlayerASC && ScanAbilitySystem.Get() == PlayerASC) return;

	// 플레이어 상태가 바뀌면 이전 쿨타임과 효과를 함께 정리한다.
	UnbindScanCooldown();
	ScanAbilitySystem = PlayerASC;
	if (PlayerASC)
		ScanCooldownHandle = PlayerASC->RegisterGameplayTagEvent(LMGameplayTags::Cooldown_Scan).AddUObject(this, &ThisClass::HandleScanCooldownChanged);
	RefreshScanButton();
}

// 스캔 HUD의 태그 구독과 타이머를 해제한다.
void ULMUserHUDWidget::UnbindScanCooldown()
{
	// 이전 ASC와 월드 타이머가 HUD를 다시 호출하지 않도록 해제한다.
	if (UAbilitySystemComponent* PlayerASC = ScanAbilitySystem.Get())
		PlayerASC->RegisterGameplayTagEvent(LMGameplayTags::Cooldown_Scan).Remove(ScanCooldownHandle);
	if (UWorld* ScanWorld = GetWorld())
		ScanWorld->GetTimerManager().ClearTimer(ScanRefreshTimer);
	ScanCooldownHandle.Reset();
	ScanAbilitySystem.Reset();
	ScanFlashEnd = 0.0;
	ScanRetryEnd = 0.0;
	bScanCoolingDown = false;
}

// 태그 변경 시 다음 주기까지 기다리지 않고 표시한다.
void ULMUserHUDWidget::HandleScanCooldownChanged(const FGameplayTag ChangedTag, int32 TagCount)
{
	RefreshScanButton();
}

// 쿨타임 중 재입력이 들어오면 추가로 어두워지는 시간을 갱신한다.
void ULMUserHUDWidget::ShowScanRetry()
{
	const UAbilitySystemComponent* PlayerASC = ScanAbilitySystem.Get();
	const UWorld* ScanWorld = GetWorld();
	if (!ScanWorld || !PlayerASC || !PlayerASC->HasMatchingGameplayTag(LMGameplayTags::Cooldown_Scan))
		return;

	// 스캔 입력은 기존 경로에서 처리하고 HUD의 밝기만 바꾼다.
	ScanRetryEnd = ScanWorld->GetTimeSeconds() + 0.1;
	RefreshScanButton();
}

// 스캔 효과의 실제 남은 시간을 진행률로 환산하고 UMG 표시를 갱신한다.
void ULMUserHUDWidget::RefreshScanButton()
{
	UWorld* ScanWorld = GetWorld();
	if (!ScanWorld) return;

	const UAbilitySystemComponent* PlayerASC = ScanAbilitySystem.Get();
	const bool bHasCooldown = PlayerASC && PlayerASC->HasMatchingGameplayTag(LMGameplayTags::Cooldown_Scan);
	const double Now = ScanWorld->GetTimeSeconds();
	float FillRatio = bHasCooldown ? 0.0f : 1.0f;

	// 여러 효과가 같은 태그를 부여하면 가장 늦게 끝나는 효과에 게이지를 맞춘다.
	if (bHasCooldown)
	{
		static const FGameplayEffectQuery ScanQuery = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(LMGameplayTags::Cooldown_Scan));
		float LongestRemaining = -1.0f;
		for (const TPair<float, float>& ScanTime : PlayerASC->GetActiveEffectsTimeRemainingAndDuration(ScanQuery))
		{
			if (ScanTime.Value <= 0.0f || ScanTime.Key <= LongestRemaining) continue;
			LongestRemaining = ScanTime.Key;
			FillRatio = FMath::Clamp(1.0f - ScanTime.Key / ScanTime.Value, 0.0f, 1.0f);
		}
		ScanFlashEnd = 0.0;
	}
	else if (bScanCoolingDown)
	{
		// 완료 효과가 쿨타임 중 재입력 효과보다 우선한다.
		ScanFlashEnd = Now + 0.1;
		ScanRetryEnd = 0.0;
	}
	bScanCoolingDown = bHasCooldown;
	const bool bShowReadyFlash = Now < ScanFlashEnd;
	const bool bShowRetryFlash = bHasCooldown && Now < ScanRetryEnd;

	// 진행 중에만 주기적으로 갱신하고 평상시에는 태그 변경을 기다린다.
	FTimerManager& ScanTimers = ScanWorld->GetTimerManager();
	if (bHasCooldown || bShowReadyFlash)
	{
		if (!ScanTimers.IsTimerActive(ScanRefreshTimer))
			ScanTimers.SetTimer(ScanRefreshTimer, this, &ThisClass::RefreshScanButton, 1.0f / 60.0f, true);
	}
	else
	{
		ScanTimers.ClearTimer(ScanRefreshTimer);
	}
	UpdateScanButton(FillRatio, bHasCooldown, bShowReadyFlash, bShowRetryFlash);
}

// 카드 제목은 기록 원본에서 받고 별도 창이나 일시정지 없이 안내한다.
void ULMUserHUDWidget::ShowLorePickupNotice(const FText& LoreTitle)
{
	if (!LorePickupText) return;
	LorePickupText->SetText(FText::Format(NSLOCTEXT("LMLore", "CardCollected", "기록 획득 · {0}\nI 키로 기록 확인"), LoreTitle));
	LorePickupText->SetVisibility(ESlateVisibility::HitTestInvisible);
	// 같은 핸들을 갱신하므로 연속 획득해도 이전 타이머가 새 안내를 숨기지 않는다.
	if (UWorld* NoticeWorld = GetWorld())
		NoticeWorld->GetTimerManager().SetTimer(LorePickupTimer, this, &ThisClass::HideLorePickupNotice, 3.0f, false);
}

// 안내 글자만 닫아 기존 상호작용 목록과 HUD는 그대로 둔다.
void ULMUserHUDWidget::HideLorePickupNotice()
{
	if (LorePickupText)
		LorePickupText->SetVisibility(ESlateVisibility::Collapsed);
}

// 한 HUD에 하나의 플레이어 상태 구독만 유지한다.
void ULMUserHUDWidget::BindSpecialGauge()
{
	UnbindSpecialGauge();
	const APlayerController* OwnerController = GetOwningPlayer();
	ALMPlayerState* SpecialPlayer = OwnerController ? OwnerController->GetPlayerState<ALMPlayerState>() : nullptr;
	GaugePlayerState = SpecialPlayer;
	if (SpecialPlayer)
		GaugeChangedHandle = SpecialPlayer->OnSpecialGaugeChanged.AddUObject(this, &ThisClass::RefreshSpecialGauge);
	RefreshSpecialGauge();
}

// 변경한 게이지 구독만 제거하여 기존 HUD 기능에 영향을 주지 않는다.
void ULMUserHUDWidget::UnbindSpecialGauge()
{
	if (ALMPlayerState* SpecialPlayer = GaugePlayerState.Get())
		SpecialPlayer->OnSpecialGaugeChanged.Remove(GaugeChangedHandle);
	GaugeChangedHandle.Reset();
	GaugePlayerState.Reset();
}

// 생성 순서와 캐릭터 재소유에서 새 수치가 즉시 보이도록 연결한다.
void ULMUserHUDWidget::HandleGaugePawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	BindSpecialGauge();
	BindScanCooldown();
}

// 게임 수치 판정은 PlayerState에 두고 UI에는 표시값만 전달한다.
void ULMUserHUDWidget::RefreshSpecialGauge()
{
	const ALMPlayerState* SpecialPlayer = GaugePlayerState.Get();
	const UAbilitySystemComponent* PlayerASC = SpecialPlayer ? SpecialPlayer->GetAbilitySystemComponent() : nullptr;
	const ULMCombatAttributeSet* Attributes = PlayerASC ? PlayerASC->GetSet<ULMCombatAttributeSet>() : nullptr;
	const float ChargeLimit = Attributes ? Attributes->GetMaxSpecialCharge() : 0.0f;
	const float ChargeRatio = Attributes && ChargeLimit > 0.0f ? FMath::Clamp(Attributes->GetSpecialCharge() / ChargeLimit, 0.0f, 1.0f) : 0.0f;
	UpdateSpecialGauge(SpecialPlayer && SpecialPlayer->ShouldShowSpecialGauge(), ChargeRatio, SpecialPlayer && SpecialPlayer->IsSpecialUnlocked(), SpecialPlayer && SpecialPlayer->HasFullSpecialCharge(), SpecialPlayer && SpecialPlayer->CanPrepareSpecialAttack());
}

// 기존 Controller가 상호작용 목록 위젯을 가져갈 수 있게 반환한다.
ULMInteractionHUDWidget* ULMUserHUDWidget::GetInteractionHUD() const
{
	return InteractionHUD.Get();
}

// 같은 Actor의 고정 여부가 달라진 경우도 기존 위치 갱신에서 함께 표시한다.
void ULMUserHUDWidget::UpdateFocusMarker(AActor* FocusTarget, bool bLocked)
{
	// Designer에 FocusMarker가 없으면 움직일 표식 자체가 없다.
	if (!FocusMarker) return;

	// 선택이 없어졌거나 대상이 파괴 중이면 이전 위치의 표식을 숨긴다.
	if (!IsValid(FocusTarget) || FocusTarget->IsActorBeingDestroyed())
	{
		FocusMarker->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// 이 UserHUD를 생성할 때 소유자로 지정한 PlayerController를 가져온다.
	APlayerController* Controller = GetOwningPlayer();

	// Parent는 표식을 직접 담고 있는 패널이다.
	// Slot은 그 패널 안에서 표식이 놓일 위치와 크기를 보관한다.
	UPanelWidget* Parent = FocusMarker->GetParent();
	UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(FocusMarker->Slot);

	// CanvasPanel의 직접 자식이 아니면 Canvas 위치를 설정할 수 없다.
	if (!Controller || !Parent || !CanvasSlot)
	{
		FocusMarker->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const FVector2D ParentSize = Parent->GetCachedGeometry().GetLocalSize();

	// 위젯을 막 생성한 첫 프레임에는 부모의 실제 화면 크기가 아직 없을 수 있다.
	// 이때 좌표를 계산하면 표식이 잘못된 위치에 나타날 수 있어 다음 갱신까지 숨긴다.
	if (ParentSize.X <= 0.0 || ParentSize.Y <= 0.0)
	{
		FocusMarker->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// 마커의 로컬 위치를 월드 좌표로 바꿔 화면 투영에 사용한다.
	const ULMTargetComponent* TargetComponent = FocusTarget->FindComponentByClass<ULMTargetComponent>();
	const FVector WorldPoint = IsValid(TargetComponent) && TargetComponent->IsRegistered()
		? TargetComponent->GetComponentTransform().TransformPosition(TargetComponent->MarkerLocalPosition)
		: ULMTargetQueryLibrary::GetFocusPoint(FocusTarget);
	FVector2D PixelPosition;

	// 월드의 표적점이 게임 뷰포트의 어느 픽셀에 보이는지 계산한다.
	// false이므로 플레이어 표시 영역의 시작 위치를 빼지 않은 뷰포트 기준 좌표를 받는다.
	if (!Controller->ProjectWorldLocationToScreen(WorldPoint, PixelPosition, false))
	{
		FocusMarker->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	FVector2D LocalPosition;

	// 화면 픽셀과 Canvas 좌표는 DPI·부모 위치·배율 때문에 숫자가 다를 수 있다.
	// 실제 부모 Geometry를 사용해 Canvas가 이해하는 좌표로 변환한다.
	// 마지막 false는 입력 좌표가 데스크톱 좌표가 아닌 게임 뷰포트 기준이기 때문이다.
	USlateBlueprintLibrary::ScreenToWidgetLocal(this, Parent->GetCachedGeometry(), PixelPosition, LocalPosition, false);

	if (LocalPosition.ContainsNaN())
	{
		FocusMarker->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// 아래 에디터 설정에서 앵커는 좌상단, Alignment는 중앙으로 맞춘다.
	// 그러면 이 위치에 표식의 중심이 놓인다.
	CanvasSlot->SetPosition(LocalPosition);

	// 새 Tick이나 위젯을 만들지 않고 기존 표식의 색으로 수동 고정을 구분한다.
	FocusMarker->SetColorAndOpacity(bLocked ? FLinearColor(1.0f, 0.25f, 0.1f, 1.0f) : FLinearColor::White);

	// 표식은 보이되 자신과 자식 위젯이 마우스 입력을 가로채지 않게 한다.
	FocusMarker->SetVisibility(ESlateVisibility::HitTestInvisible);
}
