// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Data/FPTypes.h"
#include "FPEventSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FFPOnMatchState, EFPMatchState, State, EFPDefeatReason, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FFPOnCountdown, int32, SecondsLeft);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FFPOnFxAt, FVector, Location, float, Strength);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FFPOnKey, FName, KeyId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FFPOnPrompt, FName, PromptId, FText, Text, FVector, WorldLocation, bool, bDanger);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FFPOnBanner, FText, Title, FText, SubLine);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FFPOnHonk, FVector, Location, FVector, Forward, int32, Scared);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FFPOnBread, int32, Total, int32, Delta);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FFPOnDefence, EFPDefenceKind, Kind, FVector, Location);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FFPOnDefenceLost, EFPDefenceKind, Kind, EFPLossReason, Reason, FVector, Location);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FFPOnDenied, EFPDefenceKind, Kind, FText, Why);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FFPOnNest, int32, Nest, float, Fence, FVector, Location);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FFPOnVisitor, EFPVisitorKind, Kind, FVector, Location, bool, bSoaked);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FFPOnStep, int32, Step, float, Agenda);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FFPOnRoute, int32, Phase, FVector, Focus);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FFPOnSelect, EFPDefenceKind, Kind);

/**
 * The match event bus. Gameplay broadcasts here; the HUD, audio, VFX and camera juice only listen
 * (no actor touches a widget). One instance per world.
 */
UCLASS()
class FOWLPLANNINGPERM_API UFPEventSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UFPEventSubsystem* Get(const UObject* WorldContext);

	UPROPERTY(BlueprintAssignable) FFPOnMatchState OnMatchState;
	UPROPERTY(BlueprintAssignable) FFPOnCountdown OnCountdown;
	UPROPERTY(BlueprintAssignable) FFPOnFxAt OnFootstep;
	/** Strength 1 = entered water, 0 = left it. */
	UPROPERTY(BlueprintAssignable) FFPOnFxAt OnSplash;
	UPROPERTY(BlueprintAssignable) FFPOnHonk OnHonk;
	UPROPERTY(BlueprintAssignable) FFPOnFxAt OnHonkDud;
	/** Bread total changed (Delta > 0 earned, < 0 spent). */
	UPROPERTY(BlueprintAssignable) FFPOnBread OnBread;
	UPROPERTY(BlueprintAssignable) FFPOnFxAt OnCrumbsDropped;
	UPROPERTY(BlueprintAssignable) FFPOnFxAt OnCrumbEaten;
	UPROPERTY(BlueprintAssignable) FFPOnDefence OnDefencePlaced;
	UPROPERTY(BlueprintAssignable) FFPOnDefenceLost OnDefenceLost;
	UPROPERTY(BlueprintAssignable) FFPOnDenied OnPlaceDenied;
	UPROPERTY(BlueprintAssignable) FFPOnSelect OnSelected;
	/** A sign started processing a visitor (location = sign). */
	UPROPERTY(BlueprintAssignable) FFPOnFxAt OnQueueDing;
	UPROPERTY(BlueprintAssignable) FFPOnFxAt OnSprinkler;
	/** Fence progress went up (throttled ~4 Hz per nest) / the nest locked / the goose pecked it down. */
	UPROPERTY(BlueprintAssignable) FFPOnNest OnFenceRising;
	UPROPERTY(BlueprintAssignable) FFPOnNest OnNestFenced;
	UPROPERTY(BlueprintAssignable) FFPOnNest OnNestGuarded;
	UPROPERTY(BlueprintAssignable) FFPOnVisitor OnVisitorScared;
	UPROPERTY(BlueprintAssignable) FFPOnVisitor OnVisitorArrived;
	UPROPERTY(BlueprintAssignable) FFPOnFxAt OnSwanArrived;
	UPROPERTY(BlueprintAssignable) FFPOnFxAt OnSwanStunned;
	UPROPERTY(BlueprintAssignable) FFPOnStep OnStep;
	UPROPERTY(BlueprintAssignable) FFPOnRoute OnRouteChanged;
	/** The camera should check all three nests (strength = hold seconds). */
	UPROPERTY(BlueprintAssignable) FFPOnFxAt OnNestCheck;
	UPROPERTY(BlueprintAssignable) FFPOnFxAt OnRespawn;
	UPROPERTY(BlueprintAssignable) FFPOnKey OnKey;
	UPROPERTY(BlueprintAssignable) FFPOnPrompt OnPrompt;
	UPROPERTY(BlueprintAssignable) FFPOnBanner OnBanner;
	/** The meeting bell in the last 10 s (strength = seconds left). */
	UPROPERTY(BlueprintAssignable) FFPOnFxAt OnBell;

	/** Fires each first-time prompt once per round (8.7.6: teach each mechanic once, in context). */
	bool PromptOnce(FName PromptId, const FText& Text, const FVector& WorldLocation, bool bDanger = false);
	/** A prompt that may repeat (next-step guidance); throttled per id. */
	void Prompt(FName PromptId, const FText& Text, const FVector& WorldLocation, bool bDanger = false, float MinGap = 6.0f);
	bool WasPrompted(FName PromptId) const { return Prompted.Contains(PromptId); }

private:
	TSet<FName> Prompted;
	TMap<FName, double> LastPrompt;
};
