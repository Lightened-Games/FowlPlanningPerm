// Copyright Fowl Planning Permission. All Rights Reserved.

#include "Components/FPPlacementComponent.h"
#include "World/FPDefence.h"
#include "World/FPLaneGraph.h"
#include "World/FPPark.h"
#include "World/FPNest.h"
#include "Interfaces/FPInterfaces.h"
#include "Data/FPMatchConfig.h"
#include "Feedback/FPFeedback.h"
#include "Framework/FPEventSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/GameModeBase.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "FowlPlanningPerm.h"

#define LOCTEXT_NAMESPACE "FP"

UFPPlacementComponent::UFPPlacementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UFPPlacementComponent::BeginPlay()
{
	Super::BeginPlay();
	Bread = UFPMatchConfig::Get(this)->StartBreadFor(this);
	Aim = GetOwner()->GetActorLocation() + GetOwner()->GetActorForwardVector() * 300.0f;
	BuildGhosts();
}

void UFPPlacementComponent::BuildGhosts()
{
	AActor* Owner = GetOwner();
	UMaterialInterface* GhostMat = FPFeedback::FindMaterial(this, TEXT("Ghost"));
	if (GhostMat)
	{
		GhostMID = UMaterialInstanceDynamic::Create(GhostMat, this);
	}
	const FName Names[3] = { TEXT("ReedScreen"), TEXT("ConsultSign"), TEXT("Sprinkler") };
	for (int32 I = 0; I < 3; ++I)
	{
		UStaticMeshComponent* G = NewObject<UStaticMeshComponent>(Owner, *FString::Printf(TEXT("Ghost%d"), I));
		UStaticMesh* M = FPFeedback::FindMesh(this, Names[I]);
		const FVector Ext = UFPMatchConfig::Get(this)->Defence((EFPDefenceKind)I).Footprint;
		G->SetStaticMesh(M ? M : LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		if (!M)
		{
			G->SetWorldScale3D(Ext / 50.0f);
		}
		G->SetUsingAbsoluteLocation(true);
		G->SetUsingAbsoluteRotation(true);
		G->SetUsingAbsoluteScale(true);
		G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		G->SetCastShadow(false);
		G->ComponentTags.Add(TEXT("NoCollide"));
		for (int32 S = 0; S < G->GetNumMaterials(); ++S)
		{
			if (GhostMID)
			{
				G->SetMaterial(S, GhostMID);
			}
		}
		G->SetupAttachment(Owner->GetRootComponent());
		G->RegisterComponent();
		G->SetVisibility(false);
		Owner->AddInstanceComponent(G);
		Ghosts.Add(G);
	}
	GhostRing = NewObject<UStaticMeshComponent>(Owner, TEXT("GhostRing"));
	GhostRing->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	GhostRing->SetUsingAbsoluteLocation(true);
	GhostRing->SetUsingAbsoluteRotation(true);
	GhostRing->SetUsingAbsoluteScale(true);
	GhostRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GhostRing->SetCastShadow(false);
	GhostRing->ComponentTags.Add(TEXT("NoCollide"));
	if (UMaterialInterface* RM = FPFeedback::FindMaterial(this, TEXT("RangeRing")))
	{
		RingMID = UMaterialInstanceDynamic::Create(RM, this);
		GhostRing->SetMaterial(0, RingMID);
	}
	GhostRing->SetupAttachment(Owner->GetRootComponent());
	GhostRing->RegisterComponent();
	GhostRing->SetVisibility(false);
	Owner->AddInstanceComponent(GhostRing);
}

void UFPPlacementComponent::AddBread(int32 Amount, const FVector& At)
{
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const int32 Before = Bread;
	Bread = FMath::Clamp(Bread + Amount, 0, C->BreadCap);
	const int32 Delta = Bread - Before;
	if (Delta > 0)
	{
		if (IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode()))
		{
			M->FP_CountStat(TEXT("Bread"), Delta);
		}
	}
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnBread.Broadcast(Bread, Delta);
	}
}

void UFPPlacementComponent::Select(EFPDefenceKind Kind)
{
	if (Selected != Kind)
	{
		Selected = Kind;
		if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
		{
			E->OnSelected.Broadcast(Kind);
		}
	}
}

