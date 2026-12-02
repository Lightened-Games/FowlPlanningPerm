// Copyright Fowl Planning Permission. All Rights Reserved.

#include "Framework/FPAutoplayComponent.h"
#include "Framework/FPEventSubsystem.h"
#include "World/FPVisitor.h"
#include "World/FPNest.h"
#include "World/FPDefence.h"
#include "World/FPBreadCrumb.h"
#include "World/FPLaneGraph.h"
#include "World/FPPark.h"
#include "Components/FPPlacementComponent.h"
#include "Data/FPMatchConfig.h"
#include "Interfaces/FPInterfaces.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "FowlPlanningPerm.h"
#include "FactoryKit/FactoryFlowSubsystem.h"

UFPAutoplayComponent::UFPAutoplayComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	bAutoActivate = false;
}

void UFPAutoplayComponent::Activate(bool bReset)
{
	Super::Activate(bReset);
	FString S;
	Style = EFPBotStyle::Good;
	if (FParse::Value(FCommandLine::Get(), TEXT("FPStyle="), S))
	{
		Style = S.Equals(TEXT("Nearest"), ESearchCase::IgnoreCase) ? EFPBotStyle::Nearest
			: S.Equals(TEXT("PlaceOnly"), ESearchCase::IgnoreCase) ? EFPBotStyle::PlaceOnly
			: S.Equals(TEXT("Idle"), ESearchCase::IgnoreCase) ? EFPBotStyle::Idle : EFPBotStyle::Good;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("FPDefeat")))
	{
		Style = EFPBotStyle::Defeat;
	}
	bShowcase = FParse::Param(FCommandLine::Get(), TEXT("FPShowcase"));
	ShowBeats.Reset();
	if (bShowcase)
	{
		// Agenda seconds (the showcase agenda runs x2.5): every rule lands on film as a natural play.
		for (const TPair<float, int32>& B : { TPair<float, int32>(12.0f, 4), TPair<float, int32>(21.0f, 0), TPair<float, int32>(34.0f, 2), TPair<float, int32>(44.0f, 1), TPair<float, int32>(53.0f, 3) })
		{
			FShowBeat Beat;
			Beat.At = B.Key;
			Beat.Kind = B.Value;
			ShowBeats.Add(Beat);
		}
	}
	bBotActive = true;
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnRouteChanged.AddUniqueDynamic(this, &UFPAutoplayComponent::HandleRoute);
	}
	UE_LOG(LogFP, Log, TEXT("[FP] Bot active: style %d, showcase=%d"), (int32)Style, bShowcase ? 1 : 0);
}

APawn* UFPAutoplayComponent::Pawn() const
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	return PC ? PC->GetPawn() : nullptr;
}

IFPPlayerInput* UFPAutoplayComponent::Avatar() const
{
	return Cast<IFPPlayerInput>(Pawn());
}

void UFPAutoplayComponent::HandleRoute(int32 Phase, FVector Focus)
{
	if (Phase == 1)
	{
		bRouteChanged = true;
	}
}

void UFPAutoplayComponent::Steer(const FVector& To, float Scale)
{
	IFPPlayerInput* A = Avatar();
	const APawn* P = Pawn();
	if (!A || !P)
	{
		return;
	}
	const FVector Me = P->GetActorLocation();
	FVector Dir = ((To - Me) * FVector(1, 1, 0)).GetSafeNormal();
	// Look ahead like a player would: sweep the goose's body along the wanted heading; if a solid prop (rock, reeds,
	// bench) is in the way, turn to the nearest clear heading and keep that side while the obstacle lasts, so the
	// goose walks round it instead of nudging into it or dithering left-right.
	UWorld* W = GetWorld();
	const float Look = FMath::Min(180.0f, FVector::Dist2D(To, Me));
	if (W && Look > 45.0f && !Dir.IsNearlyZero())
	{
		const UCapsuleComponent* Cap = P->FindComponentByClass<UCapsuleComponent>();
		const float R = Cap ? Cap->GetScaledCapsuleRadius() : 35.0f;
		const float HH = Cap ? Cap->GetScaledCapsuleHalfHeight() : 40.0f;
		const FVector Start = Me + FVector(0.0f, 0.0f, HH * 0.35f);   // lifted clear of the ground and the bank lip
		const FCollisionShape Shape = FCollisionShape::MakeCapsule(R * 0.9f, FMath::Max(HH * 0.6f, R));
		FCollisionQueryParams Q(SCENE_QUERY_STAT(FPBotAvoid), false, P);
		const FCollisionObjectQueryParams O(ECC_WorldStatic);
		auto Clear = [&](const FVector& D)
		{
			TArray<FHitResult> Hits;
			W->SweepMultiByObjectType(Hits, Start, Start + D * Look, FQuat::Identity, O, Shape, Q);
			for (const FHitResult& H : Hits)
			{
				// Floors, decks and gentle banks are walkable (normal up); only upright faces block.
				if (!H.bStartPenetrating && H.ImpactNormal.Z < 0.6f) { return false; }
			}
			return true;
		};
		if (!Clear(Dir))
		{
			if (AvoidHold <= 0.0f)
			{
				// Pick the side that clears with the smaller turn (a fresh obstacle); otherwise keep the last side.
				AvoidSign = 1.0f;
				for (float Ang = 20.0f; Ang <= 120.0f; Ang += 20.0f)
				{
					if (Clear(Dir.RotateAngleAxis(Ang, FVector::UpVector))) { AvoidSign = 1.0f; break; }
					if (Clear(Dir.RotateAngleAxis(-Ang, FVector::UpVector))) { AvoidSign = -1.0f; break; }
				}
			}
			for (float Ang = 20.0f; Ang <= 140.0f; Ang += 20.0f)
			{
				const FVector D2 = Dir.RotateAngleAxis(Ang * AvoidSign, FVector::UpVector);
				if (Clear(D2)) { Dir = D2; break; }
			}
			AvoidHold = 0.6f;
		}
	}
	if (SidestepLeft > 0.0f)
	{
		Dir = Dir.RotateAngleAxis(100.0f * AvoidSign, FVector::UpVector);   // fallback when still stuck: the same side
	}
	// D87 (user: "people still got stuck to the goose"): like a player, never walk into a person. Anyone inside 1.8 m in
	// front bends the heading off to the side away from them, and inside 1.3 m the goose all but stops.
	if (W)
	{
		FVector Off = FVector::ZeroVector;
		for (TActorIterator<AFPVisitor> It(W); It; ++It)
		{
			if (It->FP_Kind() == EFPVisitorKind::Swan)
			{
				continue;
			}
			const FVector D = (It->GetActorLocation() - Me) * FVector(1, 1, 0);
			const float Dd = D.Size();
			const float Front = Dd > 1.0f ? FVector::DotProduct(D / Dd, Dir) : 1.0f;
			if (Dd < 180.0f && Front > 0.2f)
			{
				FVector Side = FVector::CrossProduct(FVector::UpVector, Dir);
				Side = FVector::DotProduct(Side, D) > 0.0f ? -Side : Side;
				Off += Side * (1.0f - Dd / 180.0f) * 2.5f;
				if (Dd < 130.0f)
				{
					Scale = FMath::Min(Scale, 0.1f);
				}
			}
		}
		if (!Off.IsNearlyZero())
		{
			Dir = (Dir + Off).GetSafeNormal();
		}
	}
	// Smooth heading changes (no twitching stick).
	const float Dt = W ? W->GetDeltaSeconds() : 0.033f;
	SmoothDir = SmoothDir.IsNearlyZero() ? Dir : (SmoothDir + (Dir - SmoothDir) * FMath::Min(1.0f, Dt * 10.0f)).GetSafeNormal();
	Dir = SmoothDir;
	// Screen-relative stick on the fixed-yaw camera: forward = camera yaw (the same keys a player presses).
	const FVector Local = FRotator(0.0f, CameraYaw, 0.0f).UnrotateVector(Dir);
	A->FP_Move(FVector2D(Local.Y, Local.X) * Scale);
}

