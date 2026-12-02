// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "FPTypes.generated.h"

class UStaticMesh;
class UMaterialInterface;

UENUM(BlueprintType)
enum class EFPMatchState : uint8
{
	Ready,
	Active,
	Victory,
	Defeat
};

UENUM(BlueprintType)
enum class EFPDefeatReason : uint8
{
	None,
	/** All three nests enclosed: the lagoon opens. */
	AllFenced
};

/** The three defences the goose buys with bread (PLAN 4 rule 2). */
UENUM(BlueprintType)
enum class EFPDefenceKind : uint8
{
	Screen,
	Sign,
	Sprinkler
};

UENUM(BlueprintType)
enum class EFPVisitorKind : uint8
{
	Surveyor,
	Influencer,
	Swan
};

/** Why a defence went away (HUD, stats, juice). */
UENUM(BlueprintType)
enum class EFPLossReason : uint8
{
	Torn,
	Flooded,
	Swan,
	Dismantled,
	Empty
};

UENUM(BlueprintType)
enum class EFPLaneNodeKind : uint8
{
	Junction,
	Gate,
	Nest
};

/** One node of the fixed lane graph (Tools/data/nodes.csv, PLAN 8 + D4). */
USTRUCT(BlueprintType)
struct FFPLaneNodeRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lane") EFPLaneNodeKind Kind = EFPLaneNodeKind::Junction;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lane") FVector Location = FVector::ZeroVector;
	/** Gates: phases (bit 0 = 0-50 s, bit 1 = 50-100 s, bit 2 = 100 s+) the gate is open in. Nests: nest index 0-2. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lane") int32 Param = 7;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lane") FText Label;
};

/** One lane (Tools/data/edges.csv): a straight boardwalk or path between two nodes. */
USTRUCT(BlueprintType)
struct FFPLaneEdgeRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lane") FName A;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lane") FName B;
	/** Boardwalk over water (built as a deck) or a gravel path. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lane") bool bBoardwalk = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lane") float Width = 260.0f;
};

/** One wave group (Tools/data/waves*.csv): at AtSeconds of the agenda, Count visitors of Kind leave Gate for Nest. */
USTRUCT(BlueprintType)
struct FFPWaveRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave") float AtSeconds = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave") FName Gate;
	/** Target nest index 0-2 (-1 = the least-fenced free nest). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave") int32 Nest = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave") int32 Count = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave") EFPVisitorKind Kind = EFPVisitorKind::Surveyor;
};

/** What a park placement row builds (Tools/data/placements.csv). */
UENUM(BlueprintType)
enum class EFPPlacementKind : uint8
{
	/** Static mesh prop (Mesh empty = engine cube sized by Scale in metres). */
	Prop,
	/** Same, but dressing the player passes through (reeds, flowers): no collision, tagged NoCollide. */
	Soft,
	/** Point light; Param = "intensity;temperatureK;radius". */
	Light,
	/** The pond water surface box (Scale = metres). */
	Water,
	/** A nest island: Param = nest index; Scale.X = radius in metres. */
	Nest,
	/** Instanced scatter: Param = "count;radius;seed" around Location. */
	Scatter,
	/** World text board: Param = text. */
	Board,
	/** A smug duck paddling a loop on the pond: Param = "radius;speed" (life layer). */
	Duck
};

USTRUCT(BlueprintType)
struct FFPPlacementRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement") EFPPlacementKind Kind = EFPPlacementKind::Prop;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement") FVector Location = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement") float Yaw = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement") FVector Scale = FVector(1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement") bool bCollide = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement") TSoftObjectPtr<UStaticMesh> Mesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement") TSoftObjectPtr<UMaterialInterface> Material;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement") FString Param;
};

/** Per-defence numbers (PLAN 5; provisional, C8). */
USTRUCT(BlueprintType)
struct FFPDefenceTuning
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") int32 Cost = 5;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") int32 MaxPlaced = 3;
	/** Footprint half extents for the overlap test (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") FVector Footprint = FVector(30.0f, 130.0f, 80.0f);
	/** Screens and signs snap onto a lane; sprinklers sit on free ground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") bool bOnLane = true;
	/** Seconds into the agenda the defence unlocks (PLAN 6: teach one at a time). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float UnlockAt = 0.0f;
};