void UFPPlacementComponent::Cycle(int32 Direction)
{
	const IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode());
	int32 K = (int32)Selected;
	for (int32 Tries = 0; Tries < 3; ++Tries)
	{
		K = (K + (Direction >= 0 ? 1 : 2)) % 3;
		if (!M || M->FP_IsUnlocked((EFPDefenceKind)K))
		{
			Select((EFPDefenceKind)K);
			return;
		}
	}
}

int32 UFPPlacementComponent::CountPlaced(EFPDefenceKind Kind) const
{
	int32 N = 0;
	for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
	{
		N += (!It->IsRemoved() && It->GetKind() == Kind) ? 1 : 0;
	}
	return N;
}

bool UFPPlacementComponent::CanPlace(EFPDefenceKind Kind, const FVector& Point, FVector* OutSnapped, FText* OutWhy, int32* OutEdge, FVector* OutDir) const
{
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const FFPDefenceTuning& T = C->Defence(Kind);
	const IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode());
	const AFPLaneGraph* G = AFPLaneGraph::Get(this);
	FVector Snap = Point;
	FVector Dir = FVector::ForwardVector;
	int32 Edge = INDEX_NONE;
	auto Fail = [&](const FText& Why)
	{
		if (OutWhy) { *OutWhy = Why; }
		if (OutSnapped) { *OutSnapped = Snap; }
		if (OutEdge) { *OutEdge = Edge; }
		if (OutDir) { *OutDir = Dir; }
		return false;
	};
	if (T.bOnLane && G)
	{
		float Along = 0.0f;
		FVector OnLane;
		Edge = G->ClosestEdge(Point, G->SnapDistance, OnLane, Along);
		if (Edge == INDEX_NONE)
		{
			return Fail(LOCTEXT("NeedLane", "ON A PATH"));
		}
		const FFPLaneEdge& E = G->Edges()[Edge];
		Dir = G->EdgeDir(Edge);
		// Keep junctions and island landings clear.
		const FFPLaneNode& NA = G->Nodes()[E.A];
		const FFPLaneNode& NB = G->Nodes()[E.B];
		const float ClearA = NA.Kind == EFPLaneNodeKind::Nest ? C->IslandRadius + 60.0f : G->NodeClearance;
		const float ClearB = NB.Kind == EFPLaneNodeKind::Nest ? C->IslandRadius + 60.0f : G->NodeClearance;
		Along = FMath::Clamp(Along, ClearA, FMath::Max(ClearA, E.Length - ClearB));
		OnLane = NA.Location * FVector(1, 1, 0) + Dir * Along;
		if (E.Length < ClearA + ClearB)
		{
			return Fail(LOCTEXT("TooShort", "NO ROOM"));
		}
		if (Kind == EFPDefenceKind::Sign)
		{
			// Signs stand beside the lane, on the side nearer the cursor, clear of both walking lines.
			const FVector Right = FVector::CrossProduct(FVector::UpVector, Dir);
			const float SideSign = FVector::DotProduct(Point - OnLane, Right) >= 0.0f ? 1.0f : -1.0f;
			Snap = OnLane + Right * SideSign * (E.Width * 0.5f + 34.0f);
		}
		else
		{
			Snap = OnLane;
		}
		if (Kind == EFPDefenceKind::Screen && E.Blocker.IsValid())
		{
			return Fail(LOCTEXT("Already", "ALREADY SCREENED"));
		}
	}
	else
	{
		Snap = Point;
		if (AFPPark::IsWater(this, Point))
		{
			return Fail(LOCTEXT("Water", "NOT IN THE WATER"));
		}
		if (G && G->DistanceToLane(Point) < 150.0f)
		{
			return Fail(LOCTEXT("OffPath", "OFF THE PATH"));
		}
	}
	Snap.Z = 0.0f;
	for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), Snap) < C->IslandRadius + 30.0f)
		{
			return Fail(LOCTEXT("Island", "NOT ON A NEST"));
		}
	}
	if (FVector::Dist2D(GetOwner()->GetActorLocation(), Snap) > C->PlaceRange)
	{
		return Fail(LOCTEXT("Far", "TOO FAR"));
	}
	if (M && !M->FP_IsUnlocked(Kind))
	{
		return Fail(LOCTEXT("Locked", "NOT YET"));
	}
	if (CountPlaced(Kind) >= T.MaxPlaced)
	{
		return Fail(LOCTEXT("Max", "ALL IN USE"));
	}
	// Nothing spawns into a body or a prop (C2): the footprint, lifted clear of the flush decks, must be empty.
	const FQuat Q = FRotator(0.0f, Dir.Rotation().Yaw, 0.0f).Quaternion();
	FCollisionQueryParams QP(SCENE_QUERY_STAT(FPPlace), false, nullptr);
	const FVector Centre = Snap + FVector(0, 0, T.Footprint.Z + 16.0f);
	TArray<FOverlapResult> Hits;
	if (GetWorld()->OverlapMultiByChannel(Hits, Centre, Q, ECC_Pawn, FCollisionShape::MakeBox(T.Footprint + FVector(6.0f, 6.0f, -2.0f)), QP))
	{
		for (const FOverlapResult& H : Hits)
		{
			if (H.GetComponent() && H.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
			{
				LastBlocker = GetNameSafe(H.GetActor()) + TEXT(".") + GetNameSafe(H.GetComponent());
				return Fail(LOCTEXT("Blocked", "NO SPACE"));
			}
		}
	}
	if (Bread < T.Cost)
	{
		return Fail(FText::Format(LOCTEXT("Bread", "NEEDS {0} BREAD"), FText::AsNumber(T.Cost)));
	}
	if (OutWhy) { *OutWhy = FText::GetEmpty(); }
	if (OutSnapped) { *OutSnapped = Snap; }
	if (OutEdge) { *OutEdge = Edge; }
	if (OutDir) { *OutDir = Dir; }
	return true;
}

