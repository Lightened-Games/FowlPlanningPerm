// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/FPTypes.h"
#include "FPAutoplayComponent.generated.h"

class IFPPlayerInput;
class AFPVisitor;
class AFPDefence;

UENUM()
enum class EFPBotStyle : uint8
{
	/** Threat-score play: honk the busiest nest, chain sign queues, place screens/signs/sprinklers, guard (PLAN 14). */
	Good,
	/** Bad play (B8): chase the nearest visitor, never place. */
	Nearest,
	/** Places whenever it can afford to, never honks. */
	PlaceOnly,
	/** No input. */
	Idle,
	/** Defeat run: plays well for 15 s of agenda, then stops (all nests get fenced). */
	Defeat
};

UENUM()
enum class EFPBotGoal : uint8
{
	None,
	HonkSwan,
	DefendNest,
	Crumbs,
	HonkQueue,
	Place,
	TearUp,
	Guard,
	Chase
};

/**
 * The autoplay bot (P22 + P46). Plays through IFPPlayerInput exactly like a human (keys flash, the cursor ghost moves):
 * every 0.25 s it scores the nests (fence % + workers + arrivals), the swan, crumbs, queues and its build plan, then
 * steers, aims, honks and places. -FPStyle=Good|Nearest|PlaceOnly|Idle, -FPDefeat, -FPShowcase adds the planned beats
 * (a sprinkler beside its own sign, a tear-up after the route change).
 */
UCLASS(ClassGroup = (FP), meta = (BlueprintSpawnableComponent))
class FOWLPLANNINGPERM_API UFPAutoplayComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFPAutoplayComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float ThinkInterval = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float HonkReaction = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float CriticalThreat = 55.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float StuckSeconds = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float CameraYaw = 45.0f;

	bool IsBotActive() const { return bBotActive; }
	EFPBotStyle GetStyle() const { return Style; }

	virtual void Activate(bool bReset = false) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	IFPPlayerInput* Avatar() const;
	APawn* Pawn() const;
	void Steer(const FVector& Target, float Scale = 1.0f);
	void Think();
	void Act(float Dt);
	bool TryHonkAt(const FVector& Target, float Dt);
	float NestThreat(int32 Nest, FVector* OutHotspot) const;
	bool PlanPlacement(EFPDefenceKind& OutKind, FVector& OutSpot) const;
	AFPDefence* StrandedSign() const;
	FVector GuardSpot(int32 Nest) const;
	UFUNCTION() void HandleRoute(int32 Phase, FVector Focus);

	EFPBotStyle Style = EFPBotStyle::Good;
	bool bShowcase = false;
	bool bBotActive = false;
	EFPBotGoal Goal = EFPBotGoal::None;
	FVector Target = FVector::ZeroVector;
	FVector AimSpot = FVector::ZeroVector;
	EFPDefenceKind PlaceKind = EFPDefenceKind::Screen;
	TWeakObjectPtr<AActor> TargetActor;
	float ThinkClock = 0.0f;
	float HonkWait = 0.0f;
	float PlaceWait = 0.0f;
	float PlaceTravel = 0.0f;
	int32 NoSpaceWaits = 0;
	mutable bool bPreferNear = false;
	int32 SacrificeNest = INDEX_NONE;
	/** Showcase only: agenda second at which the worst-hit nest is conceded so a fence closes on film. */
	UPROPERTY(EditAnywhere, Category = "Bot") float SacrificeAt = 55.0f;
	const class IFPMatchInfo* MatchInfo() const;
	FVector ScreenUp() const;
	/** Where the bot stands to build: this far screen-below the spot (cm), so the build is ahead in frame. */
	UPROPERTY(EditAnywhere, Category = "Bot") float StandBack = 320.0f;
	bool bRouteChanged = false;
	bool bFloodBeatDone = false;
	bool bTearBeatDone = false;
	bool bShowSwanHonked = false;
	void TickPlantLog();
	bool bPlantsCached = false;
	TArray<FBox> PlantBoxes;
	TArray<FString> PlantNames;
	TArray<bool> PlantInside;
	FVector StuckFrom = FVector::ZeroVector;
	float StuckClock = 0.0f;
	float SidestepLeft = 0.0f;
	float SidestepSign = 1.0f;
	/** Look-ahead avoidance (2026-11-21, user: "player gets stuck near stones"): the side kept while an obstacle lasts. */
	float AvoidHold = 0.0f;
	float AvoidSign = 1.0f;
	FVector SmoothDir = FVector::ZeroVector;
	float LogClock = 0.0f;
	/** Spots a placement was refused at (and when): skipped for a while so the bot never loops on one. */
	TArray<TPair<FVector, float>> BadSpots;
	int32 RefusalsLogged = 0;
	float OppHonkWait = 0.0f;
	/** -FPShowcase beats (agenda seconds): 0 sign at the Reedbed, 1 sign at Willow Spit, 2 sprinkler beside sign 0, 3 tear up. */
	struct FShowBeat { float At = 0.0f; int32 Kind = 0; bool bDone = false; };
	TArray<FShowBeat> ShowBeats;
	/** Signs older than this (s) may sit in a new sprinkler's flood radius (the bot trades them for the soak). */
	UPROPERTY(EditAnywhere, Category = "Bot") float OldSignAge = 10.0f;
	/** Showcase: how many agenda seconds before a build beat the goose sets off for its spot. */
	UPROPERTY(EditAnywhere, Category = "Bot") float ShowLead = 12.0f;
	int32 CurrentBeat = INDEX_NONE;
	bool PlanShowBeat(EFPDefenceKind& OutKind, FVector& OutSpot, bool& bOutTear);
	bool IsBadSpot(const FVector& Spot) const;
};