float UFPAutoplayComponent::NestThreat(int32 Index, FVector* OutHotspot) const
{
	const AFPNest* N = nullptr;
	for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
	{
		if (It->GetIndex() == Index)
		{
			N = *It;
		}
	}
	if (!N || N->IsFenced())
	{
		return -1.0f;
	}
	const FVector C = N->GetActorLocation();
	FVector Sum = FVector::ZeroVector;
	int32 Count = 0;
	int32 Arriving = 0;
	int32 Workers = 0;
	for (TActorIterator<AFPVisitor> It(GetWorld()); It; ++It)
	{
		if (It->FP_IsPanicking() || It->FP_Kind() == EFPVisitorKind::Swan || It->GetTargetNest() != Index)
		{
			continue;
		}
		const float D = FVector::Dist2D(It->GetActorLocation(), C);
		if (D < 420.0f)
		{
			++Workers;
			Sum += It->GetActorLocation();
			++Count;
		}
		else if (D < 1300.0f)
		{
			++Arriving;
			Sum += It->GetActorLocation();
			++Count;
		}
	}
	if (OutHotspot)
	{
		*OutHotspot = Count > 0 ? Sum / Count : C;
	}
	return N->GetFence() + 15.0f * Workers + 8.0f * Arriving;
}

FVector UFPAutoplayComponent::GuardSpot(int32 Index) const
{
	for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
	{
		if (It->GetIndex() == Index)
		{
			// Stand on the island between the mound and the busiest landing (facing the incoming lane).
			const FVector C = It->GetActorLocation();
			const APawn* P = Pawn();
			const FVector From = P ? P->GetActorLocation() : C + FVector(-500, -500, 0);
			return C + ((From - C) * FVector(1, 1, 0)).GetSafeNormal() * 285.0f;
		}
	}
	return FVector::ZeroVector;
}

AFPDefence* UFPAutoplayComponent::StrandedSign() const
{
	const AFPLaneGraph* G = AFPLaneGraph::Get(this);
	const int32 N = G ? G->FindNode(TEXT("GateNorth")) : INDEX_NONE;
	if (N == INDEX_NONE)
	{
		return nullptr;
	}
	const FVector NorthGate = G->Nodes()[N].Location;
	AFPDefence* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
	{
		if (!It->IsRemoved() && It->GetKind() == EFPDefenceKind::Sign)
		{
			const float D = FVector::Dist2D(It->GetActorLocation(), NorthGate);
			if (D < BestD)
			{
				BestD = D;
				Best = *It;
			}
		}
	}
	return Best;
}

bool UFPAutoplayComponent::IsBadSpot(const FVector& Spot) const
{
	const float Now = GetWorld()->GetTimeSeconds();
	for (const TPair<FVector, float>& B : BadSpots)
	{
		if (Now - B.Value < 12.0f && FVector::Dist2D(B.Key, Spot) < 250.0f)
		{
			return true;
		}
	}
	return false;
}

FVector UFPAutoplayComponent::ScreenUp() const
{
	const APawn* P = Pawn();
	const APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	const float Yaw = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().Yaw : 45.0f;
	return FRotator(0.0f, Yaw, 0.0f).Vector();
}

const IFPMatchInfo* UFPAutoplayComponent::MatchInfo() const
{
	return GetWorld() ? Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode()) : nullptr;
}

