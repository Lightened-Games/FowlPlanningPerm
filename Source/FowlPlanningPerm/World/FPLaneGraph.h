// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Data/FPTypes.h"
#include "FPLaneGraph.generated.h"

class AFPDefence;
class UStaticMeshComponent;
class UMaterialInterface;

/** A node of the fixed lane graph (PLAN 10 #1). */
struct FFPLaneNode
{
	FName Id;
	FVector Location = FVector::ZeroVector;
	EFPLaneNodeKind Kind = EFPLaneNodeKind::Junction;
	int32 Param = 7;
	FText Label;
	TArray<int32> Edges;
};

struct FFPLaneEdge
{
	int32 A = INDEX_NONE;
	int32 B = INDEX_NONE;
	bool bBoardwalk = false;
	float Width = 260.0f;
	float Length = 0.0f;
	/** The reed screen standing on this edge (blocks it), if any. */
	TWeakObjectPtr<AFPDefence> Blocker;
	/** Signs on this edge. */
	TArray<TWeakObjectPtr<AFPDefence>> Signs;
	int32 Other(int32 N) const { return N == A ? B : A; }
};

/**
 * The fixed lane graph (D4): boardwalks and paths from three gates to three nests. Visitors route on it with Dijkstra
 * (16 nodes, cached per graph version); reed screens block an edge, signs sit on an edge, gates open and shut by route
 * phase. Deterministic by construction, so the bot and the showcase replay exactly. Also lays the walkable decks.
 */
UCLASS()
class FOWLPLANNINGPERM_API AFPLaneGraph : public AActor
{
	GENERATED_BODY()

public:
	AFPLaneGraph();

	static AFPLaneGraph* Get(const UObject* WorldContext);

	/** Deck height above the lawn (cm): flush, below the goose's step height (C2.5.15 E: continuous floor). */
	UPROPERTY(EditAnywhere, Category = "Tuning") float DeckHeight = 10.0f;
	/** Plank spacing along a boardwalk (cm; planks are 18 cm wide, so 2 cm gaps). */
	UPROPERTY(EditAnywhere, Category = "Look") float PlankPitch = 20.0f;
	/** Lane-snap distance for screens and signs (cm from the cursor to the lane centre). */
	UPROPERTY(EditAnywhere, Category = "Tuning") float SnapDistance = 260.0f;
	/** No screen or sign closer than this to a node (junction crowding, island edge). */
	UPROPERTY(EditAnywhere, Category = "Tuning") float NodeClearance = 280.0f;
	/** Draw the lanes (decks / gravel strips). */
	UPROPERTY(EditAnywhere, Category = "Tuning") bool bBuildDecks = true;

	const TArray<FFPLaneNode>& Nodes() const { return NodeList; }
	const TArray<FFPLaneEdge>& Edges() const { return EdgeList; }
	int32 FindNode(FName Id) const;
	int32 NestNode(int32 Nest) const;
	/** Changes every time a screen goes up/down or a gate opens/shuts: visitors re-plan. */
	int32 Version() const { return GraphVersion; }
	int32 Phase() const { return RoutePhase; }
	void SetPhase(int32 NewPhase);
	bool IsGateOpen(int32 Node) const;
	bool IsEdgeUsable(int32 Edge) const;
	int32 FindEdge(int32 A, int32 B) const;

	/** Shortest usable path From -> To (node indices, including both). Empty = no route. */
	bool FindPath(int32 From, int32 To, TArray<int32>& OutPath, int32 ForbidEdge = INDEX_NONE) const;
	/** Path to the nearest open gate (panic). */
	bool FindPathToGate(int32 From, TArray<int32>& OutPath) const;
	/** Path ignoring screens (to walk up to a screen and dismantle it). */
	bool FindPathIgnoringScreens(int32 From, int32 To, TArray<int32>& OutPath) const;

	/** Closest point on any lane to Point; returns the edge or INDEX_NONE if farther than MaxDist. */
	int32 ClosestEdge(const FVector& Point, float MaxDist, FVector& OutPoint, float& OutAlong) const;
	/** Edge direction A->B (unit, 2D). */
	FVector EdgeDir(int32 Edge) const;
	float DistanceToLane(const FVector& Point) const;

	void SetBlocker(int32 Edge, AFPDefence* Screen);
	void AddSign(int32 Edge, AFPDefence* Sign);
	void RemoveDefence(AFPDefence* Defence);
	const TArray<TWeakObjectPtr<AFPDefence>>& SignsOn(int32 Edge) const { return EdgeList[Edge].Signs; }
	AFPDefence* BlockerOn(int32 Edge) const { return EdgeList.IsValidIndex(Edge) ? EdgeList[Edge].Blocker.Get() : nullptr; }

protected:
	virtual void BeginPlay() override;

private:
	void Build();
	void BuildDecks();
	bool Dijkstra(int32 From, TFunctionRef<bool(int32)> IsGoal, TFunctionRef<bool(int32)> EdgeOk, TArray<int32>& OutPath) const;

	TArray<FFPLaneNode> NodeList;
	TArray<FFPLaneEdge> EdgeList;
	TMap<FName, int32> NodeIndex;
	int32 GraphVersion = 0;
	int32 RoutePhase = 0;
	bool bBuilt = false;
};
