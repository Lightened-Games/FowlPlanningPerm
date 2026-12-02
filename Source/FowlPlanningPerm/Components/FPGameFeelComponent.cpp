// Copyright Fowl Planning Permission. All Rights Reserved.

#include "Components/FPGameFeelComponent.h"
#include "Framework/FPEventSubsystem.h"
#include "Feedback/FPFeedback.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

UFPGameFeelComponent::UFPGameFeelComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UFPGameFeelComponent::BeginPlay()
{
	Super::BeginPlay();
	UFPEventSubsystem* E = UFPEventSubsystem::Get(this);
	if (!E)
	{
		return;
	}
	E->OnMatchState.AddDynamic(this, &UFPGameFeelComponent::HandleMatchState);
	E->OnCountdown.AddDynamic(this, &UFPGameFeelComponent::HandleCountdown);
	E->OnFootstep.AddDynamic(this, &UFPGameFeelComponent::HandleFootstep);
	E->OnSplash.AddDynamic(this, &UFPGameFeelComponent::HandleSplash);
	E->OnHonk.AddDynamic(this, &UFPGameFeelComponent::HandleHonk);
	E->OnHonkDud.AddDynamic(this, &UFPGameFeelComponent::HandleHonkDud);
	E->OnBread.AddDynamic(this, &UFPGameFeelComponent::HandleBread);
	E->OnCrumbsDropped.AddDynamic(this, &UFPGameFeelComponent::HandleCrumbs);
	E->OnCrumbEaten.AddDynamic(this, &UFPGameFeelComponent::HandleCrumbEaten);
	E->OnDefencePlaced.AddDynamic(this, &UFPGameFeelComponent::HandlePlaced);
	E->OnDefenceLost.AddDynamic(this, &UFPGameFeelComponent::HandleLost);
	E->OnPlaceDenied.AddDynamic(this, &UFPGameFeelComponent::HandleDenied);
	E->OnSelected.AddDynamic(this, &UFPGameFeelComponent::HandleSelected);
	E->OnQueueDing.AddDynamic(this, &UFPGameFeelComponent::HandleQueue);
	E->OnSprinkler.AddDynamic(this, &UFPGameFeelComponent::HandleSprinkler);
	E->OnFenceRising.AddDynamic(this, &UFPGameFeelComponent::HandleFenceRising);
	E->OnNestFenced.AddDynamic(this, &UFPGameFeelComponent::HandleNestFenced);
	E->OnNestGuarded.AddDynamic(this, &UFPGameFeelComponent::HandleGuarded);
	E->OnVisitorScared.AddDynamic(this, &UFPGameFeelComponent::HandleScared);
	E->OnSwanArrived.AddDynamic(this, &UFPGameFeelComponent::HandleSwan);
	E->OnSwanStunned.AddDynamic(this, &UFPGameFeelComponent::HandleSwanStunned);
	E->OnStep.AddDynamic(this, &UFPGameFeelComponent::HandleStep);
	E->OnRouteChanged.AddDynamic(this, &UFPGameFeelComponent::HandleRoute);
	E->OnBell.AddDynamic(this, &UFPGameFeelComponent::HandleBell);
	Bed = FPFeedback::Loop2D(this, TEXT("ParkBed"), BedVolume);
	SetMusic(TEXT("Music_Menu"));
}

void UFPGameFeelComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* W = GetWorld())
	{
		W->GetTimerManager().ClearTimer(HitStopTimer);
		if (AWorldSettings* WS = W->GetWorldSettings())
		{
			WS->SetTimeDilation(1.0f);
		}
	}
	Super::EndPlay(Reason);
}

void UFPGameFeelComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	FenceTickClock = FMath::Max(0.0f, FenceTickClock - DeltaTime);
}

void UFPGameFeelComponent::SetMusic(FName Cue)
{
	if (MusicCue == Cue)
	{
		return;
	}
	MusicCue = Cue;
	if (Music)
	{
		Music->FadeOut(0.6f, 0.0f);
		Music = nullptr;
	}
	if (Cue.IsNone())
	{
		return;
	}
	Music = FPFeedback::Loop2D(this, Cue, MusicVolume);
	if (Music)
	{
		Music->FadeIn(0.6f, MusicVolume);
	}
}

void UFPGameFeelComponent::Shake(bool bImpact, float Scale)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->PlayerCameraManager)
	{
		PC->ClientStartCameraShake(bImpact ? UFPImpactShake::StaticClass() : UFPMicroShake::StaticClass(), Scale);
	}
}

