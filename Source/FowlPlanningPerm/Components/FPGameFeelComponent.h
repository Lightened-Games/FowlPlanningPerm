// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/FPTypes.h"
#include "FPGameFeelComponent.generated.h"

class UAudioComponent;

/**
 * Game feel (P20, PLAN 11.4 + 13): listens to the event bus and answers every event with sound, VFX, camera shake and
 * hit-stop. Owns the music (oompah tuba, layered per step) and the park bed. Lives on the goose.
 */
UCLASS(ClassGroup = (FP), meta = (BlueprintSpawnableComponent))
class FOWLPLANNINGPERM_API UFPGameFeelComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFPGameFeelComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float HitStopSeconds = 0.05f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float HitStopDilation = 0.05f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float MusicVolume = 0.42f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float BedVolume = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float FootstepVolume = 0.3f;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void Shake(bool bImpact, float Scale);
	void HitStop();
	void SetMusic(FName Cue);

	UFUNCTION() void HandleMatchState(EFPMatchState State, EFPDefeatReason Reason);
	UFUNCTION() void HandleCountdown(int32 SecondsLeft);
	UFUNCTION() void HandleFootstep(FVector Location, float Wet);
	UFUNCTION() void HandleSplash(FVector Location, float In);
	UFUNCTION() void HandleHonk(FVector Location, FVector Forward, int32 Scared);
	UFUNCTION() void HandleHonkDud(FVector Location, float Left);
	UFUNCTION() void HandleBread(int32 Total, int32 Delta);
	UFUNCTION() void HandleCrumbs(FVector Location, float Count);
	UFUNCTION() void HandleCrumbEaten(FVector Location, float Value);
	UFUNCTION() void HandlePlaced(EFPDefenceKind Kind, FVector Location);
	UFUNCTION() void HandleLost(EFPDefenceKind Kind, EFPLossReason Reason, FVector Location);
	UFUNCTION() void HandleDenied(EFPDefenceKind Kind, FText Why);
	UFUNCTION() void HandleSelected(EFPDefenceKind Kind);
	UFUNCTION() void HandleQueue(FVector Location, float Done);
	UFUNCTION() void HandleSprinkler(FVector Location, float Flooded);
	UFUNCTION() void HandleFenceRising(int32 Nest, float Fence, FVector Location);
	UFUNCTION() void HandleNestFenced(int32 Nest, float Fence, FVector Location);
	UFUNCTION() void HandleGuarded(int32 Nest, float Fence, FVector Location);
	UFUNCTION() void HandleScared(EFPVisitorKind Kind, FVector Location, bool bSoaked);
	UFUNCTION() void HandleSwan(FVector Location, float Strength);
	UFUNCTION() void HandleSwanStunned(FVector Location, float Seconds);
	UFUNCTION() void HandleStep(int32 Step, float Agenda);
	UFUNCTION() void HandleRoute(int32 Phase, FVector Focus);
	UFUNCTION() void HandleBell(FVector Location, float Left);

	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Music;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Bed;
	FName MusicCue;
	FTimerHandle HitStopTimer;
	float FenceTickClock = 0.0f;
};
