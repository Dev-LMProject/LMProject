#include "LMPuzzle/LMDNAScanner.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "LMComponent/LMInteractionComponent.h"
#include "LMGameplayTags/LMGameplayTags.h"
#include "TimerManager.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "LMCamera/LMPlayerCameraManager.h"
#include "LevelSequence.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"
#include "LMPlayer/LMPlayerController.h"
#include "LMPuzzle/LMDNALinkView.h"
#include "LMPuzzle/LMTerrariumStory.h"
#include "LMQTE/LMQTEComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"

// 검사대의 어느 쪽에서든 같은 E 상호작용을 제공한다.
ALMDNAScanner::ALMDNAScanner()
{
	LinkSound = FSoftObjectPath(TEXT("/Game/Sounds/LMUI/A_LM_DNALink.A_LM_DNALink"));
	RestoreScene = FSoftObjectPath(TEXT("/Game/_Sequence/LS_LM_DNARestore.LS_LM_DNARestore"));
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Stand")));
	UseZone = CreateDefaultSubobject<UBoxComponent>(TEXT("UseZone"));
	UseZone->SetupAttachment(RootComponent);
	UseZone->SetRelativeLocation(FVector(110, 0, 90));
	UseZone->SetBoxExtent(FVector(105, 195, 115));
	Interaction = CreateDefaultSubobject<ULMInteractionComponent>(TEXT("Interaction"));
	Interaction->InteractionName = NSLOCTEXT("LMTerrarium", "OpenDNAView", "DNA 복원 검사대");
}

// BP에서 표시한 채널과 단자를 각 검사대 내부에서 한 번만 수집한다.
void ALMDNAScanner::BeginPlay()
{
	Super::BeginPlay();
	LinkState = MakeShared<FLMDNALinkState>();
	if (!LinkState->Initialize(PairCodes))
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: DNA Sequences must contain four unique three-letter A/T/C/G codes."), *GetPathName());
		return;
	}
	Interaction->SetDetectionCollision(UseZone);
	Interaction->SetInteractionTags({});
	TArray<UStaticMeshComponent*> Meshes;
	GetComponents(Meshes);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (Mesh->ComponentHasTag(TEXT("Vein"))) Veins.Add(Mesh);
		if (Mesh->ComponentHasTag(TEXT("Tip"))) Tips.Add(Mesh);
	}
	Inlet = FindComponentByTag<USceneComponent>(TEXT("Inlet"));
	Link = FindComponentByTag<UStaticMeshComponent>(TEXT("JoinedBranch"));
	Readout = FindComponentByTag<UTextRenderComponent>(TEXT("Readout"));
	if (Link) Link->SetVisibility(false);
	StartScan();
}

// 부품이 준비된 검사대는 다른 설비의 시작 순서에 의존하지 않는다.
void ALMDNAScanner::StartScan()
{
	if (bReady) return;
	if (!Link || !Inlet || !Readout || Tips.Num() != 3 || Veins.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: missing DNA link, channels or terminals."), *GetPathName());
		return;
	}
	bReady = true;
	Interaction->SetInteractionTags(FGameplayTagContainer(LMGameplayTags::Interaction_Actor_ActiveTarget));
	SendPulse();
}

// 복원 입력과 샘플 수령이 같은 감지 영역에서 중복되지 않게 구분한다.
ELMInteractionRequestHandling ALMDNAScanner::HandleInteractionRequest_Implementation(AActor* RequestActor)
{
	if (!bSolved) return ELMInteractionRequestHandling::PassThrough;
	const APawn* Body = Cast<APawn>(RequestActor);
	ALMTerrariumStory* RoomStory = Cast<ALMTerrariumStory>(GetOwner());
	if (!Body || !Body->IsPlayerControlled() || !IsValid(RoomStory))
	{
		return ELMInteractionRequestHandling::Rejected;
	}
	return RoomStory->RequestArchiveAccess(this);
}