bool UFPPlacementComponent::Place()
{
	FVector Snap = Aim;
	FText Why;
	int32 Edge = INDEX_NONE;
	FVector Dir;
	UFPEventSubsystem* E = UFPEventSubsystem::Get(this);
	if (!CanPlace(Selected, Aim, &Snap, &Why, &Edge, &Dir))
	{
		DeniedFlash = 0.4f;
		UE_LOG(LogFP, Log, TEXT("[FP] Place denied: %s %s (%s)"), *UEnum::GetValueAsString(Selected), *Why.ToString(), *LastBlocker);
		LastBlocker.Reset();
		if (E)
		{
			E->OnPlaceDenied.Broadcast(Selected, Why);
		}
		return false;
	}
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const FFPDefenceTuning& T = C->Defence(Selected);
	// Stand on whatever is underneath (deck top or lawn). The footprint was already proven clear of bodies and props by
	// CanPlace's own overlap test (lifted over the flush decks), so the spawn itself always goes ahead.
	float Floor = 0.0f;
	{
		FHitResult Hit;
		FCollisionQueryParams FQ(SCENE_QUERY_STAT(FPPlaceFloor), false, GetOwner());
		if (GetWorld()->LineTraceSingleByChannel(Hit, Snap + FVector(0, 0, 200.0f), Snap - FVector(0, 0, 50.0f), ECC_WorldStatic, FQ))
		{
			Floor = Hit.ImpactPoint.Z;
		}
	}
	const FTransform X(FRotator(0.0f, Dir.Rotation().Yaw, 0.0f), FVector(Snap.X, Snap.Y, Floor + T.Footprint.Z + 0.5f));
	AFPDefence* D = GetWorld()->SpawnActorDeferred<AFPDefence>(AFPDefence::StaticClass(), X, GetOwner(), nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!D)
	{
		UE_LOG(LogFP, Warning, TEXT("[FP] Place failed to spawn at %s"), *Snap.ToCompactString());
		return false;
	}
	D->Init(Selected, Edge, Dir);
	D->FinishSpawning(X);
	if (!IsValid(D))
	{
		return false;
	}
	AddBread(-T.Cost, Snap);
	if (IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode()))
	{
		M->FP_CountStat(TEXT("Placed"), 1);
	}
	UE_LOG(LogFP, Log, TEXT("[FP] Placed %s at %s edge %d (bread %d) agenda=%.1f"), *UEnum::GetValueAsString(Selected), *Snap.ToCompactString(), Edge, Bread,
		GetWorld()->GetAuthGameMode() && Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode()) ? Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode())->FP_Agenda() : -1.0f);
	if (E)
	{
		E->OnDefencePlaced.Broadcast(Selected, Snap);
	}
	return true;
}

AFPDefence* UFPPlacementComponent::NearestOwnSign(const FVector& Point, float MaxDist) const
{
	AFPDefence* Best = nullptr;
	float BestD = MaxDist;
	for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
	{
		if (!It->IsRemoved() && It->GetKind() == EFPDefenceKind::Sign)
		{
			const float D = FVector::Dist2D(It->GetActorLocation(), Point);
			if (D < BestD)
			{
				BestD = D;
				Best = *It;
			}
		}
	}
	return Best;
}