bool UFPAutoplayComponent::PlanPlacement(EFPDefenceKind& OutKind, FVector& OutSpot) const
{
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode());
	const IFPGooseInfo* GI = Cast<IFPGooseInfo>(Pawn());
	const AFPLaneGraph* G = AFPLaneGraph::Get(this);
	if (!M || !GI || !G)
	{
		return false;
	}
	const int32 Bread = GI->FP_Bread();
	// Nests in threat order.
	TArray<TPair<float, int32>> Order;
	const FVector GooseAt = Pawn() ? Pawn()->GetActorLocation() : FVector::ZeroVector;
	for (int32 I = 0; I < 3; ++I)
	{
		FVector Hot;
		const float T = NestThreat(I, &Hot);
		if (T >= 0.0f)
		{
			// Threat first, distance as the tie-break (a build far across the pond costs the trip).
			const int32 NN = G->NestNode(I);
			const float D = NN != INDEX_NONE ? FVector::Dist2D(G->Nodes()[NN].Location, GooseAt) : 0.0f;
			// Builds happen where the goose stands (700 cm reach), so distance weighs heavily (D36).
			Order.Add(TPair<float, int32>(bPreferNear ? -D : T - D / 20.0f, I));
		}
	}
	Order.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key > B.Key; });
	auto Approaches = [&](int32 Nest, TArray<int32>& Out)
	{
		Out.Reset();
		const int32 NN = G->NestNode(Nest);
		if (NN != INDEX_NONE)
		{
			Out = G->Nodes()[NN].Edges;
		}
	};
	auto PointOn = [&](int32 Edge, int32 Nest, float FromNest) -> FVector
	{
		const FFPLaneEdge& E = G->Edges()[Edge];
		const int32 NN = G->NestNode(Nest);
		const FVector A = G->Nodes()[NN].Location;
		const FVector B = G->Nodes()[E.Other(NN)].Location;
		const float Along = FMath::Min(FromNest, E.Length * 0.55f);
		return A + (B - A).GetSafeNormal2D() * Along;
	};
	auto Affordable = [&](EFPDefenceKind K)
	{
		return M->FP_IsUnlocked(K) && Bread >= C->Defence(K).Cost && GI->FP_PlacedCount(K) < C->Defence(K).MaxPlaced;
	};
	// Showcase beat: a sprinkler right beside our own sign (it soaks the queue and floods the sign).
	if (false && bShowcase && !bFloodBeatDone && Affordable(EFPDefenceKind::Sprinkler))
	{
		for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
		{
			if (!It->IsRemoved() && It->GetKind() == EFPDefenceKind::Sign)
			{
				const FVector Out = ((It->GetActorLocation() - G->Nodes()[G->Edges()[It->GetEdge()].A].Location) * FVector(1, 1, 0)).GetSafeNormal();
				const FVector Side = FVector::CrossProduct(FVector::UpVector, G->EdgeDir(It->GetEdge()));
				const float S = FVector::DotProduct(It->GetActorLocation() - G->Nodes()[G->Edges()[It->GetEdge()].A].Location, Side) >= 0.0f ? 1.0f : -1.0f;
				const FVector Spot = It->GetActorLocation() + Side * S * 120.0f + G->EdgeDir(It->GetEdge()) * 60.0f;
				if (!AFPPark::IsWater(this, Spot))
				{
					OutKind = EFPDefenceKind::Sprinkler;
					OutSpot = Spot;
					(void)Out;
					return true;
				}
			}
		}
	}
	TArray<int32> Edges;
	if (FParse::Param(FCommandLine::Get(), TEXT("FPDebug")))
	{
		UE_LOG(LogFP, Log, TEXT("[FP] Debug plan order=%d screen: unlocked=%d cost=%d placed=%d max=%d"), Order.Num(), M->FP_IsUnlocked(EFPDefenceKind::Screen) ? 1 : 0,
			C->Defence(EFPDefenceKind::Screen).Cost, GI->FP_PlacedCount(EFPDefenceKind::Screen), C->Defence(EFPDefenceKind::Screen).MaxPlaced);
	}
	// 1. A reed screen on the approach the most-threatened nest's visitors use (one screen per nest: never box one in).
	// Build order (tuning D36): one screen, then a sign and a sprinkler as soon as they unlock, then more screens.
	const bool bVaried = GI->FP_PlacedCount(EFPDefenceKind::Screen) == 0
		|| ((GI->FP_PlacedCount(EFPDefenceKind::Sign) > 0 || !M->FP_IsUnlocked(EFPDefenceKind::Sign))
			&& (GI->FP_PlacedCount(EFPDefenceKind::Sprinkler) > 0 || !M->FP_IsUnlocked(EFPDefenceKind::Sprinkler)));
	if (bVaried && Affordable(EFPDefenceKind::Screen))
	{
		for (const TPair<float, int32>& P : Order)
		{
			Approaches(P.Value, Edges);
			bool bHas = false;
			for (int32 E : Edges)
			{
				bHas |= G->BlockerOn(E) != nullptr;
			}
			if (bHas || Edges.Num() < 2)
			{
				continue;
			}
			// The approach nearer the visitors heading there.
			FVector Hot;
			NestThreat(P.Value, &Hot);
			int32 Best = Edges[0];
			float BestD = TNumericLimits<float>::Max();
			for (int32 E : Edges)
			{
				const FVector Mid = PointOn(E, P.Value, C->IslandRadius + 300.0f);
				const float D = FVector::Dist2D(Mid, Hot);
				if (D < BestD)
				{
					BestD = D;
					Best = E;
				}
			}
			// A stretch of that boardwalk with nobody on it (nothing spawns into a body, C2).
			for (float Along : { C->IslandRadius + 300.0f, C->IslandRadius + 520.0f, C->IslandRadius + 740.0f, C->IslandRadius + 160.0f })
			{
				const FVector Spot = PointOn(Best, P.Value, Along);
				bool bBusy = false;
				for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
				{
					bBusy |= FVector::Dist2D(It->GetActorLocation(), Spot) < 230.0f;
				}
				if (!bBusy && !IsBadSpot(Spot))
				{
					OutKind = EFPDefenceKind::Screen;
					OutSpot = Spot;
					return true;
				}
			}
		}
	}
	// 2. A consultation sign on the open approach of a threatened nest: the queue forms where the goose defends.
	// Once the sprinkler is unlocked, the first one is saved for before any further sign (one of each tool early, D41).
	const bool bSaveForSprinkler = M->FP_IsUnlocked(EFPDefenceKind::Sprinkler) && GI->FP_PlacedCount(EFPDefenceKind::Sprinkler) == 0
		&& GI->FP_PlacedCount(EFPDefenceKind::Sign) > 0;
	if (Affordable(EFPDefenceKind::Sign) && !bSaveForSprinkler)
	{
		for (const TPair<float, int32>& P : Order)
		{
			Approaches(P.Value, Edges);
			for (int32 E : Edges)
			{
				if (G->BlockerOn(E) || G->SignsOn(E).Num() > 0)
				{
					continue;
				}
				OutKind = EFPDefenceKind::Sign;
				const FVector Lane = PointOn(E, P.Value, C->IslandRadius + 420.0f);
				OutSpot = Lane + FVector::CrossProduct(FVector::UpVector, G->EdgeDir(E)) * 150.0f;
				return true;
			}
		}
	}
	// 3a. A sprinkler beside one of our OLD signs on land: it soaks the queue there and floods that sign (the trade).
	if (Affordable(EFPDefenceKind::Sprinkler))
	{
		for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
		{
			if (It->IsRemoved() || It->GetKind() != EFPDefenceKind::Sign || It->GetEdge() == INDEX_NONE || It->GetGameTimeSinceCreation() < OldSignAge
				|| FVector::Dist2D(It->GetActorLocation(), GooseAt) > 3600.0f)
			{
				continue;
			}
			const FVector Away = FVector::CrossProduct(FVector::UpVector, G->EdgeDir(It->GetEdge()));
			const float S = FVector::DotProduct(It->GetActorLocation() - G->Nodes()[G->Edges()[It->GetEdge()].A].Location, Away) >= 0.0f ? 1.0f : -1.0f;
			for (float Side : { S, -S })
			{
				for (float Along : { 0.0f, 130.0f, -130.0f, 260.0f, -260.0f, 380.0f, -380.0f })
				{
					for (float Step : { 150.0f, 220.0f, 300.0f })
					{
						const FVector Spot = It->GetActorLocation() + Away * Side * Step + G->EdgeDir(It->GetEdge()) * Along;
						if (FParse::Param(FCommandLine::Get(), TEXT("FPDebug")))
						{
							UE_LOG(LogFP, Log, TEXT("[FP] Debug trade spot %s water=%d lane=%.0f bad=%d"), *Spot.ToCompactString(), AFPPark::IsWater(this, Spot) ? 1 : 0, G->DistanceToLane(Spot), IsBadSpot(Spot) ? 1 : 0);
						}
						if (!AFPPark::IsWater(this, Spot) && G->DistanceToLane(Spot) > 140.0f && !IsBadSpot(Spot)
							&& FVector::Dist2D(Spot, It->GetActorLocation()) < C->SprinklerFloodRadius - 20.0f)
						{
							OutKind = EFPDefenceKind::Sprinkler;
							OutSpot = Spot;
							return true;
						}
					}
				}
			}
		}
	}
	// 3b. Otherwise a sprinkler on the lawn beside a landing, clear of every young sign's flood radius.
	if (Affordable(EFPDefenceKind::Sprinkler))
	{
		for (const TPair<float, int32>& P : Order)
		{
			Approaches(P.Value, Edges);
			for (int32 E : Edges)
			{
				const int32 NN = G->NestNode(P.Value);
				const FVector Shore = G->Nodes()[G->Edges()[E].Other(NN)].Location;
				const FVector Outward = (Shore * FVector(1, 1, 0)).GetSafeNormal();
				for (float Side : { 1.0f, -1.0f })
				{
					const FVector Spot = Shore + Outward * 260.0f + FVector::CrossProduct(FVector::UpVector, Outward) * Side * 240.0f;
					bool bNearSign = false;
					for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
					{
						// An old sign (its queue already paid off) may be traded for the soak: the flood conflict happens in normal rounds.
						bNearSign |= !It->IsRemoved() && It->GetKind() == EFPDefenceKind::Sign && It->GetGameTimeSinceCreation() < OldSignAge && FVector::Dist2D(It->GetActorLocation(), Spot) < C->SprinklerFloodRadius + 60.0f;
						bNearSign |= !It->IsRemoved() && It->GetKind() == EFPDefenceKind::Sprinkler && FVector::Dist2D(It->GetActorLocation(), Spot) < 900.0f;
					}
					if (!bNearSign && !AFPPark::IsWater(this, Spot) && G->DistanceToLane(Spot) > 170.0f)
					{
						OutKind = EFPDefenceKind::Sprinkler;
						OutSpot = Spot;
						return true;
					}
				}
			}
		}
	}
	return false;
}

