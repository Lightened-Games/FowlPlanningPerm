// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FPFootLogSubsystem.generated.h"

class USceneComponent;
class USkeletalMeshComponent;

/**
 * QA only (-FPFootLog, PLAN_FEET step 0/5): measures how far every "planted" foot slides while it carries weight, how high
 * planted bird feet float above the ground, and how long visitors stand over water. Feet are the goose / swan / duck foot
 * parts and the visitors' foot bones. A foot counts as planted while it is within PlantBand of its own lowest recent height.
 * Writes one summary line per character class at the end of play ("[FP] FootLog ...").
 */
UCLASS()
class FOWLPLANNINGPERM_API UFPFootLogSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override { Super::Initialize(Collection); bActive = true; }
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UFPFootLogSubsystem, STATGROUP_Tickables); }
	virtual void Deinitialize() override;
	virtual bool IsTickable() const override { return bActive; }

	/** Print the summary now (the game mode calls this when the match ends). */
	void Report();

private:
	struct FFoot
	{
		FVector Last = FVector::ZeroVector;
		float MinZ = 1.0e9f;
		bool bPlanted = false;
		bool bInit = false;
		float StanceDrift = 0.0f;
		float StanceTime = 0.0f;
	};
	struct FStats
	{
		TArray<float> Drifts;
		float IdleDrift = 0.0f;
		float IdleTime = 0.0f;
		float FloatSum = 0.0f;
		int32 FloatN = 0;
		float FloatMax = 0.0f;
		float WaterSeconds = 0.0f;
		int32 Bodies = 0;
	};
	void TrackFoot(const FString& Key, const FString& Class, const FVector& Pos, float Dt, bool bBird, AActor* Owner);

	bool bActive = false;
	bool bReported = false;
	TMap<FString, FFoot> Feet;
	TMap<FString, FStats> Stats;
	TSet<FString> Seen;
	FName LeftBone = NAME_None;
	FName RightBone = NAME_None;
};
