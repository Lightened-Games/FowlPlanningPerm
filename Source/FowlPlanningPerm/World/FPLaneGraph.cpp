// Copyright Fowl Planning Permission. All Rights Reserved.

#include "World/FPLaneGraph.h"
#include "World/FPDefence.h"
#include "Data/FPMatchConfig.h"
#include "Feedback/FPFeedback.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FowlPlanningPerm.h"

AFPLaneGraph::AFPLaneGraph()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
	Tags.Add(TEXT("FP.Lanes"));
}

AFPLaneGraph* AFPLaneGraph::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AFPLaneGraph> It(const_cast<UWorld*>(World)); It; ++It)
	{
		It->Build();
		return *It;
	}
	return nullptr;
}

void AFPLaneGraph::BeginPlay()
{
	Super::BeginPlay();
	Build();
	if (bBuildDecks)
	{
		BuildDecks();
	}
}

void AFPLaneGraph::Build()
{
	if (bBuilt)
	{
		return;
	}
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	if (!C || !C->LaneNodes || !C->LaneEdges)
	{
		return;
	}
	bBuilt = true;
	C->LaneNodes->ForeachRow<FFPLaneNodeRow>(TEXT("FPLanes"), [this](const FName& Key, const FFPLaneNodeRow& Row)
	{
		FFPLaneNode N;
		N.Id = Key;
		N.Location = Row.Location;
		N.Kind = Row.Kind;
		N.Param = Row.Param;
		N.Label = Row.Label;
		NodeIndex.Add(Key, NodeList.Add(N));
	});
	C->LaneEdges->ForeachRow<FFPLaneEdgeRow>(TEXT("FPLanes"), [this](const FName& Key, const FFPLaneEdgeRow& Row)
	{
		const int32* A = NodeIndex.Find(Row.A);
		const int32* B = NodeIndex.Find(Row.B);
		if (!A || !B)
		{
			UE_LOG(LogFP, Error, TEXT("[FP] Lane %s: unknown node %s/%s"), *Key.ToString(), *Row.A.ToString(), *Row.B.ToString());
			return;
		}
		FFPLaneEdge E;
		E.A = *A;
		E.B = *B;
		E.bBoardwalk = Row.bBoardwalk;
		E.Width = Row.Width;
		E.Length = FVector::Dist2D(NodeList[*A].Location, NodeList[*B].Location);
		const int32 Idx = EdgeList.Add(E);
		NodeList[*A].Edges.Add(Idx);
		NodeList[*B].Edges.Add(Idx);
	});
	UE_LOG(LogFP, Log, TEXT("[FP] Lane graph: %d nodes, %d edges"), NodeList.Num(), EdgeList.Num());
}