// 기존 E로 내 캐릭터의 검사 화면 하나만 열고, 화면에서만 마우스를 받는다.
bool ALMDNAScanner::Interact_Implementation(AActor* Interactor)
{
	const APawn* Body = Cast<APawn>(Interactor);
	ALMPlayerController* Player = Body ? Cast<ALMPlayerController>(Body->GetController()) : nullptr;
	if (!bReady || bSolved || Screen || !Link || Link->IsVisible() || !Player || !Player->CanStartQTE()) return false;
	if (Player->GetQTEComponent() && Player->GetQTEComponent()->HasActiveQTE()) return false;
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (!Viewport || !Player->SetPause(true)) return false;
	Viewer = Player;
	bPreviousCursor = Player->bShowMouseCursor;
	Player->FlushPressedKeys();

	// 진행은 검사대가 보관하므로 Esc로 닫고 다시 열어도 맞춘 쌍이 남는다.
	auto Board = SNew(SLMDNALinkView)
		.LinkState(LinkState)
		.OnLinked(FSimpleDelegate::CreateUObject(this, &ALMDNAScanner::PlayLinkSound))
		.OnCompleted(FSimpleDelegate::CreateUObject(this, &ALMDNAScanner::FinishLinks))
		.OnClosed(FSimpleDelegate::CreateUObject(this, &ALMDNAScanner::CloseView));
	Screen = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0, 0, 0, .78f)).Padding(10)
		// 바깥 음영을 눌러도 Esc 입력은 열린 퍼즐이 받는다.
		.OnMouseButtonDown_Lambda([Board](const FGeometry&, const FPointerEvent&) { return FReply::Handled().SetUserFocus(Board); })
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(960).HeightOverride(640)[Board]]
		];
	Viewport->AddViewportWidgetContent(Screen.ToSharedRef(), 20);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Board);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Player->bShowMouseCursor = true;
	Player->SetInputMode(Mode);
	return true;
}

// 일시정지 중에도 새 연결의 효과음을 한 번 재생한다.
void ALMDNAScanner::PlayLinkSound()
{
	// 미리 준비된 음원만 사용해 입력 순간의 동기 로드를 피한다.
	if (USoundBase* ReadySound = LinkSound.Get())
		UGameplayStatics::PlaySound2D(this, ReadySound, 1.f, 1.f, 0.f, nullptr, this, true);
}

// 이 검사대가 소유한 일시정지와 커서만 되돌린다.
void ALMDNAScanner::CloseView()
{
	if (!Screen) return;
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
		Viewport->RemoveViewportWidgetContent(Screen.ToSharedRef());
	Screen.Reset();
	if (ALMPlayerController* Player = Viewer.Get())
	{
		Player->SetInputMode(FInputModeGameOnly());
		Player->bShowMouseCursor = bPreviousCursor;
		Player->SetPause(false);
	}
	Viewer.Reset();
	Interaction->SetIsBusy(false);
	// 중간에 닫아도 실물 검사대와 화면의 진행 수가 일치해야 한다.
	if (IsValid(Readout) && LinkState.IsValid() && !LinkState->IsComplete())
		Readout->SetText(FText::Format(NSLOCTEXT("LMTerrarium", "DNAGap", "DNA 연결 {0}/4 · E로 복원 시작"), FText::AsNumber(LinkState->GetCount())));
}

