// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Interfaces/FPInterfaces.h"
#include "FPGameMode.generated.h"

class UFPMatchConfig;
class AFPNest;

/**
 * The planning meeting (P1): start screen + intro (FactoryKit) -> Ready (3-2-1, input locked) -> Active (the 2:00
 * agenda: waves from three gates, steps at 20/50/80 s, route changes, the swan, the climax) -> Victory (a nest still
 * free when the meeting adjourns) / Defeat (all three fenced) -> [R].
 * QA: -autoplay -FPExit -FPRuns=N -FPSeed=N -FPStyle=Good|Nearest|Idle|PlaceOnly -FPShowcase -FPDefeat -FPShots=1,6,14.
 */
UCLASS()
class FOWLPLANNINGPERM_API AFPGameMode : public AGameModeBase, public IFPMatchInfo
{
	GENERATED_BODY()

public:
	/** True if the player camera can see this point (visitors spawn and leave out of shot). */
	bool IsInShot(const FVector& P) const;

	AFPGameMode();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config") TSoftObjectPtr<UFPMatchConfig> ConfigAsset;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Autoplay") bool bAutoplayActive = false;
	/** At most one nest-check widen per this many seconds (PLAN 5). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float NestCheckGap = 15.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float NestCheckHold = 1.4f;

	// IFPMatchInfo
	virtual const UFPMatchConfig* FP_Config() const override;
	virtual EFPMatchState FP_State() const override { return State; }
	virtual EFPDefeatReason FP_DefeatReason() const override { return Reason; }
	virtual float FP_Agenda() const override { return Agenda; }
	virtual float FP_AgendaLeft() const override;
	virtual int32 FP_Phase() const override { return Phase; }
	virtual int32 FP_NestsFree() const override;
	virtual float FP_NestFence(int32 Nest) const override;
	virtual bool FP_IsAutoplay() const override { return bAutoplayActive; }
	virtual bool FP_IsShowcase() const override { return bShowcase; }
	virtual void FP_RequestRestart() override;
	virtual const FFPRoundStats& FP_Stats() const override { return Stats; }
	virtual void FP_CountStat(FName Stat, int32 Amount) override;
	virtual bool FP_IsUnlocked(EFPDefenceKind Kind) const override;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;

private:
	void CheckCommandLineAutoplay();
	void SetState(EFPMatchState NewState, EFPDefeatReason NewReason = EFPDefeatReason::None);
	void TickActive(float Dt);
	void TickWaves();
	void TickGuidance();
	void SpawnPending();
	void SpawnSwan();
	void Step(int32 Index);
	void Beat(const TCHAR* Name);
	void WriteTelemetry();
	void TakeShot(const FString& Tag);
	void ReloadForRestart();
	AFPNest* Nest(int32 Index) const;
	FVector GateLocation(FName Gate) const;
	UFUNCTION() void HandleFlowStart();
	UFUNCTION() void HandleNestFenced(int32 Nest, float Fence, FVector Location);
	UFUNCTION() void HandleCrumbs(FVector Location, float Count);
	UFUNCTION() void HandlePlaced(EFPDefenceKind Kind, FVector Location);
	UFUNCTION() void HandleLost(EFPDefenceKind Kind, EFPLossReason Why, FVector Location);
	UFUNCTION() void HandleHonk(FVector Location, FVector Forward, int32 Scared);
	UFUNCTION() void HandleQueue(FVector Location, float Done);
	UFUNCTION() void HandleSprinkler(FVector Location, float Flooded);
	UFUNCTION() void HandleGuarded(int32 Nest, float Fence, FVector Location);
	UFUNCTION() void HandleSwanStunned(FVector Location, float Seconds);

	struct FPendingSpawn
	{
		FName Gate;
		int32 Nest = 0;
		EFPVisitorKind Kind = EFPVisitorKind::Surveyor;
		int32 Look = 0;
		float Since = 0.0f;
	};

	UPROPERTY(Transient) TObjectPtr<const UFPMatchConfig> Config;
	EFPMatchState State = EFPMatchState::Ready;
	EFPDefeatReason Reason = EFPDefeatReason::None;
	float StateTime = 0.0f;
	float Elapsed = 0.0f;
	float Agenda = 0.0f;
	int32 Phase = 0;
	int32 StepsFired = 0;
	int32 CountdownShown = -1;
	int32 NextWave = 0;
	int32 LookCounter = 0;
	int32 BellShown = -1;
	float NestCheckClock = 0.0f;
	bool bShowcase = false;
	bool bExitAfter = false;
	float EndClock = 0.0f;
	bool bWaitingForFlow = true;
	bool bFlowBegun = false;
	bool bSwanSpawned = false;
	float MaxNestFence = 0.0f;
	TArray<bool> UnlockAnnounced;
	TArray<FPendingSpawn> Pending;
	/** D85: last spawn time per gate; people of one wave walk in single file (SpawnGap apart), never shoulder to shoulder. */
	TMap<FName, double> LastGateSpawn;
	float SpawnGap = 2.0f;
	TArray<struct FFPWaveRow> WaveRows;
	FFPRoundStats Stats;
	TArray<float> ShotTimes;
	int32 NextShot = 0;
	TArray<FString> Timeline;
	TSet<FName> BeatsLogged;
};
