// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Data/FPTypes.h"
#include "FPInterfaces.generated.h"

class UFPMatchConfig;

/** End-of-round numbers (end screen, telemetry). */
struct FFPRoundStats
{
	int32 NestsFree = 3;
	int32 BreadEarned = 0;
	int32 Honks = 0;
	int32 Shooed = 0;
	int32 StructuresLost = 0;
	int32 Placed = 0;
	float FinishTime = 0.0f;
};

/** The match (GameMode) as seen by HUD, bot and actors. No one casts to the GameMode class. */
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UFPMatchInfo : public UInterface { GENERATED_BODY() };
class IFPMatchInfo
{
	GENERATED_BODY()
public:
	virtual const UFPMatchConfig* FP_Config() const = 0;
	virtual EFPMatchState FP_State() const = 0;
	virtual EFPDefeatReason FP_DefeatReason() const = 0;
	/** Agenda seconds since play started (runs faster under -FPShowcase). */
	virtual float FP_Agenda() const = 0;
	virtual float FP_AgendaLeft() const = 0;
	/** Route phase 0 (0-50 s), 1 (50-100 s), 2 (climax). */
	virtual int32 FP_Phase() const = 0;
	virtual int32 FP_NestsFree() const = 0;
	/** 0-100 fence progress of nest 0-2. */
	virtual float FP_NestFence(int32 Nest) const = 0;
	virtual bool FP_IsAutoplay() const = 0;
	virtual bool FP_IsShowcase() const = 0;
	virtual void FP_RequestRestart() = 0;
	virtual const FFPRoundStats& FP_Stats() const = 0;
	virtual void FP_CountStat(FName Stat, int32 Amount) = 0;
	/** True once the defence kind is taught/unlocked (PLAN 6). */
	virtual bool FP_IsUnlocked(EFPDefenceKind Kind) const = 0;
};

/** Everything a player (or the bot) can press. The controller and the bot both go through this. */
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UFPPlayerInput : public UInterface { GENERATED_BODY() };
class IFPPlayerInput
{
	GENERATED_BODY()
public:
	/** Screen-relative stick (X right, Y up the screen). */
	virtual void FP_Move(const FVector2D& Axis) = 0;
	virtual void FP_Honk() = 0;
	/** The placement cursor on the ground (deprojected mouse for the player, a chosen spot for the bot). */
	virtual void FP_AimAt(const FVector& WorldPoint) = 0;
	virtual void FP_SelectDefence(EFPDefenceKind Kind) = 0;
	virtual void FP_CycleDefence(int32 Direction) = 0;
	virtual void FP_Place() = 0;
	virtual void FP_TearUp() = 0;
	virtual bool FP_IsLocked() const = 0;
	virtual void FP_SetLocked(bool bLocked) = 0;
	virtual void FP_Celebrate(bool bWon) = 0;
	virtual void FP_RespawnAt(const FVector& Location) = 0;
};

/** Read-only view of the goose (HUD, bot). */
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UFPGooseInfo : public UInterface { GENERATED_BODY() };
class IFPGooseInfo
{
	GENERATED_BODY()
public:
	virtual int32 FP_Bread() const = 0;
	virtual EFPDefenceKind FP_Selected() const = 0;
	virtual int32 FP_PlacedCount(EFPDefenceKind Kind) const = 0;
	virtual float FP_HonkCooldownLeft() const = 0;
	virtual bool FP_IsSwimming() const = 0;
	/** The current aim point and whether a placement there would succeed (and why not). */
	virtual FVector FP_AimPoint() const = 0;
	virtual bool FP_CanPlaceAt(EFPDefenceKind Kind, const FVector& Point, FVector* OutSnapped = nullptr, FText* OutWhy = nullptr) const = 0;
};

/** Anything a honk or a sprinkler can scare off (visitors, the swan). */
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UFPScareable : public UInterface { GENERATED_BODY() };
class IFPScareable
{
	GENERATED_BODY()
public:
	/** Returns true if it reacted (panic or stun). bSoaked = sprinkler. */
	virtual bool FP_Scare(AActor* By, bool bSoaked) = 0;
	virtual bool FP_IsPanicking() const = 0;
	virtual EFPVisitorKind FP_Kind() const = 0;
	/** The meeting is over: head home (no bread, no fencing). */
	virtual void FP_LeaveMeeting() {}
};