void UFPGameFeelComponent::HitStop()
{
	AWorldSettings* WS = GetWorld()->GetWorldSettings();
	if (!WS)
	{
		return;
	}
	WS->SetTimeDilation(HitStopDilation);
	TWeakObjectPtr<AWorldSettings> Weak = WS;
	// The timer runs on dilated time: scale it so the real pause is HitStopSeconds.
	GetWorld()->GetTimerManager().SetTimer(HitStopTimer, [Weak]() { if (Weak.IsValid()) { Weak->SetTimeDilation(1.0f); } }, HitStopSeconds * HitStopDilation, false);
}

void UFPGameFeelComponent::HandleMatchState(EFPMatchState State, EFPDefeatReason Reason)
{
	switch (State)
	{
	case EFPMatchState::Ready: SetMusic(TEXT("Music_Menu")); break;
	case EFPMatchState::Active: SetMusic(TEXT("Music_Play")); FPFeedback::Sound2D(this, TEXT("Go"), 0.9f); break;
	case EFPMatchState::Victory: SetMusic(NAME_None); FPFeedback::Sound2D(this, TEXT("Victory"), 1.0f); FPFeedback::Sound2D(this, TEXT("Gavel"), 1.0f); break;
	case EFPMatchState::Defeat: SetMusic(NAME_None); FPFeedback::Sound2D(this, TEXT("Defeat"), 1.0f); FPFeedback::Sound2D(this, TEXT("Gavel"), 1.0f); Shake(true, 1.0f); break;
	}
}

void UFPGameFeelComponent::HandleCountdown(int32 SecondsLeft)
{
	if (SecondsLeft > 0)
	{
		FPFeedback::Sound2D(this, TEXT("Count"), 0.8f, 1.0f + 0.05f * (3 - SecondsLeft));
	}
}

void UFPGameFeelComponent::HandleFootstep(FVector Location, float Wet)
{
	FPFeedback::Sound(this, Wet > 0.5f ? TEXT("Paddle") : TEXT("Webstep"), Location, FootstepVolume, FMath::FRandRange(0.92f, 1.08f));
	if (Wet > 0.5f)
	{
		FPFeedback::Vfx(this, TEXT("Ripple"), Location + FVector(0, 0, 8.0f), FRotator::ZeroRotator, 0.6f);
	}
}

void UFPGameFeelComponent::HandleSplash(FVector Location, float In)
{
	FPFeedback::Sound(this, TEXT("Splash"), Location, In > 0.5f ? 0.8f : 0.5f, FMath::FRandRange(0.95f, 1.1f));
	FPFeedback::Vfx(this, TEXT("Splash"), Location - FVector(0, 0, 30.0f), FRotator::ZeroRotator, In > 0.5f ? 1.0f : 0.6f);
}

void UFPGameFeelComponent::HandleHonk(FVector Location, FVector Forward, int32 Scared)
{
	FPFeedback::Sound(this, TEXT("Honk"), Location, 1.0f, FMath::FRandRange(0.94f, 1.08f));
	FPFeedback::Vfx(this, TEXT("HonkRing"), Location + Forward * 60.0f, Forward.Rotation(), 1.0f);
	FPFeedback::Vfx(this, TEXT("Feathers"), Location + FVector(0, 0, 10), FRotator::ZeroRotator, 0.6f);
	Shake(Scared > 0, Scared > 0 ? 0.45f : 0.6f);
}

void UFPGameFeelComponent::HandleHonkDud(FVector Location, float Left)
{
	FPFeedback::Sound(this, TEXT("HonkDud"), Location, 0.5f, 1.2f);
}

void UFPGameFeelComponent::HandleBread(int32 Total, int32 Delta)
{
	if (Delta < 0)
	{
		FPFeedback::Sound2D(this, TEXT("Spend"), 0.6f);
	}
}

void UFPGameFeelComponent::HandleCrumbs(FVector Location, float Count)
{
	FPFeedback::Sound(this, TEXT("BagPop"), Location, 0.8f, FMath::FRandRange(0.9f, 1.1f));
	FPFeedback::Vfx(this, TEXT("Crumbs"), Location, FRotator::ZeroRotator, 1.0f);
}

void UFPGameFeelComponent::HandleCrumbEaten(FVector Location, float Value)
{
	FPFeedback::Sound(this, TEXT("Gulp"), Location, 0.8f, FMath::FRandRange(0.95f, 1.15f));
}

void UFPGameFeelComponent::HandlePlaced(EFPDefenceKind Kind, FVector Location)
{
	const FName Cue = Kind == EFPDefenceKind::Screen ? TEXT("PlaceScreen") : Kind == EFPDefenceKind::Sign ? TEXT("PlaceSign") : TEXT("PlaceSprinkler");
	FPFeedback::Sound(this, Cue, Location, 0.9f);
	FPFeedback::Vfx(this, TEXT("Dust"), Location, FRotator::ZeroRotator, 1.0f);
	Shake(false, 0.5f);
}