bool UFPAutoplayComponent::PlanShowBeat(EFPDefenceKind& OutKind, FVector& OutSpot, bool& bOutTear)
{
	const IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode());
	const IFPGooseInfo* GI = Cast<IFPGooseInfo>(Pawn());
	const AFPLaneGraph* G = AFPLaneGraph::Get(this);
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	if (!M || !GI || !G)
	{
		return false;
	}
	bOutTear = false;
	for (FShowBeat& B : ShowBeats)
	{
		// Builds need the goose beside the spot (400 cm range): it sets off ShowLead agenda-seconds early and waits there.
		if (B.bDone || M->FP_Agenda() < B.At - (B.Kind == 3 ? 0.0f : ShowLead))
		{
			continue;
		}
		// The sprinkler beat (the flood clash) may wait longer for its bread; the others drop after 14 agenda-seconds.
		// Sprinkler (Kind 2) waits up to 52 agenda-seconds (2026-11-21: in the real-time window its bread came just after the old 28 s window).
		if (M->FP_Agenda() > B.At + (B.Kind == 3 ? 62.0f : B.Kind == 1 ? 45.0f : B.Kind == 2 ? 52.0f : 28.0f))
		{
			B.bDone = true;
			continue;
		}
		if (B.Kind == 4)
		{
			EFPDefenceKind PK;
			FVector PS;
			bPreferNear = true;
			const bool bPlanned = PlanPlacement(PK, PS);
			bPreferNear = false;
			if (bPlanned && PK == EFPDefenceKind::Screen && !IsBadSpot(PS))
			{
				CurrentBeat = &B - ShowBeats.GetData();
				OutKind = PK;
				OutSpot = PS;
				return true;
			}
			continue;
		}
		if (B.Kind == 3)
		{
			// Wait (within the window) for a sign the route change has stranded.
			if (StrandedSign() == nullptr)
			{
				continue;
			}
			B.bDone = true;
			bOutTear = true;
			return true;
		}
		const EFPDefenceKind K = B.Kind == 2 ? EFPDefenceKind::Sprinkler : EFPDefenceKind::Sign;
		if (GI->FP_Bread() < C->Defence(K).Cost)
		{
			// Can't afford it yet: keep playing (honks earn the bread) and come back to this beat.
			continue;
		}
		if (B.Kind == 2)
		{
			// Beside the Reedbed sign: it will soak the queue and flood the sign (the rule clash, on purpose).
			for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
			{
				if (!It->IsRemoved() && It->GetKind() == EFPDefenceKind::Sign && It->GetEdge() != INDEX_NONE && !AFPPark::IsWater(this, It->GetActorLocation()))
				{
					const FVector Out = It->GetActorLocation() * FVector(1, 1, 0);
					const FVector Side = (Out - FVector(It->GetActorLocation().X, It->GetActorLocation().Y, 0)).GetSafeNormal();
					(void)Side;
					const FVector Away = FVector::CrossProduct(FVector::UpVector, G->EdgeDir(It->GetEdge()));
					const float S = FVector::DotProduct(It->GetActorLocation() - G->Nodes()[G->Edges()[It->GetEdge()].A].Location, Away) >= 0.0f ? 1.0f : -1.0f;
					for (float Step : { 140.0f, 190.0f, 240.0f })
					{
						const FVector Spot = It->GetActorLocation() + Away * S * Step;
						if (FParse::Param(FCommandLine::Get(), TEXT("FPDebug")))
						{
							UE_LOG(LogFP, Log, TEXT("[FP] Debug sprinkler beat spot %s water=%d lane=%.0f bad=%d bread=%d unlocked=%d"), *Spot.ToCompactString(), AFPPark::IsWater(this, Spot) ? 1 : 0,
								G->DistanceToLane(Spot), IsBadSpot(Spot) ? 1 : 0, GI->FP_Bread(), M->FP_IsUnlocked(K) ? 1 : 0);
						}
						if (!AFPPark::IsWater(this, Spot) && G->DistanceToLane(Spot) > 160.0f && !IsBadSpot(Spot))
						{
							CurrentBeat = &B - ShowBeats.GetData();
							OutKind = K;
							OutSpot = Spot;
							return true;
						}
					}
				}
			}
			return false;
		}
		// The first sign stands on the land path that feeds the Reedbed (so the sprinkler can sit on the lawn beside it).
		if (B.Kind == 0)
		{
			const int32 E0 = G->FindEdge(G->FindNode(TEXT("J_SW")), G->FindNode(TEXT("J_S1")));
			if (E0 != INDEX_NONE)
			{
				const FFPLaneEdge& E = G->Edges()[E0];
				const FVector A0 = G->Nodes()[E.A].Location;
				const FVector Dir = G->EdgeDir(E0);
				const FVector Lane = A0 + Dir * (E.Length * 0.62f);
				FVector Right = FVector::CrossProduct(FVector::UpVector, Dir);
				if (FVector::DotProduct(Right, Lane * FVector(1, 1, 0)) < 0.0f)
				{
					Right = -Right;
				}
				const FVector SignSpot = Lane + Right * 150.0f;
				if (!IsBadSpot(SignSpot))
				{
					CurrentBeat = &B - ShowBeats.GetData();
					OutKind = K;
					OutSpot = SignSpot;
					return true;
				}
			}
			return false;
		}
		// Signs: both on the Reedbed's approaches, on the goose's side (with builds in reach, the goose works one corner).
		const int32 Nest = 0;
		const int32 NN = G->NestNode(Nest);
		if (NN == INDEX_NONE)
		{
			B.bDone = true;
			return false;
		}
		int32 Best = INDEX_NONE;
		float BestD = TNumericLimits<float>::Max();
		for (int32 E : G->Nodes()[NN].Edges)
		{
			const FVector Mid = (G->Nodes()[G->Edges()[E].A].Location + G->Nodes()[G->Edges()[E].B].Location) * 0.5f;
			const float D = FVector::Dist2D(Mid, Pawn()->GetActorLocation());
			if (!G->BlockerOn(E) && G->SignsOn(E).Num() == 0 && D < BestD)
			{
				BestD = D;
				Best = E;
			}
		}
		if (Best == INDEX_NONE)
		{
			B.bDone = true;
			return false;
		}
		const FVector A = G->Nodes()[NN].Location;
		const FVector Far = G->Nodes()[G->Edges()[Best].Other(NN)].Location;
		const FVector Lane = A + (Far - A).GetSafeNormal2D() * FMath::Min(C->IslandRadius + 330.0f, G->Edges()[Best].Length * 0.6f);
		const FVector ToGoose = (Pawn()->GetActorLocation() - Lane) * FVector(1, 1, 0);
		const FVector Right = FVector::CrossProduct(FVector::UpVector, G->EdgeDir(Best));
		const FVector SignSpot = Lane + Right * (FVector::DotProduct(ToGoose, Right) >= 0.0f ? 1.0f : -1.0f) * 150.0f;
		if (FParse::Param(FCommandLine::Get(), TEXT("FPDebug")))
		{
			UE_LOG(LogFP, Log, TEXT("[FP] Debug sign beat %d spot %s bad=%d bread=%d"), B.Kind, *SignSpot.ToCompactString(), IsBadSpot(SignSpot) ? 1 : 0, GI->FP_Bread());
		}
		if (IsBadSpot(SignSpot))
		{
			return false;
		}
		CurrentBeat = &B - ShowBeats.GetData();
		OutKind = K;
		OutSpot = SignSpot;
		return true;
	}
	return false;
}

