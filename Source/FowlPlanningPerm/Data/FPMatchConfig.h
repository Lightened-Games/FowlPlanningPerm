// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Data/FPTypes.h"
#include "FPMatchConfig.generated.h"

class UDataTable;

/** Every match number and content table (PLAN 5; all provisional, C8). Tuning means editing DA_FP_Match. */
UCLASS(BlueprintType)
class FOWLPLANNINGPERM_API UFPMatchConfig : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UFPMatchConfig();

	// ---- Round (PLAN 6) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float RoundSeconds = 120.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") int32 CountdownSeconds = 3;
	/** D91 (user: "Fix end card first"): the film counts 2-1-HONK so its end card gets >= 4 s inside 58 s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") int32 ShowcaseCountdownSeconds = 2;
	float CountdownFor(const UObject* Ctx) const;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float KillZ = -2000.0f;
	/** Agenda seconds of the three pressure steps and the climax (route phases follow them). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float Step1At = 20.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float Step2At = 50.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float Step3At = 80.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float ClimaxAt = 100.0f;
	/** -FPShowcase: the agenda runs this many times faster than real time (same rules; D10, provisional). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float ShowcaseAgendaScale = 2.5f;
	/** The compressed film keeps its visitors at the pace its scripted beats were timed for (140 / 175 cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float ShowcaseVisitorPace = 1.0f; // 2026-11-20: was 1.17; the 200 cm/s goose lost the film round at 1.17 (D58)
	float VisitorPace(const UObject* Ctx) const;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float AutoplayRestartDelay = 6.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") int32 AgendaItems = 7;

	// ---- Goose (PLAN 5) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Goose") float HonkRange = 480.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Goose") float HonkHalfAngle = 35.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Goose") float HonkCooldown = 1.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Goose") float SwanStunSeconds = 3.0f;
	/** Fence progress removed per second while the goose stands on a nest island. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Goose") float GuardDecay = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Goose") float PlaceRange = 500.0f;

	// ---- Bread (P13) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bread") int32 StartBread = 12;   // D83: 10 -> 12 with the slower 150 cm/s goose (the film sprinkler came too late). 2026-11-21: 8 -> 10 with the smaller waves (user: "decrease number of humans"), so the sprinkler stays affordable
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bread") int32 BreadCap = 30;
	/** D86: the film starts with enough bread for screen + sign + sprinkler, so the flood beat holds with only 17 visitors (fewer honks earn less). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bread") int32 ShowcaseStartBread = 14;
	int32 StartBreadFor(const UObject* Ctx) const;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bread") int32 BreadPerSurveyor = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bread") int32 BreadPerInfluencer = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bread") float CrumbPickupRadius = 140.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bread") float CrumbLifetime = 8.0f;

	// ---- Defences (PLAN 5) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defences") FFPDefenceTuning Screen;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defences") FFPDefenceTuning Sign;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defences") FFPDefenceTuning Sprinkler;
	/** Sign tear-up gives this share of its cost back (rounded down). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defences") float SignRefundShare = 0.5f;
	/** Seconds a single visitor takes to dismantle a screen; more visitors waiting speed it up (cap 3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defences") float ScreenDismantleSeconds = 20.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defences") float SignWaitSeconds = 4.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defences") float SprinklerTriggerRadius = 450.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defences") int32 SprinklerMinVisitors = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defences") int32 SprinklerCharges = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defences") float SprinklerCooldown = 4.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defences") float SprinklerFloodRadius = 520.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defences") float SwanRemoveSeconds = 3.0f;

	// ---- Nests (P5) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nests") float FenceRatePerSurveyor = 2.4f; // D86: 1.8 -> 2.4 with 40 % fewer visitors. 2026-11-22: 2.0 -> 1.8 once visitors stopped glitching at the shore (D80); D58 had raised it from 1.8
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nests") float InfluencerBoost = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nests") float IslandRadius = 375.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nests") int32 FenceSlots = 6;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nests") float FenceSlotRadius = 250.0f;

	// ---- Visitors ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visitors") float SurveyorSpeed = 122.0f;   // D87 (user: "their movement is too slowed"; D85: 100, was 120)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visitors") float InfluencerSpeed = 132.0f;   // D87 (D85: 108, was 135)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visitors") float SwanSpeed = 120.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visitors") float PanicSpeed = 140.0f;   // D86 (user: "run randomly for ver short time"): a brisk walk on the walk clip (top 141), no half-jog blend (D85: 270, was 340)
	/** Follow-the-leader spacing along a lane (C2: >= 2 radii + margin). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visitors") float LaneSpacing = 110.0f;   // D82: 140 and 170 tried; both stretched the film's sign queue past the sprinkler (its beat was lost). Spacing comes from the wider RVO instead.

	// ---- Content ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Content") TObjectPtr<UDataTable> Placements;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Content") TObjectPtr<UDataTable> LaneNodes;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Content") TObjectPtr<UDataTable> LaneEdges;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Content") TObjectPtr<UDataTable> Waves;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Content") TObjectPtr<UDataTable> ShowcaseWaves;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Content") FString SoundRoot = TEXT("/Game/FP/Audio");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Content") FString VfxRoot = TEXT("/Game/FP/VFX");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Content") FString MeshRoot = TEXT("/Game/FP/Meshes");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Content") FString MaterialRoot = TEXT("/Game/FP/Materials");

	const FFPDefenceTuning& Defence(EFPDefenceKind Kind) const;

	static const UFPMatchConfig* Get(const UObject* WorldContext);
};