void AFPLaneGraph::BuildDecks()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Deck = FPFeedback::FindMaterial(this, TEXT("Boardwalk"));
	UMaterialInterface* Gravel = FPFeedback::FindMaterial(this, TEXT("Gravel"));
	UMaterialInterface* Joist = FPFeedback::FindMaterial(this, TEXT("Cattail"));
	UStaticMesh* PlankMesh = FPFeedback::FindMesh(this, TEXT("Plank"));
	UInstancedStaticMeshComponent* Planks = nullptr;
	if (PlankMesh)
	{
		Planks = NewObject<UInstancedStaticMeshComponent>(this, TEXT("DeckPlanks"));
		Planks->SetStaticMesh(PlankMesh);
		Planks->SetupAttachment(RootComponent);
		Planks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Planks->SetCanEverAffectNavigation(false);
		Planks->ComponentTags.Add(TEXT("NoCollide"));
		Planks->RegisterComponent();
		AddInstanceComponent(Planks);
	}
	int32 Built = 0;
	for (int32 I = 0; I < EdgeList.Num(); ++I)
	{
		const FFPLaneEdge& E = EdgeList[I];
		FVector A = NodeList[E.A].Location;
		FVector B = NodeList[E.B].Location;
		const FVector Dir = (B - A).GetSafeNormal2D();
		float Len = E.Length + E.Width * 0.5f;
		if (E.bBoardwalk)
		{
			// A boardwalk starts at the shore path's edge and ends on the island (never over the gravel or the lawn).
			const bool bANest = NodeList[E.A].Kind == EFPLaneNodeKind::Nest;
			const float IslandR = UFPMatchConfig::Get(this)->IslandRadius;
			const float InA = bANest ? IslandR - 60.0f : E.Width * 0.5f;
			const float InB = bANest ? E.Width * 0.5f : IslandR - 60.0f;
			A += Dir * InA;
			B -= Dir * InB;
			Len = FVector::Dist2D(A, B);
		}
		const FVector Mid = (A + B) * 0.5f;
		const float Yaw = (B - A).Rotation().Yaw;
		UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Lane_%02d"), I));
		M->SetMobility(EComponentMobility::Static);
		M->SetStaticMesh(Cube);
		M->SetupAttachment(RootComponent);
		const float H = E.bBoardwalk ? DeckHeight : 2.0f;
		M->SetWorldLocationAndRotation(FVector(Mid.X, Mid.Y, H * 0.5f - (E.bBoardwalk ? 0.0f : 1.0f)), FRotator(0.0f, Yaw, 0.0f));
		M->SetWorldScale3D(FVector(Len / 100.0f, E.Width / 100.0f, H / 100.0f));
		// Boardwalks: the slab is the dark joist layer and the walk surface; bevelled planks sit flush on top (visual only).
		UMaterialInterface* Mat = E.bBoardwalk ? (Planks && Joist ? Joist : Deck) : Gravel;
		if (Mat)
		{
			M->SetMaterial(0, Mat);
		}
		if (E.bBoardwalk && Planks)
		{
			const int32 Count = FMath::Max(1, FMath::FloorToInt(Len / PlankPitch));
			const float Start = -0.5f * (Count - 1) * PlankPitch;
			for (int32 K = 0; K < Count; ++K)
			{
				const FVector At = FVector(Mid.X, Mid.Y, H + 0.6f) + Dir * (Start + K * PlankPitch);
				// Tiny per-plank yaw / height jitter so the run reads hand-laid.
				const float J = FMath::Frac(FMath::Sin(K * 12.9898f + I * 78.233f) * 43758.5453f) - 0.5f;
				Planks->AddInstance(FTransform(FRotator(0.0f, Yaw + J * 1.2f, 0.0f), At + FVector(0, 0, J * 0.6f), FVector(1.0f, (E.Width - 6.0f) / 100.0f, 1.0f)), true);
			}
		}
		// Walkable, flush (below the step height), never snags (C2.5.15 E). Cameras ignore it.
		M->SetCollisionProfileName(TEXT("BlockAll"));
		M->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		M->SetCanEverAffectNavigation(false);
		M->CanCharacterStepUpOn = ECB_Yes;
		M->ComponentTags.Add(E.bBoardwalk ? TEXT("FP.Deck") : TEXT("FP.Path"));
		M->RegisterComponent();
		AddInstanceComponent(M);
		++Built;
	}
	UE_LOG(LogFP, Log, TEXT("[FP] Lanes laid: %d strips"), Built);
}

int32 AFPLaneGraph::FindNode(FName Id) const
{
	const int32* I = NodeIndex.Find(Id);
	return I ? *I : INDEX_NONE;
}

int32 AFPLaneGraph::NestNode(int32 Nest) const
{
	for (int32 I = 0; I < NodeList.Num(); ++I)
	{
		if (NodeList[I].Kind == EFPLaneNodeKind::Nest && NodeList[I].Param == Nest)
		{
			return I;
		}
	}
	return INDEX_NONE;
}

void AFPLaneGraph::SetPhase(int32 NewPhase)
{
	if (NewPhase != RoutePhase)
	{
		RoutePhase = NewPhase;
		++GraphVersion;
	}
}

bool AFPLaneGraph::IsGateOpen(int32 Node) const
{
	if (!NodeList.IsValidIndex(Node) || NodeList[Node].Kind != EFPLaneNodeKind::Gate)
	{
		return true;
	}
	return (NodeList[Node].Param & (1 << FMath::Clamp(RoutePhase, 0, 2))) != 0;
}

bool AFPLaneGraph::IsEdgeUsable(int32 Edge) const
{
	if (!EdgeList.IsValidIndex(Edge))
	{
		return false;
	}
	const FFPLaneEdge& E = EdgeList[Edge];
	return !E.Blocker.IsValid() && IsGateOpen(E.A) && IsGateOpen(E.B);
}

int32 AFPLaneGraph::FindEdge(int32 A, int32 B) const
{
	if (!NodeList.IsValidIndex(A))
	{
		return INDEX_NONE;
	}
	for (int32 E : NodeList[A].Edges)
	{
		if (EdgeList[E].Other(A) == B)
		{
			return E;
		}
	}
	return INDEX_NONE;
}