void UFPAutoplayComponent::Think()
{
	const IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode());
	APawn* P = Pawn();
	if (!M || !P)
	{
		return;
	}
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const FVector Me = P->GetActorLocation();
	EFPBotStyle Now = Style;
	if (Style == EFPBotStyle::Defeat && M->FP_Agenda() > 15.0f)
	{
		Now = EFPBotStyle::Idle;
	}
	if (Now == EFPBotStyle::Idle)
	{
		Goal = EFPBotGoal::None;
		return;
	}
	auto Nearest = [&](TFunctionRef<bool(const AFPVisitor*)> Pred, float MaxD) -> AFPVisitor*
	{
		AFPVisitor* Best = nullptr;
		float BestD = MaxD;
		for (TActorIterator<AFPVisitor> It(GetWorld()); It; ++It)
		{
			if (Pred(*It))
			{
				const float D = FVector::Dist2D(It->GetActorLocation(), Me);
				if (D < BestD)
				{
					BestD = D;
					Best = *It;
				}
			}
		}
		return Best;
	};
	if (Now == EFPBotStyle::Nearest)
	{
		AFPVisitor* V = Nearest([](const AFPVisitor* V) { return !V->FP_IsPanicking() && V->FP_Kind() != EFPVisitorKind::Swan; }, 1.0e7f);
		Goal = V ? EFPBotGoal::Chase : EFPBotGoal::None;
		TargetActor = V;
		return;
	}
	if (Goal == EFPBotGoal::TearUp && TargetActor.IsValid())
	{
		return;
	}
	// Keep a placement in progress (it is short); give up on a spot it can't reach in 6 s.
	if (Goal == EFPBotGoal::Place)
	{
		if (PlaceWait < 6.0f && PlaceTravel < 14.0f)
		{
			return;
		}
		BadSpots.Add(TPair<FVector, float>(AimSpot, GetWorld()->GetTimeSeconds()));
		Goal = EFPBotGoal::None;
	}
	EFPDefenceKind K = EFPDefenceKind::Screen;
	FVector Spot = FVector::ZeroVector;
	if (Now == EFPBotStyle::PlaceOnly)
	{
		if (PlanPlacement(K, Spot) && !IsBadSpot(Spot))
		{
			Goal = EFPBotGoal::Place;
			PlaceKind = K;
			AimSpot = Spot;
			PlaceWait = 0.0f;
			PlaceTravel = 0.0f;
		}
		else
		{
			Goal = EFPBotGoal::None;
		}
		return;
	}
	// ---- Good ----
	// 1. The swan is taking a structure apart near me.
	AFPVisitor* Swan = Nearest([](const AFPVisitor* V) { return V->FP_Kind() == EFPVisitorKind::Swan && (V->GetState() == EFPVisitorState::SwanWork || V->GetState() == EFPVisitorState::Seek); }, bShowcase && !bShowSwanHonked ? 1.0e7f : 1800.0f);
	// Showcase (2026-11-21): the one swan honk is sought from anywhere; in the real-time window the goose was often
	// over 18 m away and the beat never landed on film.
	// Showcase: honk the swan once, then let it finish a removal so both rules land on film (D58).
	if (Swan && (!bShowcase || !bShowSwanHonked) && (Swan->GetState() == EFPVisitorState::SwanWork || (Swan->GetSwanTarget() && FVector::Dist2D(Swan->GetSwanTarget()->GetActorLocation(), Swan->GetActorLocation()) < 700.0f)))
	{
		Goal = EFPBotGoal::HonkSwan;
		TargetActor = Swan;
		return;
	}
	// Showcase: the planned beats come before routine defence (they still play like a player would).
	if (bShowcase)
	{
		EFPDefenceKind BK;
		FVector BSpot;
		bool bTear = false;
		if (PlanShowBeat(BK, BSpot, bTear))
		{
			if (bTear)
			{
				bRouteChanged = true;
				bTearBeatDone = false;
				if (AFPDefence* S = StrandedSign())
				{
					Goal = EFPBotGoal::TearUp;
					TargetActor = S;
					return;
				}
			}
			else
			{
				Goal = EFPBotGoal::Place;
				PlaceKind = BK;
				AimSpot = BSpot;
				PlaceWait = 0.0f;
			PlaceTravel = 0.0f;
				return;
			}
		}
	}
	// D87 showcase: just before the swan arrives (agenda 80), wait by the sprinkler it comes for. With people walking
	// faster the goose was 27 m away defending a nest and the swan took the sprinkler unhonked (no swan honk on film).
	if (bShowcase && !bShowSwanHonked && MatchInfo() && MatchInfo()->FP_Agenda() >= 68.0f)
	{
		for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
		{
			if (!It->IsRemoved() && It->GetKind() == EFPDefenceKind::Sprinkler)
			{
				const FVector S = It->GetActorLocation();
				Goal = EFPBotGoal::Guard;
				Target = S + ((Me - S) * FVector(1, 1, 0)).GetSafeNormal() * 280.0f;
				return;
			}
		}
	}
	// 1b. Routine play: the first sign and the first sprinkler go up as soon as they are unlocked and affordable (a player
	// tries each new tool right away; D41), unless a visitor is right beside the goose to honk first.
	if (!bShowcase)
	{
		const IFPGooseInfo* GD = Cast<IFPGooseInfo>(P);
		auto DueNow = [&](EFPDefenceKind DK) { return GD && M->FP_IsUnlocked(DK) && GD->FP_PlacedCount(DK) == 0 && GD->FP_Bread() >= C->Defence(DK).Cost; };
		if ((DueNow(EFPDefenceKind::Sign) || DueNow(EFPDefenceKind::Sprinkler))
			&& !Nearest([](const AFPVisitor* V) { return !V->FP_IsPanicking() && V->FP_Kind() != EFPVisitorKind::Swan; }, 300.0f))
		{
			EFPDefenceKind DK;
			FVector DS;
			if (PlanPlacement(DK, DS) && (DK == EFPDefenceKind::Sign || DK == EFPDefenceKind::Sprinkler) && !IsBadSpot(DS) && FVector::Dist2D(DS, Me) < 3600.0f)
			{
				Goal = EFPBotGoal::Place;
				PlaceKind = DK;
				AimSpot = DS;
				PlaceWait = 0.0f;
				PlaceTravel = 0.0f;
				return;
			}
		}
	}
	// 2. A nest being fenced right now: the most urgent one, weighed by how far away it is (I can't be everywhere).
	int32 BestNest = INDEX_NONE;
	float BestT = -1.0f;
	float BestU = -1.0e6f;
	AFPVisitor* AtNest = nullptr;
	bool bAnyWorkers = false;
	// Showcase: mid-meeting the goose concedes the worst-hit nest (a fence must close on film; the real round never does this).
	if (bShowcase && SacrificeNest == INDEX_NONE && MatchInfo() && MatchInfo()->FP_Agenda() >= SacrificeAt)
	{
		float Worst = -1.0f;
		for (int32 I = 0; I < 3; ++I)
		{
			if (MatchInfo()->FP_NestFence(I) > Worst)
			{
				Worst = MatchInfo()->FP_NestFence(I);
				SacrificeNest = I;
			}
		}
	}
	for (int32 I = 0; I < 3; ++I)
	{
		if (I == SacrificeNest)
		{
			continue;
		}
		FVector H;
		const float T = NestThreat(I, &H);
		if (T < 0.0f)
		{
			continue;
		}
		AFPVisitor* Worker = Nearest([&](const AFPVisitor* V) { return !V->FP_IsPanicking() && V->FP_Kind() != EFPVisitorKind::Swan && V->GetTargetNest() == I && V->IsStanding(); }, 1.0e7f);
		const float U = T - FVector::Dist2D(H, Me) / 80.0f + (Worker ? 25.0f : 0.0f);
		bAnyWorkers |= Worker != nullptr;
		if (T > BestT)
		{
			BestT = T;
		}
		if (U > BestU)
		{
			BestU = U;
			BestNest = I;
			AtNest = Worker;
		}
	}
	if (AtNest)
	{
		Goal = EFPBotGoal::DefendNest;
		TargetActor = AtNest;
		return;
	}
	// 3. Showcase / route change: tear up the sign the closed gate stranded, once.
	if (bRouteChanged && !bTearBeatDone && (bShowcase || StrandedSign()))
	{
		if (AFPDefence* S = StrandedSign())
		{
			Goal = EFPBotGoal::TearUp;
			TargetActor = S;
			return;
		}
		bTearBeatDone = true;
	}
	// 4. A queue at a sign is the best honk in the park.
	for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
	{
		if (It->IsRemoved() || It->GetKind() != EFPDefenceKind::Sign)
		{
			continue;
		}
		int32 Q = 0;
		AFPVisitor* Any = nullptr;
		for (TActorIterator<AFPVisitor> V(GetWorld()); V; ++V)
		{
			if (V->GetState() == EFPVisitorState::Approval && FVector::Dist2D(V->GetActorLocation(), It->GetActorLocation()) < 600.0f)
			{
				++Q;
				Any = *V;
			}
		}
		if (Q >= 2 && FVector::Dist2D(It->GetActorLocation(), Me) < 2600.0f)
		{
			Goal = EFPBotGoal::HonkQueue;
			TargetActor = Any;
			return;
		}
	}
	// 5. Bread on the ground that will still be there when I arrive.
	{
		AActor* Best = nullptr;
		float BestD = 1100.0f;
		for (TActorIterator<AFPBreadCrumb> It(GetWorld()); It; ++It)
		{
			const float D = FVector::Dist2D(It->GetActorLocation(), Me);
			if (D < BestD && It->LifeLeft() > D / 230.0f + 0.6f)
			{
				BestD = D;
				Best = *It;
			}
		}
		if (Best && (!bAnyWorkers || BestD < 500.0f))
		{
			Goal = EFPBotGoal::Crumbs;
			TargetActor = Best;
			return;
		}
	}
	// 6. Build (unless someone is close enough to honk first: bread before bricks; the first screen goes up early).
	const IFPGooseInfo* GInfo = Cast<IFPGooseInfo>(P);
	const bool bFirstScreen = GInfo && GInfo->FP_PlacedCount(EFPDefenceKind::Screen) == 0;
	// A due build (the first sign and the first sprinkler once unlocked and affordable) goes ahead unless a visitor is right here.
	const IFPMatchInfo* MI2 = MatchInfo();
	auto Due = [&](EFPDefenceKind DK) { return GInfo && MI2 && MI2->FP_IsUnlocked(DK) && GInfo->FP_PlacedCount(DK) == 0 && GInfo->FP_Bread() >= C->Defence(DK).Cost; };
	const bool bDue = Due(EFPDefenceKind::Sign) || Due(EFPDefenceKind::Sprinkler);
	AFPVisitor* Close = Nearest([](const AFPVisitor* V) { return !V->FP_IsPanicking() && V->FP_Kind() != EFPVisitorKind::Swan; }, (bFirstScreen || bDue) ? 380.0f : 750.0f);
	// Showcase: after the first screen, bread is saved for the planned beats.
	const bool bShowSaves = bShowcase && GInfo && GInfo->FP_PlacedCount(EFPDefenceKind::Screen) > 0;
	// Showcase: routine building waits until the scripted builds are on film (they share one small bread budget).
	bool bBeatsPending = false;
	for (const FShowBeat& SB : ShowBeats)
	{
		bBeatsPending |= !SB.bDone && (SB.Kind == 0 || SB.Kind == 1);
	}
	// The routine first screen is what turns visitors onto the signed path (queue -> sprinkler -> flood on film).
	const bool bPlan = !Close && !bShowSaves && PlanPlacement(K, Spot);
	(void)bBeatsPending;
	if (FParse::Param(FCommandLine::Get(), TEXT("FPDebug")))
	{
		UE_LOG(LogFP, Log, TEXT("[FP] Debug build close=%s plan=%d spot=%s bad=%d dist=%.0f bread=%d"), *GetNameSafe(Close), bPlan ? 1 : 0, *Spot.ToCompactString(), bPlan && IsBadSpot(Spot) ? 1 : 0, bPlan ? FVector::Dist2D(Spot, Me) : -1.0f, GInfo ? GInfo->FP_Bread() : -1);
	}
	if (bPlan && !IsBadSpot(Spot) && FVector::Dist2D(Spot, Me) < ((bAnyWorkers && !bDue) ? 900.0f : 1600.0f))
	{
		Goal = EFPBotGoal::Place;
		PlaceKind = K;
		AimSpot = Spot;
		PlaceWait = 0.0f;
			PlaceTravel = 0.0f;
		return;
	}
	// 7. Nearest walking visitor heading for a nest: intercept for bread.
	AFPVisitor* Walker = Nearest([](const AFPVisitor* V) { return !V->FP_IsPanicking() && V->FP_Kind() != EFPVisitorKind::Swan; }, 2400.0f);
	if (Walker)
	{
		Goal = EFPBotGoal::Chase;
		TargetActor = Walker;
		return;
	}
	// 8. Guard the most fenced nest.
	if (BestNest != INDEX_NONE)
	{
		Goal = EFPBotGoal::Guard;
		Target = GuardSpot(BestNest);
		return;
	}
	Goal = EFPBotGoal::None;
	(void)C;
}