// 네 쌍의 복원을 마친 화면만 닫고 월드의 DNA 신호를 재생한다.
void ALMDNAScanner::FinishLinks()
{
	if (!Screen || bSolved || !LinkState.IsValid() || !LinkState->IsComplete()) return;
	ALMPlayerController* Player = Viewer.Get();
	CloseView();
	GetWorldTimerManager().ClearTimer(PulseTimer);
	Link->SetVisibility(true);
	ULevelSequence* ReadyScene = RestoreScene.Get();
	ALMPlayerCameraManager* Camera = Player ? Cast<ALMPlayerCameraManager>(Player->PlayerCameraManager) : nullptr;
	const UMovieScene* Scene = ReadyScene ? ReadyScene->GetMovieScene() : nullptr;
	if (Camera && !Camera->IsSequenceCameraActive() && Scene && Scene->FindMarkedFrameByLabel(TEXT("Filled")) != INDEX_NONE && Scene->FindMarkedFrameByLabel(TEXT("Capsule")) != INDEX_NONE)
	{
		// 검사대의 실제 위치에 카메라를 붙이고, 신호가 끝날 때까지 첫 샷을 유지한다.
		SceneCamera = Camera;
		Camera->OnSequenceEnded.AddUniqueDynamic(this, &ThisClass::OnRestoreEnded);
		Player->FlushPressedKeys();
		Player->SetCinematicMode(true, false, true, true, true);
		if (APawn* Body = Player->GetPawn())
			if (UPawnMovementComponent* Move = Body->GetMovementComponent()) Move->StopMovementImmediately();
		TMap<FName, AActor*> Bindings;
		Bindings.Add(TEXT("Scanner"), this);
		if (Camera->PlayBoundSequence(ReadyScene, Bindings))
		{
			ScenePlayer = Camera->GetActiveSequencePlayer();
			ScenePlayer->PlayTo(FMovieSceneSequencePlaybackParams(FString(TEXT("Filled")), EUpdatePositionMethod::Play), FMovieSceneSequencePlayToParams());
		}
		else
			OnRestoreEnded(ReadyScene, false);
	}
	SendPulse();
}

// 카메라 매니저가 기본 시점을 돌려준 뒤 이동·회전 입력과 HUD를 복구한다.
void ALMDNAScanner::OnRestoreEnded(ULevelSequence* EndedScene, bool bFinished)
{
	if (EndedScene != RestoreScene.Get()) return;
	if (ALMPlayerCameraManager* Camera = SceneCamera.Get())
	{
		Camera->OnSequenceEnded.RemoveDynamic(this, &ThisClass::OnRestoreEnded);
		if (APlayerController* Player = Camera->GetOwningPlayerController())
			Player->SetCinematicMode(false, false, true, true, true);
	}
	ScenePlayer.Reset();
	SceneCamera.Reset();
}

// 맵을 떠나면 열린 검사 화면도 함께 제거한다.
void ALMDNAScanner::EndPlay(const EEndPlayReason::Type Reason)
{
	CloseView();
	GetWorldTimerManager().ClearTimer(PulseTimer);
	// 다른 연출을 중단하지 않고 이 검사대가 시작한 재생기만 정리한다.
	ALMPlayerCameraManager* Camera = SceneCamera.Get();
	ULevelSequencePlayer* OwnedPlayer = ScenePlayer.Get();
	OnRestoreEnded(RestoreScene.Get(), false);
	if (Camera && OwnedPlayer && Camera->GetActiveSequencePlayer() == OwnedPlayer)
		Camera->StopCameraEffect();
	Super::EndPlay(Reason);
}