bool UFPPlacementComponent::TearUp(AFPDefence* Sign)
{
	if (!Sign || Sign->IsRemoved())
	{
		return false;
	}
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const int32 Refund = FMath::FloorToInt(C->Sign.Cost * C->SignRefundShare);
	const FVector At = Sign->GetActorLocation();
	Sign->Remove(EFPLossReason::Torn);
	AddBread(Refund, At);
	UE_LOG(LogFP, Log, TEXT("[FP] Tore up a sign at %s: +%d bread"), *At.ToCompactString(), Refund);
	return true;
}

void UFPPlacementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	DeniedFlash = FMath::Max(0.0f, DeniedFlash - DeltaTime);
	const IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode());
	const bool bShow = bGhost && M && M->FP_State() == EFPMatchState::Active && M->FP_IsUnlocked(Selected);
	FVector Snap = Aim;
	FText Why;
	FVector Dir = FVector::ForwardVector;
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	// Out of reach: the ghost stays on the reach circle around the goose, shows invalid, and the reach ring appears.
	const FVector Me = GetOwner()->GetActorLocation();
	const bool bFar = FVector::Dist2D(Aim, Me) > C->PlaceRange;
	FVector GhostAim = Aim;
	if (bFar)
	{
		const FVector Off = ((Aim - Me) * FVector(1, 1, 0)).GetClampedToMaxSize(C->PlaceRange - 10.0f);
		GhostAim = FVector(Me.X + Off.X, Me.Y + Off.Y, Aim.Z);
	}
	const bool bCan = bShow && CanPlace(Selected, GhostAim, &Snap, &Why, nullptr, &Dir);
	const bool bOk = bCan && !bFar;
	// Never draw the preview through the goose (user 2026-11-22 frame: the red preview post stood inside the goose):
	// when the snapped spot overlaps the goose's own body, hide it until the aim moves off.
	const FVector Foot = C->Defence(Selected).Footprint;
	const bool bOnGoose = FVector::Dist2D(Snap, Me) < FMath::Max(Foot.X, Foot.Y) + 55.0f;
	for (int32 I = 0; I < Ghosts.Num(); ++I)
	{
		const bool bThis = bShow && I == (int32)Selected && !bOnGoose;
		Ghosts[I]->SetVisibility(bThis);
		if (bThis)
		{
			const FVector Ext = C->Defence(Selected).Footprint;
			const bool bMesh = Ghosts[I]->GetStaticMesh() && Ghosts[I]->GetStaticMesh()->GetName() != TEXT("Cube");
			Ghosts[I]->SetWorldLocationAndRotation(Snap + FVector(0, 0, bMesh ? 6.0f : Ext.Z + 6.0f), FRotator(0.0f, Dir.Rotation().Yaw, 0.0f));
		}
	}
	if (GhostMID)
	{
		GhostMID->SetScalarParameterValue(TEXT("Valid"), bOk ? 1.0f : 0.0f);
		GhostMID->SetScalarParameterValue(TEXT("Pulse"), DeniedFlash > 0.0f ? 1.0f : 0.0f);
	}
	// Range ring while placing a sprinkler (trigger radius) or a sign near a sprinkler (flood radius).
	const bool bRing = bShow && !bOnGoose && (Selected == EFPDefenceKind::Sprinkler || bFar);
	GhostRing->SetVisibility(bRing);
	if (bRing && bFar)
	{
		GhostRing->SetWorldLocation(FVector(Me.X, Me.Y, Snap.Z + 4.0f));
		GhostRing->SetWorldScale3D(FVector(C->PlaceRange / 50.0f, C->PlaceRange / 50.0f, 0.02f));
		if (RingMID)
		{
			RingMID->SetScalarParameterValue(TEXT("Opacity"), 0.5f);
		}
	}
	else if (bRing)
	{
		const float R = C->SprinklerFloodRadius;
		GhostRing->SetWorldLocation(Snap + FVector(0, 0, 4.0f));
		GhostRing->SetWorldScale3D(FVector(R / 50.0f, R / 50.0f, 0.02f));
		if (RingMID)
		{
			RingMID->SetScalarParameterValue(TEXT("Opacity"), 0.35f);
		}
	}
}

#undef LOCTEXT_NAMESPACE