bool UFPAutoplayComponent::TryHonkAt(const FVector& To, float Dt)
{
	const APawn* P = Pawn();
	IFPPlayerInput* A = Avatar();
	const IFPGooseInfo* GI = Cast<IFPGooseInfo>(P);
	if (!P || !A || !GI)
	{
		return false;
	}
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const FVector D = (To - P->GetActorLocation()) * FVector(1, 1, 0);
	const float Dist = D.Size();
	const float Facing = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(D.GetSafeNormal(), P->GetActorForwardVector()), -1.0f, 1.0f)));
	if (Dist <= C->HonkRange * 0.8f && Facing <= C->HonkHalfAngle * 0.7f && GI->FP_HonkCooldownLeft() <= 0.0f)
	{
		HonkWait += Dt;
		if (HonkWait >= HonkReaction)
		{
			HonkWait = 0.0f;
			A->FP_Honk();
			return true;
		}
	}
	else
	{
		HonkWait = 0.0f;
	}
	return false;
}

void UFPAutoplayComponent::Act(float Dt)
{
	IFPPlayerInput* A = Avatar();
	APawn* P = Pawn();
	if (!A || !P)
	{
		return;
	}
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const FVector Me = P->GetActorLocation();
	AActor* T = TargetActor.Get();
	switch (Goal)
	{
	case EFPBotGoal::HonkSwan:
	case EFPBotGoal::DefendNest:
	case EFPBotGoal::HonkQueue:
	case EFPBotGoal::Chase:
	{
		if (!T)
		{
			Goal = EFPBotGoal::None;
			A->FP_Move(FVector2D::ZeroVector);
			return;
		}
		const FVector To = T->GetActorLocation();
		const float Dist = FVector::Dist2D(To, Me);
		// Close in to a comfortable honk distance, then keep turning to face (a player nudges the stick).
		// D86: inside 2 m only turn to face (it used to keep pushing into people while the honk cooled down: 76 cm contacts).
		// Tried 2.6 m (fewer honks, a nest fell at 29 s, more contacts as people walked into the waiting goose): keep 2 m.
		Steer(To, Dist > 260.0f ? 1.0f : Dist > 200.0f ? 0.35f : 0.06f);
		static const bool bDbg = FParse::Param(FCommandLine::Get(), TEXT("FPDebug"));
		if (bDbg && Goal == EFPBotGoal::HonkSwan && GFrameCounter % 30 == 0)
		{
			const IFPGooseInfo* GI = Cast<IFPGooseInfo>(P);
			const float Fc = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(((To - Me) * FVector(1, 1, 0)).GetSafeNormal(), P->GetActorForwardVector()), -1.0f, 1.0f)));
			UE_LOG(LogFP, Log, TEXT("[FP] Debug honkswan dist=%.0f facing=%.0f cd=%.1f me=%s swan=%s v=%.0f"), Dist, Fc, GI ? GI->FP_HonkCooldownLeft() : -1.0f,
				*Me.ToCompactString(), *To.ToCompactString(), P->GetVelocity().Size2D());
		}
		if (Style != EFPBotStyle::PlaceOnly && TryHonkAt(To, Dt))
		{
			bShowSwanHonked |= Goal == EFPBotGoal::HonkSwan;
			Goal = EFPBotGoal::None;
		}
		return;
	}
	case EFPBotGoal::Crumbs:
	{
		if (!T)
		{
			Goal = EFPBotGoal::None;
			return;
		}
		Steer(T->GetActorLocation());
		return;
	}
	case EFPBotGoal::Place:
	{
		const float Dist = FVector::Dist2D(AimSpot, Me);
		A->FP_AimAt(AimSpot);
		// Build like a player sees it: stand screen-below the spot so the build (and what it causes) is ahead in frame.
		const FVector StandAt = AimSpot - ScreenUp() * StandBack;
		const bool bInFront = FVector::DotProduct(AimSpot - Me, ScreenUp()) > StandBack * 0.4f;
		if (Dist > C->PlaceRange * 0.75f || (!bInFront && FVector::Dist2D(StandAt, Me) > 120.0f && PlaceTravel < 6.0f))
		{
			PlaceTravel += Dt;
			PlaceWait = 0.0f;
			Steer(Dist > C->PlaceRange * 0.75f && bInFront ? AimSpot : StandAt);
			return;
		}
		A->FP_Move(FVector2D::ZeroVector);
		{
			const IFPMatchInfo* MI = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode());
			const IFPGooseInfo* GW = Cast<IFPGooseInfo>(P);
			if (MI && GW && GW->FP_Bread() < C->Defence(PlaceKind).Cost)
			{
				Goal = EFPBotGoal::None;
				return;
			}
			if (MI && !MI->FP_IsUnlocked(PlaceKind))
			{
				// Arrived early for a beat: wait on the spot (counts toward the travel allowance).
				PlaceTravel += Dt;
				PlaceWait = 0.0f;
				return;
			}
		}
		PlaceWait += Dt;
		const IFPGooseInfo* GI = Cast<IFPGooseInfo>(P);
		if (GI && GI->FP_Selected() != PlaceKind)
		{
			A->FP_SelectDefence(PlaceKind);
			return;
		}
		// Let the ghost show for a beat (a human looks before clicking).
		if (PlaceWait > 0.45f)
		{
			FText Why;
			bool bOk = GI && GI->FP_CanPlaceAt(PlaceKind, AimSpot, nullptr, &Why);
			if (!bOk && GI && Why.ToString().Contains(TEXT("SPACE")))
			{
				// Someone is standing on the spot: a player would nudge the aim a step along. Try nearby spots first
				// (visitors keep to the lane now, so the exact spot is often busy; 2026-11-22).
				for (const float R : { 120.0f, 240.0f })
				{
					for (int32 K = 0; K < 8 && !bOk; ++K)
					{
						const FVector Alt = AimSpot + FVector(R, 0.0f, 0.0f).RotateAngleAxis(45.0f * K, FVector::UpVector);
						FText AltWhy;
						if (GI->FP_CanPlaceAt(PlaceKind, Alt, nullptr, &AltWhy))
						{
							AimSpot = Alt;
							bOk = true;
							Why = FText::GetEmpty();
							A->FP_AimAt(AimSpot);
						}
					}
					if (bOk) { break; }
				}
			}
			// Someone is standing on the spot: wait for them to pass (as a player would) instead of giving the spot up.
			if (!bOk && Why.ToString().Contains(TEXT("SPACE")) && NoSpaceWaits < 6)
			{
				++NoSpaceWaits;
				PlaceWait = 0.0f;
				return;
			}
			NoSpaceWaits = 0;
			A->FP_Place();
			if (bOk && ShowBeats.IsValidIndex(CurrentBeat))
			{
				ShowBeats[CurrentBeat].bDone = true;
			}
			CurrentBeat = INDEX_NONE;
			if (!bOk)
			{
				BadSpots.Add(TPair<FVector, float>(AimSpot, GetWorld()->GetTimeSeconds()));
				if (RefusalsLogged++ < 12)
				{
					UE_LOG(LogFP, Log, TEXT("[FP] Bot place refused (%s at %s): %s"), *UEnum::GetValueAsString(PlaceKind), *AimSpot.ToCompactString(), *Why.ToString());
				}

			}
			Goal = EFPBotGoal::None;
		}
		return;
	}
	case EFPBotGoal::TearUp:
	{
		if (!T || Cast<AFPDefence>(T)->IsRemoved())
		{
			bTearBeatDone = true;
			Goal = EFPBotGoal::None;
			return;
		}
		A->FP_AimAt(T->GetActorLocation());
		// Step in to bill reach first (2.5.17), from the screen-near side so the grab faces the camera's view; then grip and tug.
		{
			const FVector Approach = T->GetActorLocation() - ScreenUp() * 120.0f;
			if (FVector::Dist2D(T->GetActorLocation(), Me) > 150.0f)
			{
				Steer(FVector::Dist2D(Approach, Me) > 60.0f ? Approach : T->GetActorLocation(), FVector::Dist2D(T->GetActorLocation(), Me) > 260.0f ? 1.0f : 0.45f);
				return;
			}
		}
		A->FP_Move(FVector2D::ZeroVector);
		A->FP_TearUp();
		bTearBeatDone = true;
		Goal = EFPBotGoal::None;
		return;
	}
	case EFPBotGoal::Guard:
	{
		// D86: the guard spot sits on the ring where people fence; keep 2.3 m from anyone there instead of standing at
		// their legs (film review 31-36 s).
		FVector Spot = Target;
		for (TActorIterator<AFPVisitor> It(GetWorld()); It; ++It)
		{
			if (It->FP_Kind() == EFPVisitorKind::Swan)
			{
				continue;
			}
			const FVector D = (Spot - It->GetActorLocation()) * FVector(1, 1, 0);
			const float Dd = D.Size();
			if (Dd < 230.0f)
			{
				Spot += (Dd > 1.0f ? D / Dd : FVector(1, 0, 0)) * (230.0f - Dd);
			}
		}
		if (FVector::Dist2D(Spot, Me) > 50.0f)
		{
			Steer(Spot, FVector::Dist2D(Spot, Me) > 200.0f ? 1.0f : 0.4f);
		}
		else
		{
			A->FP_Move(FVector2D::ZeroVector);
		}
		return;
	}
	default:
		A->FP_Move(FVector2D::ZeroVector);
		return;
	}
}