bool AFPLaneGraph::Dijkstra(int32 From, TFunctionRef<bool(int32)> IsGoal, TFunctionRef<bool(int32)> EdgeOk, TArray<int32>& OutPath) const
{
	OutPath.Reset();
	if (!NodeList.IsValidIndex(From))
	{
		return false;
	}
	TArray<float> Dist;
	TArray<int32> Prev;
	TArray<bool> Done;
	Dist.Init(TNumericLimits<float>::Max(), NodeList.Num());
	Prev.Init(INDEX_NONE, NodeList.Num());
	Done.Init(false, NodeList.Num());
	Dist[From] = 0.0f;
	for (;;)
	{
		int32 Best = INDEX_NONE;
		for (int32 I = 0; I < NodeList.Num(); ++I)
		{
			if (!Done[I] && Dist[I] < TNumericLimits<float>::Max() && (Best == INDEX_NONE || Dist[I] < Dist[Best]))
			{
				Best = I;
			}
		}
		if (Best == INDEX_NONE)
		{
			return false;
		}
		if (IsGoal(Best))
		{
			for (int32 N = Best; N != INDEX_NONE; N = Prev[N])
			{
				OutPath.Insert(N, 0);
			}
			return true;
		}
		Done[Best] = true;
		for (int32 E : NodeList[Best].Edges)
		{
			if (!EdgeOk(E))
			{
				continue;
			}
			const int32 O = EdgeList[E].Other(Best);
			// Signs make a lane a little "longer" for nobody: visitors don't know about them (they queue when they get there).
			const float D = Dist[Best] + EdgeList[E].Length;
			if (D < Dist[O])
			{
				Dist[O] = D;
				Prev[O] = Best;
			}
		}
	}
}

bool AFPLaneGraph::FindPath(int32 From, int32 To, TArray<int32>& OutPath, int32 ForbidEdge) const
{
	return Dijkstra(From, [To](int32 N) { return N == To; }, [this, ForbidEdge](int32 E) { return E != ForbidEdge && IsEdgeUsable(E); }, OutPath);
}

bool AFPLaneGraph::FindPathToGate(int32 From, TArray<int32>& OutPath) const
{
	// Panicking visitors run for any gate (even a shut one lets people out); screens still stop them.
	return Dijkstra(From, [this](int32 N) { return NodeList[N].Kind == EFPLaneNodeKind::Gate; },
		[this](int32 E) { return !EdgeList[E].Blocker.IsValid(); }, OutPath);
}

bool AFPLaneGraph::FindPathIgnoringScreens(int32 From, int32 To, TArray<int32>& OutPath) const
{
	return Dijkstra(From, [To](int32 N) { return N == To; },
		[this](int32 E) { return IsGateOpen(EdgeList[E].A) && IsGateOpen(EdgeList[E].B); }, OutPath);
}

int32 AFPLaneGraph::ClosestEdge(const FVector& Point, float MaxDist, FVector& OutPoint, float& OutAlong) const
{
	int32 Best = INDEX_NONE;
	float BestD = MaxDist;
	for (int32 I = 0; I < EdgeList.Num(); ++I)
	{
		const FVector A = NodeList[EdgeList[I].A].Location * FVector(1, 1, 0);
		const FVector B = NodeList[EdgeList[I].B].Location * FVector(1, 1, 0);
		const FVector P = FMath::ClosestPointOnSegment(Point * FVector(1, 1, 0), A, B);
		const float D = FVector::Dist2D(P, Point);
		if (D <= BestD)
		{
			BestD = D;
			Best = I;
			OutPoint = P;
			OutAlong = FVector::Dist2D(A, P);
		}
	}
	return Best;
}

FVector AFPLaneGraph::EdgeDir(int32 Edge) const
{
	if (!EdgeList.IsValidIndex(Edge))
	{
		return FVector::ForwardVector;
	}
	return ((NodeList[EdgeList[Edge].B].Location - NodeList[EdgeList[Edge].A].Location) * FVector(1, 1, 0)).GetSafeNormal();
}

float AFPLaneGraph::DistanceToLane(const FVector& Point) const
{
	FVector P;
	float Along = 0.0f;
	return ClosestEdge(Point, 1.0e7f, P, Along) == INDEX_NONE ? 1.0e7f : FVector::Dist2D(P, Point);
}

void AFPLaneGraph::SetBlocker(int32 Edge, AFPDefence* Screen)
{
	if (EdgeList.IsValidIndex(Edge))
	{
		EdgeList[Edge].Blocker = Screen;
		++GraphVersion;
	}
}

void AFPLaneGraph::AddSign(int32 Edge, AFPDefence* Sign)
{
	if (EdgeList.IsValidIndex(Edge))
	{
		EdgeList[Edge].Signs.Add(Sign);
	}
}

void AFPLaneGraph::RemoveDefence(AFPDefence* Defence)
{
	for (FFPLaneEdge& E : EdgeList)
	{
		if (E.Blocker.Get() == Defence)
		{
			E.Blocker = nullptr;
			++GraphVersion;
		}
		E.Signs.RemoveAll([Defence](const TWeakObjectPtr<AFPDefence>& S) { return !S.IsValid() || S.Get() == Defence; });
	}
}