void UFPGameFeelComponent::HandleLost(EFPDefenceKind Kind, EFPLossReason Reason, FVector Location)
{
	switch (Reason)
	{
	case EFPLossReason::Torn: FPFeedback::Sound(this, TEXT("Rip"), Location, 0.9f); break;
	case EFPLossReason::Flooded: FPFeedback::Sound(this, TEXT("Soggy"), Location, 0.9f); FPFeedback::Vfx(this, TEXT("Splash"), Location, FRotator::ZeroRotator, 0.8f); break;
	case EFPLossReason::Swan: FPFeedback::Sound(this, TEXT("Rip"), Location, 1.0f, 0.85f); Shake(false, 0.6f); break;
	case EFPLossReason::Dismantled: FPFeedback::Sound(this, TEXT("Crash"), Location, 0.9f); FPFeedback::Vfx(this, TEXT("Dust"), Location, FRotator::ZeroRotator, 1.2f); break;
	default: break;
	}
}

void UFPGameFeelComponent::HandleDenied(EFPDefenceKind Kind, FText Why)
{
	FPFeedback::Sound2D(this, TEXT("Denied"), 0.6f);
}

void UFPGameFeelComponent::HandleSelected(EFPDefenceKind Kind)
{
	FPFeedback::Sound2D(this, TEXT("Select"), 0.5f, 1.0f + 0.08f * (int32)Kind);
}

void UFPGameFeelComponent::HandleQueue(FVector Location, float Done)
{
	FPFeedback::Sound(this, Done > 0.5f ? TEXT("Stamp") : TEXT("Ding"), Location, 0.55f);
}

void UFPGameFeelComponent::HandleSprinkler(FVector Location, float Flooded)
{
	FPFeedback::Sound(this, TEXT("Sprinkler"), Location, 1.0f);
	FPFeedback::Vfx(this, TEXT("Spray"), Location, FRotator::ZeroRotator, 1.0f);
	Shake(false, 0.6f);
}

void UFPGameFeelComponent::HandleFenceRising(int32 Nest, float Fence, FVector Location)
{
	if (FenceTickClock <= 0.0f)
	{
		FenceTickClock = 0.9f;
		FPFeedback::Sound(this, TEXT("Hammer"), Location, 0.5f, 0.9f + Fence * 0.004f);
	}
}

void UFPGameFeelComponent::HandleNestFenced(int32 Nest, float Fence, FVector Location)
{
	FPFeedback::Sound2D(this, TEXT("FenceLock"), 1.0f);
	FPFeedback::Vfx(this, TEXT("Dust"), Location, FRotator::ZeroRotator, 2.0f);
	Shake(true, 0.8f);
	HitStop();
}

void UFPGameFeelComponent::HandleGuarded(int32 Nest, float Fence, FVector Location)
{
	FPFeedback::Sound(this, TEXT("Peck"), Location, 0.4f, FMath::FRandRange(0.95f, 1.1f));
}

void UFPGameFeelComponent::HandleScared(EFPVisitorKind Kind, FVector Location, bool bSoaked)
{
	FPFeedback::Sound(this, bSoaked ? TEXT("Soaked") : TEXT("Yelp"), Location, 0.7f, FMath::FRandRange(0.9f, 1.25f));
}

void UFPGameFeelComponent::HandleSwan(FVector Location, float Strength)
{
	FPFeedback::Sound2D(this, TEXT("Fanfare"), 0.9f);
	Shake(true, 0.5f);
}

void UFPGameFeelComponent::HandleSwanStunned(FVector Location, float Seconds)
{
	FPFeedback::Sound(this, TEXT("SwanHiss"), Location, 0.9f);
}

void UFPGameFeelComponent::HandleStep(int32 Step, float Agenda)
{
	FPFeedback::Sound2D(this, TEXT("Bell"), 0.8f);
	if (Step >= 2)
	{
		SetMusic(Step >= 4 ? TEXT("Music_Climax") : TEXT("Music_Tension"));
	}
}

void UFPGameFeelComponent::HandleRoute(int32 Phase, FVector Focus)
{
	FPFeedback::Sound2D(this, TEXT("GateSlam"), 1.0f);
	Shake(true, 0.6f);
}

void UFPGameFeelComponent::HandleBell(FVector Location, float Left)
{
	FPFeedback::Sound2D(this, TEXT("Tick"), 0.7f, Left <= 3.0f ? 1.2f : 1.0f);
}