void UFPAutoplayComponent::TickPlantLog()
{
	// QA only (-FPPlantLog): logs each time the goose walks into a non-solid park prop (reeds, flowers, bushes), so a
	// plant the film keeps clipping through can be found by name (user 2026-11-21: "goes through this one plant").
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("FPPlantLog"));
	const APawn* P = Pawn();
	if (!bOn || !P)
	{
		return;
	}
	if (!bPlantsCached)
	{
		bPlantsCached = true;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			TArray<UStaticMeshComponent*> Comps;
			It->GetComponents(Comps);
			for (UStaticMeshComponent* C : Comps)
			{
				if (!C->GetStaticMesh() || C->GetOwner() == P || (C->IsCollisionEnabled() && C->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block))
				{
					continue;
				}
				const FBox MB = C->GetStaticMesh()->GetBoundingBox();
				auto Add = [&](const FTransform& X, const FString& Name)
				{
					const FBox B = MB.TransformBy(X);
					if (B.GetExtent().X < 250.0f && B.GetExtent().Y < 250.0f)
					{
						PlantBoxes.Add(B);
						PlantNames.Add(Name);
					}
				};
				if (UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(C))
				{
					for (int32 I = 0; I < ISM->GetInstanceCount(); ++I)
					{
						FTransform X;
						ISM->GetInstanceTransform(I, X, true);
						Add(X, FString::Printf(TEXT("%s#%d"), *C->GetName(), I));
					}
				}
				else
				{
					Add(C->GetComponentTransform(), C->GetName());
				}
			}
		}
		PlantInside.Init(false, PlantBoxes.Num());
		UE_LOG(LogFP, Log, TEXT("[FP] PlantLog watching %d non-solid props"), PlantBoxes.Num());
	}
	const FVector G = P->GetActorLocation();
	const float T = GetWorld()->GetTimeSeconds();
	for (int32 I = 0; I < PlantBoxes.Num(); ++I)
	{
		const FBox B = PlantBoxes[I].ExpandBy(FVector(20.0f, 20.0f, 0.0f));
		const bool bIn = G.X > B.Min.X && G.X < B.Max.X && G.Y > B.Min.Y && G.Y < B.Max.Y && G.Z - 60.0f < B.Max.Z && G.Z + 60.0f > B.Min.Z;
		if (bIn && !PlantInside[I])
		{
			UE_LOG(LogFP, Log, TEXT("[FP] PlantPass %s at %s t=%.1f"), *PlantNames[I], *PlantBoxes[I].GetCenter().ToCompactString(), T);
		}
		PlantInside[I] = bIn;
	}
}

void UFPAutoplayComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bBotActive)
	{
		return;
	}
	const UFactoryFlowSubsystem* Flow = UFactoryFlowSubsystem::Get(this);
	UFPPlacementComponent* Ghost = Pawn() ? Pawn()->FindComponentByClass<UFPPlacementComponent>() : nullptr;
	if (Flow && !Flow->IsBotDriving())
	{
		// A player has the goose: the ghost follows their cursor.
		if (Ghost)
		{
			Ghost->SetGhostEnabled(true);
		}
		return;
	}
	if (Ghost)
	{
		// The bot shows the ghost only while it lines up a placement (like a player hovering before the click).
		Ghost->SetGhostEnabled(Goal == EFPBotGoal::Place);
	}
	const IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode());
	if (!M || M->FP_State() != EFPMatchState::Active)
	{
		return;
	}
	TickPlantLog();
	ThinkClock += DeltaTime;
	if (ThinkClock >= ThinkInterval)
	{
		ThinkClock = 0.0f;
		Think();
	}
	// P46 stuck check while steering.
	if (const APawn* P = Pawn())
	{
		SidestepLeft = FMath::Max(0.0f, SidestepLeft - DeltaTime);
		AvoidHold = FMath::Max(0.0f, AvoidHold - DeltaTime);
		StuckClock += DeltaTime;
		if (StuckClock >= StuckSeconds)
		{
			const bool bTrying = Goal != EFPBotGoal::None && Goal != EFPBotGoal::Guard && P->GetVelocity().Size2D() < 40.0f;
			if (bTrying && FVector::Dist2D(StuckFrom, P->GetActorLocation()) < 30.0f && SidestepLeft <= 0.0f && Goal != EFPBotGoal::Place)
			{
				SidestepLeft = 0.5f;
				SidestepSign = -SidestepSign;
				AvoidSign = -AvoidSign;   // still stuck after avoiding: try the other side once
			}
			StuckFrom = P->GetActorLocation();
			StuckClock = 0.0f;
		}
	}
	Act(DeltaTime);
	// A player honks at anyone in front of the beak (not while lining up a placement, never in PlaceOnly).
	if ((Style == EFPBotStyle::Good || Style == EFPBotStyle::Nearest || (Style == EFPBotStyle::Defeat && M->FP_Agenda() <= 15.0f)) && Goal != EFPBotGoal::Place)
	{
		const APawn* P = Pawn();
		const IFPGooseInfo* GI = Cast<IFPGooseInfo>(P);
		if (P && GI && GI->FP_HonkCooldownLeft() <= 0.0f)
		{
			const UFPMatchConfig* C = UFPMatchConfig::Get(this);
			const float CosHalf = FMath::Cos(FMath::DegreesToRadians(C->HonkHalfAngle * 0.85f));
			int32 InCone = 0;
			for (TActorIterator<AFPVisitor> It(GetWorld()); It; ++It)
			{
				if (It->FP_IsPanicking() || (It->FP_Kind() == EFPVisitorKind::Swan && It->GetState() == EFPVisitorState::Stunned))
				{
					continue;
				}
				const FVector D = (It->GetActorLocation() - P->GetActorLocation()) * FVector(1, 1, 0);
				InCone += (D.Size() < C->HonkRange * 0.8f && FVector::DotProduct(D.GetSafeNormal(), P->GetActorForwardVector()) >= CosHalf) ? 1 : 0;
			}
			OppHonkWait = InCone > 0 ? OppHonkWait + DeltaTime : 0.0f;
			if (OppHonkWait >= HonkReaction)
			{
				OppHonkWait = 0.0f;
				if (IFPPlayerInput* A = Avatar())
				{
					A->FP_Honk();
				}
			}
		}
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("FPDebug")))
	{
		static float Trace = 0.0f;
		Trace += DeltaTime;
		if (Trace >= 1.0f)
		{
			Trace = 0.0f;
			const APawn* P = Pawn();
			const AActor* T = TargetActor.Get();
			const FVector D = P && T ? (T->GetActorLocation() - P->GetActorLocation()) * FVector(1, 1, 0) : FVector::ZeroVector;
			const float Face = P && T ? FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(D.GetSafeNormal(), P->GetActorForwardVector()), -1.0f, 1.0f))) : -1.0f;
			UE_LOG(LogFP, Log, TEXT("[FP] Debug bot t=%.0f goal=%d target=%s dist=%.0f face=%.0f v=%.0f at %s"), M->FP_Agenda(), (int32)Goal, *GetNameSafe(T), D.Size(), Face, P ? P->GetVelocity().Size2D() : 0.0f, P ? *P->GetActorLocation().ToCompactString() : TEXT("-"));
		}
	}
	LogClock += DeltaTime;
	if (LogClock > 10.0f)
	{
		LogClock = 0.0f;
		const IFPGooseInfo* GI = Cast<IFPGooseInfo>(Pawn());
		UE_LOG(LogFP, Log, TEXT("[FP] Bot t=%.0f goal=%d bread=%d fences=%.0f/%.0f/%.0f"), M->FP_Agenda(), (int32)Goal, GI ? GI->FP_Bread() : -1, M->FP_NestFence(0), M->FP_NestFence(1), M->FP_NestFence(2));
	}
}