// 실제 메시 양끝이 맞닿은 곳만 통과한다. 같은 도달 시간이 판정과 빛의 진행을 함께 결정한다.
void ALMDNAScanner::SendPulse()
{
	if (!bReady || bSolved || GetWorldTimerManager().IsTimerActive(PulseTimer)) return;
	struct FChannel { UStaticMeshComponent* Mesh; FVector From; FVector To; float Seconds; float Arrival; };
	TArray<FChannel, TInlineAllocator<32>> Channels;
	const FTransform Stand = GetActorTransform();
	const FVector Source = Stand.InverseTransformPosition(Inlet->GetComponentLocation());
	constexpr double SnapDistance = 4.;
	auto AddChannel = [&](UStaticMeshComponent* Mesh)
	{
		const FTransform Local = Mesh->GetComponentTransform().GetRelativeTransform(Stand);
		const FVector From = Local.TransformPosition(FVector(0, 0, -50));
		const FVector To = Local.TransformPosition(FVector(0, 0, 50));
		Channels.Add({Mesh, From, To, float(FVector::Distance(From, To)) / FMath::Max(PulseSpeed, 1.f), From.Equals(Source, SnapDistance) ? 0.f : BIG_NUMBER});
	};
	for (UStaticMeshComponent* Vein : Veins) AddChannel(Vein);
	if (Link->IsVisible()) AddChannel(Link);
	// 실제 연결된 경로에만 신호를 전달하여 장식 가닥으로 우회하지 않는다.
	for (int32 Pass = 0; Pass < Channels.Num(); ++Pass)
	{
		bool bChanged = false;
		for (const FChannel& Up : Channels)
		{
			if (Up.Arrival == BIG_NUMBER) continue;
			for (FChannel& Down : Channels)
			{
				const float Next = Up.Arrival + Up.Seconds;
				if (Next < Down.Arrival && Up.To.Equals(Down.From, SnapDistance))
				{
					Down.Arrival = Next;
					bChanged = true;
				}
			}
		}
		if (!bChanged) break;
	}
	const float Now = FMath::Max(GetWorld()->GetTimeSeconds(), .001f);
	float Last = .1f;
	for (const FChannel& Channel : Channels)
	{
		const bool bLit = Channel.Arrival != BIG_NUMBER;
		Channel.Mesh->SetCustomPrimitiveDataVector2(0, FVector2D(bLit ? Now + Channel.Arrival : 0.f, Channel.Seconds));
		if (bLit) Last = FMath::Max(Last, Channel.Arrival + Channel.Seconds);
	}
	LitTips = 0;
	for (UStaticMeshComponent* Tip : Tips)
	{
		const FVector Point = Stand.InverseTransformPosition(Tip->GetComponentLocation());
		float First = BIG_NUMBER;
		for (const FChannel& Channel : Channels)
			if (Channel.Arrival != BIG_NUMBER && Point.Equals(Channel.To, SnapDistance)) First = FMath::Min(First, Channel.Arrival + Channel.Seconds);
		const bool bLit = First != BIG_NUMBER;
		Tip->SetCustomPrimitiveDataVector2(0, FVector2D(bLit ? Now + First : 0.f, .12f));
		LitTips += bLit ? 1 : 0;
	}
	Readout->SetText(NSLOCTEXT("LMTerrarium", "DNAScan", "유전 정보 연결 확인 중…"));
	GetWorldTimerManager().SetTimer(PulseTimer, this, &ALMDNAScanner::FinishPulse, Last + .2f, false);
}

// 네 쌍의 복원 결과를 기동 콘솔과 샘플 수령에 전달한다.
void ALMDNAScanner::FinishPulse()
{
	// 정답은 네 쌍의 연결로 결정하며 월드 메시의 배치는 연출에만 사용한다.
	bSolved = LinkState.IsValid() && LinkState->IsComplete();
	Readout->SetText(bSolved ? NSLOCTEXT("LMTerrarium", "DNAReady", "B-07 복원 완료 · E로 샘플 수령") : FText::Format(NSLOCTEXT("LMTerrarium", "DNAGap", "DNA 연결 {0}/4 · E로 복원 시작"), FText::AsNumber(LinkState->GetCount())));
	if (bSolved)
	{
		Interaction->InteractionName = NSLOCTEXT("LMTerrarium", "TakeDNA", "DNA 샘플 수령");
		// 빛이 모두 찬 실제 완료 시점에 배출 샷으로 넘어가고 기존 캡슐 동작을 시작한다.
		if (ULevelSequencePlayer* RestorePlayer = ScenePlayer.Get())
		{
			RestorePlayer->Pause();
			RestorePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FString(TEXT("Capsule")), EUpdatePositionMethod::Jump));
			RestorePlayer->Play();
		}
		OnSpecimenVerified.Broadcast();
	}
	else
		Link->SetVisibility(false);
}
