// Copyright Fowl Planning Permission. All Rights Reserved.

#include "World/FPVisitor.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "World/FPLaneGraph.h"
#include "World/FPNest.h"
#include "World/FPDefence.h"
#include "World/FPBreadCrumb.h"
#include "World/FPPark.h"
#include "Animation/FPBirdBodyComponent.h"
#include "Animation/FPAnimInstance.h"
#include "Player/FPDressing.h"
#include "Data/FPMatchConfig.h"
#include "Feedback/FPFeedback.h"
#include "Framework/FPEventSubsystem.h"
#include "Framework/FPGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "EngineUtils.h"
#include "AIController.h"
#include "FowlPlanningPerm.h"

AFPVisitor::AFPVisitor()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(34.0f, 88.0f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->bOrientRotationToMovement = true;
	// Facing keeps up with avoidance side-steps, so feet travel the way the body faces (less skating).
	// D85 (user 2026-11-24: "make their movement slow steady and smooth ... fix a path for all of them and keep distance
	// with player and themselves so nobody collides"): slow turns, gentle starts and stops, no RVO (it pushed people off
	// their lanes and jittered them); spacing comes from StepTowards' personal space + the lane queue instead.
	M->RotationRate = FRotator(0.0f, 170.0f, 0.0f);   // D85 (D82: 320)
	M->MaxWalkSpeed = 110.0f;
	M->MaxAcceleration = 260.0f;   // D85 (was 700)
	M->BrakingDecelerationWalking = 380.0f;   // D85 (was 900)
	M->bUseRVOAvoidance = false;   // D85 (D82: RVO 340 / 0.8)
	M->MaxStepHeight = 20.0f;
	M->bUseFlatBaseForFloorChecks = true;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -88.0f));
	Prop = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Prop"));
	Prop->SetupAttachment(GetMesh());
	Prop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bird = CreateDefaultSubobject<UFPBirdBodyComponent>(TEXT("Bird"));
	Bird->SetupAttachment(GetCapsuleComponent());
	Tags.Add(TEXT("FP.Visitor"));
}

void AFPVisitor::Init(EFPVisitorKind InKind, int32 InGateNode, int32 InNest, int32 InLook)
{
	Kind = InKind;
	GateNode = InGateNode;
	TargetNest = InNest;
	Look = InLook;
	if (Kind == EFPVisitorKind::Swan)
	{
		GetCapsuleComponent()->SetCapsuleSize(30.0f, 46.0f);
		GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -46.0f));
	}
}

void AFPVisitor::BeginPlay()
{
	Super::BeginPlay();
	Graph = AFPLaneGraph::Get(this);
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	UCharacterMovementComponent* M = GetCharacterMovement();
	if (Kind != EFPVisitorKind::Swan)
	{
		// D92 (review: "People are colliding with each other"): a body-wide capsule. At 34 cm two people could stand
		// 68 cm apart and their swinging arms crossed; at 42 cm they stop 84 cm apart, clear of each other.
		GetCapsuleComponent()->SetCapsuleSize(42.0f, 88.0f);
	}
	if (Kind == EFPVisitorKind::Swan)
	{
		M->MaxWalkSpeed = C->SwanSpeed;
		M->bUseRVOAvoidance = false;
		Bird->Species = EFPBirdSpecies::Swan;
		Bird->Size = 1.15f;
		Bird->SetRelativeLocation(FVector(0.0f, 0.0f, -46.0f));
		Bird->Build();
		State = EFPVisitorState::Seek;
		Tags.Add(TEXT("FP.Swan"));
		return;
	}
	Bird->SetComponentTickEnabled(false);
	M->MaxWalkSpeed = (Kind == EFPVisitorKind::Influencer ? C->InfluencerSpeed : C->SurveyorSpeed) * C->VisitorPace(this);
	FPDressing::DressVisitor(this, Kind, Look);
	if (Graph.IsValid())
	{
		PlanTo(Graph->NestNode(TargetNest), false);
	}
}

AFPNest* AFPVisitor::NestActor(int32 Nest) const
{
	for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
	{
		if (It->GetIndex() == Nest)
		{
			return *It;
		}
	}
	return nullptr;
}

void AFPVisitor::PlayAction(FName Clip, bool bLoop, float Rate)
{
	if (CurrentClip == Clip)
	{
		return;
	}
	CurrentClip = Clip;
	if (UFPAnimInstance* A = Cast<UFPAnimInstance>(GetMesh()->GetAnimInstance()))
	{
		if (Clip.IsNone())
		{
			A->StopAction();
		}
		else
		{
			A->PlayAction(FPDressing::ClipFor(this, Clip), bLoop, Rate, false);
		}
	}
}

FVector AFPVisitor::WaypointFor(int32 I) const
{
	const AFPLaneGraph* G = Graph.Get();
	if (!G || !Path.IsValidIndex(I))
	{
		return GetActorLocation();
	}
	const FFPLaneNode& N = G->Nodes()[Path[I]];
	// Keep right of the direction of travel along the lane that arrives at this node (two-way traffic never meets).
	FVector Dir = FVector::ZeroVector;
	if (I > 0)
	{
		Dir = (N.Location - G->Nodes()[Path[I - 1]].Location).GetSafeNormal2D();
	}
	else if (Path.IsValidIndex(I + 1))
	{
		Dir = (G->Nodes()[Path[I + 1]].Location - N.Location).GetSafeNormal2D();
	}
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Dir);
	FVector P = N.Location + Right * KeepRight;
	P.Z = GetActorLocation().Z;
	return P;
}

void AFPVisitor::PlanTo(int32 Goal, bool bPanic)
{
	AFPLaneGraph* G = Graph.Get();
	if (!G || Goal == INDEX_NONE)
	{
		return;
	}
	PlannedVersion = G->Version();
	// Where am I on the graph? Between Path[PathIdx-1] and Path[PathIdx], or at the start node.
	int32 Prev = INDEX_NONE;
	int32 Next = INDEX_NONE;
	if (Path.IsValidIndex(PathIdx))
	{
		Next = Path[PathIdx];
		Prev = PathIdx > 0 ? Path[PathIdx - 1] : INDEX_NONE;
	}
	else if (Path.Num() > 0)
	{
		Next = Path.Last();
	}
	else
	{
		Next = GateNode;
	}
	TArray<int32> NewPath;
	bIgnoringScreens = false;
	const int32 Edge = Prev != INDEX_NONE ? G->FindEdge(Prev, Next) : INDEX_NONE;
	AFPDefence* Screen = G->BlockerOn(Edge);
	const FVector Me = GetActorLocation();
	const bool bScreenAhead = Screen && Prev != INDEX_NONE && FVector::DotProduct(Screen->GetActorLocation() - Me, (G->Nodes()[Next].Location - G->Nodes()[Prev].Location).GetSafeNormal2D()) > 0.0f;
	auto Find = [&](int32 From, TArray<int32>& Out, int32 Forbid) -> bool
	{
		if (bPanic)
		{
			return G->FindPathToGate(From, Out);
		}
		return G->FindPath(From, Goal, Out, Forbid);
	};
	if (bScreenAhead)
	{
		// The lane I'm on just got screened in front of me: turn back to the node behind.
		if (Find(Prev, NewPath, Edge))
		{
			Path = NewPath;
			PathIdx = 0;
			return;
		}
	}
	else if (Next != INDEX_NONE && Find(Next, NewPath, INDEX_NONE))
	{
		Path = NewPath;
		if (Prev != INDEX_NONE)
		{
			Path.Insert(Prev, 0);
			PathIdx = 1;
		}
		else
		{
			PathIdx = 0;
		}
		return;
	}
	if (bPanic)
	{
		// Boxed in by screens: run for the nearest gate anyway along whatever lane is open, or freeze.
		if (Next != INDEX_NONE && G->FindPathIgnoringScreens(Next, G->FindNode(TEXT("GateCarPark")), NewPath))
		{
			Path = NewPath;
			PathIdx = 0;
		}
		return;
	}
	// Every lane to the nest is screened: walk up to the screen and take it down (logic table).
	const int32 From = bScreenAhead ? Next : (Next != INDEX_NONE ? Next : Prev);
	if (G->FindPathIgnoringScreens(From, Goal, NewPath))
	{
		bIgnoringScreens = true;
		Path = NewPath;
		if (Prev != INDEX_NONE && !bScreenAhead)
		{
			Path.Insert(Prev, 0);
			PathIdx = 1;
		}
		else
		{
			PathIdx = 0;
		}
	}
}

void AFPVisitor::Replan()
{
	AFPLaneGraph* G = Graph.Get();
	if (!G)
	{
		return;
	}
	if (State == EFPVisitorState::Panic || State == EFPVisitorState::Leave)
	{
		PlanTo(GateNode, true);
	}
	else
	{
		PlanTo(G->NestNode(TargetNest), false);
	}
}

void AFPVisitor::PickNewNest()
{
	if (Slot != INDEX_NONE)
	{
		if (AFPNest* N = NestActor(TargetNest))
		{
			N->ReleaseSlot(this);
		}
		Slot = INDEX_NONE;
	}
	AFPNest* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
	{
		if (!It->IsFenced())
		{
			const float D = FVector::Dist2D(It->GetActorLocation(), GetActorLocation());
			if (D < BestD)
			{
				BestD = D;
				Best = *It;
			}
		}
	}
	if (!Best)
	{
		State = EFPVisitorState::Leave;
		Replan();
		return;
	}
	// Standing on the old (fenced) island: leave it along its boardwalk like a panicking visitor, not straight at the next
	// node across the pond (that steered them round and round the shore; user 2026-11-20).
	if (const AFPNest* Old = NestActor(TargetNest))
	{
		const UFPMatchConfig* C = UFPMatchConfig::Get(this);
		ExitIsland = FVector::Dist2D(Old->GetActorLocation(), GetActorLocation()) < C->IslandRadius ? TargetNest : INDEX_NONE;
	}
	TargetNest = Best->GetIndex();
	State = EFPVisitorState::Walk;
	// From the island I'm on, the path starts at its nest node.
	if (AFPLaneGraph* G = Graph.Get())
	{
		Path.Reset();
		PathIdx = 0;
		const int32 Here = Path.IsValidIndex(0) ? Path[0] : INDEX_NONE;
		(void)Here;
		GateNode = G->NestNode(TargetNest) != INDEX_NONE ? GateNode : GateNode;
		TArray<int32> NewPath;
		int32 NearestNode = INDEX_NONE;
		float ND = TNumericLimits<float>::Max();
		for (int32 I = 0; I < G->Nodes().Num(); ++I)
		{
			const float D = FVector::Dist2D(G->Nodes()[I].Location, GetActorLocation());
			if (D < ND)
			{
				ND = D;
				NearestNode = I;
			}
		}
		// On a fenced island, the route starts at that island's node so the next waypoint is its own boardwalk landing.
		if (ExitIsland != INDEX_NONE && G->NestNode(ExitIsland) != INDEX_NONE)
		{
			NearestNode = G->NestNode(ExitIsland);
		}
		if (G->FindPath(NearestNode, G->NestNode(TargetNest), NewPath))
		{
			Path = NewPath;
			PathIdx = NewPath.Num() > 1 ? 1 : 0;
		}
		PlannedVersion = G->Version();
	}
}

bool AFPVisitor::FP_Scare(AActor* By, bool bSoaked)
{
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	UFPEventSubsystem* E = UFPEventSubsystem::Get(this);
	if (Kind == EFPVisitorKind::Swan)
	{
		if (bSoaked)
		{
			return false;
		}
		State = EFPVisitorState::Stunned;
		StateClock = C->SwanStunSeconds;
		Bird->Stun(C->SwanStunSeconds);
		Bird->SetWorking(false);
		GetCharacterMovement()->StopMovementImmediately();
		if (E)
		{
			E->OnSwanStunned.Broadcast(GetActorLocation(), C->SwanStunSeconds);
		}
		return true;
	}
	if (FP_IsPanicking())
	{
		return false;
	}
	if (Slot != INDEX_NONE)
	{
		if (AFPNest* N = NestActor(TargetNest))
		{
			N->ReleaseSlot(this);
		}
		Slot = INDEX_NONE;
	}
	State = EFPVisitorState::Panic;
	StateClock = 0.0f;
	// D86: stagger by spawn name (deterministic for the film): 0.35-0.95 s of flinch before walking off.
	// D87 (user: "their movement is too slowed"): 0.2-0.5 s (was 0.35-0.95).
	PanicReact = 0.2f + 0.1f * (float)(GetTypeHash(GetFName().GetNumber()) % 4);
	AtDefence = nullptr;
	GetCharacterMovement()->MaxWalkSpeed = C->PanicSpeed;
	PlayAction(TEXT("Hit_Head"), false, 1.4f);
	DropBread();
	// From a nest, start at its node (the island); otherwise turn back the way I came.
	if (AFPLaneGraph* G = Graph.Get())
	{
		const int32 NestNode = G->NestNode(TargetNest);
		if (Path.IsValidIndex(PathIdx) && Path[PathIdx] == NestNode && PathIdx > 0)
		{
			// Already off the lane (walking to a slot): run straight back to the landing node.
			const int32 Landing = Path[PathIdx - 1];
			TArray<int32> NewPath;
			if (G->FindPathToGate(Landing, NewPath))
			{
				Path = NewPath;
				PathIdx = 0;
			}
			PlannedVersion = G->Version();
		}
		else
		{
			if (Path.IsValidIndex(PathIdx) && PathIdx > 0)
			{
				// Head back to the node behind first (turn round on the spot).
				PathIdx = PathIdx - 1;
				Path.SetNum(PathIdx + 1);
			}
			PlanTo(GateNode, true);
		}
	}
	if (E)
	{
		E->OnVisitorScared.Broadcast(Kind, GetActorLocation(), bSoaked);
	}
	if (IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode()))
	{
		M->FP_CountStat(TEXT("Shooed"), 1);
	}
	return true;
}

void AFPVisitor::DropBread()
{
	// After the meeting adjourns nobody drops bread (they just leave).
	if (const IFPMatchInfo* MI = GetWorld() ? Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		if (MI->FP_State() != EFPMatchState::Active)
		{
			return;
		}
	}
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const int32 N = Kind == EFPVisitorKind::Influencer ? C->BreadPerInfluencer : C->BreadPerSurveyor;
	const FVector At = GetActorLocation() * FVector(1, 1, 0) + FVector(0, 0, 40);
	for (int32 I = 0; I < N; ++I)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		// The bag bursts and the bread arcs back toward whoever scared them (a goose collects on the way).
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const FVector ToGoose = PC && PC->GetPawn() ? ((PC->GetPawn()->GetActorLocation() - At) * FVector(1, 1, 0)).GetSafeNormal() : FVector::ZeroVector;
		const float A = FMath::FRandRange(0.0f, 2.0f * PI);
		const FVector Out = ToGoose * 240.0f + FVector(FMath::Cos(A), FMath::Sin(A), 0.0f) * 70.0f;
		if (AFPBreadCrumb* B = GetWorld()->SpawnActor<AFPBreadCrumb>(At, FRotator(0, FMath::FRandRange(0.0f, 360.0f), 0), P))
		{
			B->Value = 1;
			B->Launch(Out + FVector(0, 0, 340.0f));
		}
	}
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnCrumbsDropped.Broadcast(At, (float)N);
	}
}

bool AFPVisitor::BlockedAhead(const FVector& Dir) const
{
	const FVector Me = GetActorLocation();
	const float Spacing = UFPMatchConfig::Get(this)->LaneSpacing;
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		const ACharacter* O = *It;
		if (O == this || O->ActorHasTag(TEXT("FP.Swan")))
		{
			continue;
		}
		const FVector D = (O->GetActorLocation() - Me) * FVector(1, 1, 0);
		const float Along = FVector::DotProduct(D, Dir);
		if (Along <= 0.0f || Along > Spacing)
		{
			continue;
		}
		const float Side = FMath::Abs(FVector::CrossProduct(Dir, D).Z);
		if (Side > 80.0f)   // D82: was 64
		{
			continue;
		}
		// Only wait behind someone walking my way, or standing with their back to me; oncoming people (moving or stopped
		// face to face) pass on their right. D85: two people facing each other used to wait for each other forever.
		const FVector OV = O->GetVelocity() * FVector(1, 1, 0);
		const bool bFacingMe = FVector::DotProduct(O->GetActorForwardVector(), Dir) < -0.3f;
		if ((OV.Size() < 30.0f && !bFacingMe) || FVector::DotProduct(OV.GetSafeNormal(), Dir) > 0.3f)
		{
			return true;
		}
	}
	return false;
}

void AFPVisitor::StepTowards(const FVector& Goal, float Speed, float Dt)
{
	const FVector To = (Goal - GetActorLocation()) * FVector(1, 1, 0);
	if (To.IsNearlyZero(1.0f))
	{
		return;
	}
	FVector Dir = To.GetSafeNormal();
	if (SidestepLeft > 0.0f)
	{
		SidestepLeft -= Dt;
		Dir = Dir.RotateAngleAxis(55.0f * SidestepSign, FVector::UpVector);   // D85: a gentle side step (was 110)
	}
	// D85 personal space: ease around the goose and other people instead of bumping them, and slow down behind anyone
	// close ahead. Panicking people only keep clear of each other (they flee the goose on purpose).
	float SpeedScale = 1.0f;
	if (Kind != EFPVisitorKind::Swan)
	{
		const bool bPanicking = FP_IsPanicking();
		const FVector Me = GetActorLocation();
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const APawn* Goose = PC ? PC->GetPawn() : nullptr;
		FVector Push = FVector::ZeroVector;
		FVector GiveWay = FVector::ZeroVector;
		FVector GooseFlee = FVector::ZeroVector;
		for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
		{
			const ACharacter* O = *It;
			if (O == this || O->ActorHasTag(TEXT("FP.Swan")))
			{
				continue;
			}
			const bool bGoose = O == Goose;
			// D86: panicking people still keep a smaller berth round the goose (they used to brush its body while fleeing).
			const float Radius = bGoose ? GooseSpace : PersonalSpace;   // D87: scared people keep the full berth too (0.65 let them stick)
			const FVector D = (Me - O->GetActorLocation()) * FVector(1, 1, 0);
			const float Dist = D.Size();
			if (Dist >= Radius || Dist < 1.0f)
			{
				continue;
			}
			const float W = FMath::Square(1.0f - Dist / Radius);
			const FVector Away = D / Dist;
			// Pass on my right side of them: push sideways off the walking line, never straight back into the lane behind.
			FVector Side = FVector::CrossProduct(FVector::UpVector, Dir);
			if (FVector::DotProduct(Side, Away) < 0.0f && FVector::DotProduct(Dir, -Away) > 0.2f)
			{
				Side = -Side;
			}
			const float Ahead = FVector::DotProduct(Dir, -Away);   // > 0: they are in front of me
			// Right of way at crossings: inside ~1 m the later arrival stops and lets the earlier one pass. The earlier one
			// never yields to the later, so two people can never wait for each other.
			const AFPVisitor* OV = bGoose ? nullptr : Cast<AFPVisitor>(O);
			const bool bTheyHurry = OV && (OV->State == EFPVisitorState::Panic || OV->State == EFPVisitorState::Leave);
			// Who gives way: a calm walker to anyone hurrying; between two hurrying people, or two walkers meeting, the later
			// spawned one (deterministic, so the two never both dodge the same way).
			const bool bLater = OV && O->GetUniqueID() < GetUniqueID();
			const bool bGive = !bGoose && Dist < YieldDistance + 60.0f && Ahead > -0.2f
				&& ((!bPanicking && bTheyHurry) || (bPanicking && bTheyHurry && bLater) || (!bPanicking && !bTheyHurry && bLater && Dist < YieldDistance));
			if (bGive)
			{
				// D86: someone hurrying (scared or leaving) comes through: step out of their line instead of freezing in it.
				// Standing still made them press against me for 20 s (film log: 68 cm, 445 frames).
				const FVector TheirDir = O->GetVelocity().Size2D() > 10.0f ? (O->GetVelocity() * FVector(1, 1, 0)).GetSafeNormal() : -Away;
				FVector Out = FVector::CrossProduct(FVector::UpVector, TheirDir);
				if (FVector::DotProduct(Out, Away) < 0.0f)
				{
					Out = -Out;
				}
				// Out of their line and a little back (still works on a boardwalk where the side is water).
				GiveWay += (Out + Away * 0.6f) * (1.0f - Dist / (YieldDistance + 60.0f));
			}
			if (bGive == false && !bGoose && !bPanicking && !bTheyHurry && bLater && Dist < YieldDistance && FMath::Abs(Ahead) < 0.5f)
			{
				// D86: shoulder to shoulder: the later one drops back so the two walk single file.
				SpeedScale = FMath::Min(SpeedScale, 0.75f);   // D87: a slight drop back (0.35 looked like wading)
			}
			Push += (Ahead > 0.0f ? Side : Away) * W;
			if (Ahead > 0.5f && !bPanicking)
			{
				// Someone really in front (not off to one side): ease off as the gap closes. D87: to 0.55 at 75 cm, full pace
				// from 135 cm (was 0.15 from anyone ahead inside 150 cm; user: "their movement is too slowed").
				SpeedScale = FMath::Min(SpeedScale, FMath::GetMappedRangeValueClamped(FVector2D(0.5f, 0.9f), FVector2D(0.55f, 1.0f), Dist / Radius));
			}
			if (bGoose && bPanicking)
			{
				// D87 (user: "people still got stuck to the goose"): a scared person inside the berth heads straight away
				// from the goose, ahead of any route or give-way step (water check below still applies).
				GooseFlee += Away * (1.0f - Dist / Radius);
			}
		}
		if (!GooseFlee.IsNearlyZero())
		{
			Dir = (GooseFlee.GetSafeNormal() * 2.0f + Dir).GetSafeNormal();
			SpeedScale = 1.0f;
		}
		else if (!GiveWay.IsNearlyZero())
		{
			Dir = GiveWay.GetSafeNormal();
			SpeedScale = bPanicking ? 1.0f : 0.9f;   // D87: step aside at pace (was 0.6 / 0.45)
		}
		else if (!Push.IsNearlyZero())
		{
			const FVector Steered = (Dir + Push * PersonalPush).GetSafeNormal();
			// Never more than 80 deg off the route, so people keep to their lane and do not wander.
			// D86: scared people may turn fully away (the clamp held them still against the goose for 7 s in the Good round).
			Dir = (bPanicking || FVector::DotProduct(Steered, Dir) >= FMath::Cos(FMath::DegreesToRadians(80.0f))) ? Steered
				: Dir.RotateAngleAxis(80.0f * FMath::Sign(FVector::CrossProduct(Dir, Steered).Z), FVector::UpVector);
		}
	}
	// People never walk on the pond (PLAN_FEET step 4): if the next stride would be over open water, take the nearest
	// heading that stays on land or deck (the swan swims and is exempt).
	if (Kind != EFPVisitorKind::Swan)
	{
		const FVector Me = GetActorLocation();
		// Look further ahead the faster we go (a running visitor needs room to turn).
		const float Ahead = WaterLookAhead + GetVelocity().Size2D() * 0.35f;
		auto Open = [this, &Me, Ahead](const FVector& Dir2) { return OverOpenWater(Me + Dir2 * Ahead) || OverOpenWater(Me + Dir2 * Ahead * 0.5f); };
		if (OverOpenWater(Me))
		{
			// Already wading (shoved, or overshot a turn): straight to the nearest land, before anything else.
			float BestD = 1.0e9f;
			for (float R : { 60.0f, 120.0f, 200.0f })
			{
				for (int32 K = 0; K < 12; ++K)
				{
					const FVector D2 = FVector(1, 0, 0).RotateAngleAxis(30.0f * K, FVector::UpVector);
					if (!OverOpenWater(Me + D2 * R) && R < BestD)
					{
						BestD = R;
						Dir = D2;
					}
				}
				if (BestD < 1.0e9f)
				{
					break;
				}
			}
		}
		else if (Open(Dir))
		{
			// Try the side already in use first, so a visitor walking the shore keeps turning the same way (checking left,
			// then right afresh every frame made them flicker at the water's edge; user 2026-11-22).
			for (float Step = 20.0f; Step <= 180.0f; Step += 20.0f)
			{
				const FVector Same = Dir.RotateAngleAxis(Step * WaterSide, FVector::UpVector);
				const FVector Other = Dir.RotateAngleAxis(-Step * WaterSide, FVector::UpVector);
				if (!Open(Same)) { Dir = Same; break; }
				if (!Open(Other)) { Dir = Other; WaterSide = -WaterSide; break; }
			}
		}
	}
	// D85: a steady heading: the walking direction turns smoothly toward the wanted one (no frame-to-frame twitch).
	if (Kind != EFPVisitorKind::Swan)
	{
		if (SmoothDir.IsNearlyZero())
		{
			SmoothDir = Dir;
		}
		const float Rate = FP_IsPanicking() ? 9.0f : HeadingSmoothing;
		SmoothDir = (SmoothDir + (Dir - SmoothDir) * FMath::Min(1.0f, Rate * Dt)).GetSafeNormal();
		// The water check above wins over smoothing: never let the smoothed heading lead onto the pond.
		if (!OverOpenWater(GetActorLocation() + SmoothDir * WaterLookAhead))
		{
			Dir = SmoothDir;
		}
		else
		{
			SmoothDir = Dir;
		}
	}
	GetCharacterMovement()->MaxWalkSpeed = Speed * SpeedScale;
	AddMovementInput(Dir, 1.0f);
}

bool AFPVisitor::OverOpenWater(const FVector& P) const
{
	if (!AFPPark::IsWater(this, P))
	{
		return false;
	}
	// A boardwalk deck there (top at +10 cm) is walkable, whatever the water map says.
	FHitResult H;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(FPVisitorWater), false, this);
	if (GetWorld()->LineTraceSingleByChannel(H, FVector(P.X, P.Y, 60.0f), FVector(P.X, P.Y, -40.0f), ECC_WorldStatic, Q) && H.ImpactPoint.Z > 4.0f)
	{
		return false;
	}
	return true;
}

void AFPVisitor::FaceYaw(float Yaw, float Dt)
{
	const FRotator R = GetActorRotation();
	SetActorRotation(FRotator(0.0f, FMath::FixedTurn(R.Yaw, Yaw, 240.0f * Dt), 0.0f));
}

void AFPVisitor::TickLane(float Dt)
{
	AFPLaneGraph* G = Graph.Get();
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	if (!G)
	{
		return;
	}
	StateClock += Dt;
	// Hard shoreline stop (user 2026-11-20: "Yes, add it"): steering alone let shoves at panic speed carry people onto the
	// pond. Anyone who ends a move over open water is swept back to their last dry spot, keeping only the along-shore part
	// of their velocity. The sweep keeps bodies solid (C2).
	{
		const FVector Now = GetActorLocation();
		if (!OverOpenWater(Now))
		{
			LastDry = Now;
			bHasDry = true;
		}
		else if (bHasDry && FVector::Dist2D(Now, LastDry) < 150.0f)
		{
			const FVector Into = ((Now - LastDry) * FVector(1, 1, 0)).GetSafeNormal();
			SetActorLocation(FVector(LastDry.X, LastDry.Y, Now.Z), true);
			UCharacterMovementComponent* M = GetCharacterMovement();
			M->Velocity -= Into * FMath::Max(0.0f, FVector::DotProduct(M->Velocity, Into));
			++ShoreStops;
			static const bool bShoreLog = FParse::Param(FCommandLine::Get(), TEXT("FPShoreLog"));
			if (bShoreLog && (ShoreStops == 1 || ShoreStops % 30 == 0))
			{
				UE_LOG(LogFP, Display, TEXT("[FP] ShoreStop %s n=%d state=%s nest=%d exitIsle=%d pathIdx=%d/%d at=(%.0f,%.0f) t=%.1f"),
					*GetName(), ShoreStops, *UEnum::GetValueAsString(State), TargetNest, ExitIsland, PathIdx, Path.Num(), Now.X, Now.Y,
					GetWorld()->GetTimeSeconds());
			}
		}
	}
	const bool bPanic = State == EFPVisitorState::Panic || State == EFPVisitorState::Leave;
	const APlayerController* FlinchPC = GetWorld()->GetFirstPlayerController();
	const APawn* FlinchGoose = FlinchPC ? FlinchPC->GetPawn() : nullptr;
	// D87: no flinch with the goose right beside me (the film had someone frozen at 78 cm while the goose came on).
	if (State == EFPVisitorState::Panic && StateClock < PanicReact
		&& !(FlinchGoose && FVector::Dist2D(FlinchGoose->GetActorLocation(), GetActorLocation()) < GooseSpace))
	{
		// D86: flinch in place first (the Hit_Head clip plays), then walk off.
		return;
	}
	if (!bPanic && State != EFPVisitorState::Fencing && State != EFPVisitorState::Waiting)
	{
		AFPNest* Target = NestActor(TargetNest);
		if (Target && Target->IsFenced())
		{
			PickNewNest();
		}
	}
	if (PlannedVersion != G->Version() && (State == EFPVisitorState::Walk || State == EFPVisitorState::Blocked || bPanic))
	{
		if (State == EFPVisitorState::Blocked)
		{
			State = EFPVisitorState::Walk;
			AtDefence = nullptr;
		}
		Replan();
	}
	const float WalkSpeed = bPanic ? C->PanicSpeed : (Kind == EFPVisitorKind::Influencer ? C->InfluencerSpeed : C->SurveyorSpeed) * C->VisitorPace(this);
	const FVector Me = GetActorLocation();
	switch (State)
	{
	case EFPVisitorState::Approval:
	{
		AFPDefence* Sign = AtDefence.Get();
		if (!Sign || Sign->IsRemoved() || Sign->ProcessApproval(this, Dt))
		{
			State = EFPVisitorState::Walk;
			AtDefence = nullptr;
			PlayAction(NAME_None, false);
		}
		else
		{
			FaceYaw((Sign->GetActorLocation() - Me).Rotation().Yaw, Dt);
			PlayAction(Sign->IsBusy() && !Sign->HasApproved(this) ? FName(TEXT("Idle_Talking_Loop")) : FName(NAME_None), true);
		}
		return;
	}
	case EFPVisitorState::Blocked:
	{
		AFPDefence* Screen = AtDefence.Get();
		if (!Screen || Screen->IsRemoved())
		{
			State = EFPVisitorState::Walk;
			AtDefence = nullptr;
			PlayAction(NAME_None, false);
			Replan();
			return;
		}
		Screen->AddDismantle(Dt);
		FaceYaw((Screen->GetActorLocation() - Me).Rotation().Yaw, Dt);
		PlayAction(TEXT("Push_Loop"), true);
		return;
	}
	case EFPVisitorState::Fencing:
	{
		AFPNest* N = NestActor(TargetNest);
		if (!N || N->IsFenced())
		{
			PlayAction(NAME_None, false);
			PickNewNest();
			return;
		}
		const FVector SlotP = N->SlotLocation(Slot);
		if (FVector::Dist2D(SlotP, Me) > ArriveRadius)
		{
			StepTowards(SlotP, WalkSpeed, Dt);
			return;
		}
		N->ReportWork(this, Kind == EFPVisitorKind::Influencer);
		FaceYaw((N->GetActorLocation() - Me).Rotation().Yaw, Dt);
		PlayAction(Kind == EFPVisitorKind::Influencer ? TEXT("Idle_Torch_Loop") : TEXT("Fixing_Kneeling"), true);
		if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
		{
			if (StateClock < Dt * 1.5f)
			{
				E->OnVisitorArrived.Broadcast(Kind, Me, false);
			}
		}
		return;
	}
	case EFPVisitorState::Waiting:
	{
		AFPNest* N = NestActor(TargetNest);
		if (!N || N->IsFenced())
		{
			PickNewNest();
			return;
		}
		if (StateClock > 0.5f)
		{
			StateClock = 0.0f;
			Slot = N->ClaimSlot(this);
			if (Slot != INDEX_NONE)
			{
				State = EFPVisitorState::Fencing;
			}
		}
		return;
	}
	default:
		break;
	}

	// ---- Walk / Panic / Leave along the path ----
	if (!Path.IsValidIndex(PathIdx))
	{
		if (bPanic)
		{
			// 2026-11-21 (user: "people randomly disappear"): a leaver used to vanish at the gate node, often in shot.
			// Now it walks on through the gate until the camera can't see it (or 8 s), then goes.
			const AFPGameMode* GM = GetWorld()->GetAuthGameMode<AFPGameMode>();
			const FVector Pos = GetActorLocation();
			// The route ran out away from any gate (a failed re-plan left a one-node path beside an island): route to the
			// gate again instead of "walking out" into the pond (user 2026-11-22).
			if (ExitClock <= 0.0f && G->Nodes().IsValidIndex(GateNode) && FVector::Dist2D(G->Nodes()[GateNode].Location, Pos) > 450.0f && ArriveRetries++ < 3)
			{
				PlanTo(GateNode, true);
				if (Path.IsValidIndex(PathIdx))
				{
					return;
				}
			}
			if (ExitDir.IsNearlyZero())
			{
				// Outward from the park centre (gates sit on the rim), never along the last lane leg, which could
				// point at the pond (user video 2026-11-21: a leaver walked into the water).
				ExitDir = FVector(Pos.X, Pos.Y, 0.0f).GetSafeNormal();
			}
			ExitClock += Dt;
			if (GM && ExitClock < 8.0f && (GM->IsInShot(Pos) || GM->IsInShot(Pos + FVector(0, 0, 180.0f))))
			{
				if (!OverOpenWater(Pos + ExitDir * 120.0f) && !OverOpenWater(Pos + ExitDir * 300.0f))
				{
					StepTowards(Pos + ExitDir * 400.0f, WalkSpeed, Dt);
				}
				return;
			}
			UE_LOG(LogFP, Verbose, TEXT("[FP] %s left the park"), *GetName());
			Destroy();
			return;
		}
		// Arrived at the nest node's landing: take a fence slot.
		if (AFPNest* N = NestActor(TargetNest))
		{
			// Only when actually on that island. An empty path (no route found after a re-target) used to count as
			// "arrived", so a visitor on another island claimed a slot here and walked at it across the pond, glitching
			// against the shore for the rest of the round (user 2026-11-22). Route again instead; leave if there is none.
			if (FVector::Dist2D(N->GetActorLocation(), GetActorLocation()) > C->IslandRadius + 40.0f)
			{
				if (ArriveRetries++ < 3)
				{
					Replan();
					if (Path.Num() > 0)
					{
						PathIdx = FMath::Min(1, Path.Num() - 1);
						return;
					}
				}
				State = EFPVisitorState::Leave;
				Replan();
				return;
			}
			ArriveRetries = 0;
			Slot = N->ClaimSlot(this);
			State = Slot != INDEX_NONE ? EFPVisitorState::Fencing : EFPVisitorState::Waiting;
			StateClock = 0.0f;
		}
		return;
	}
	const FFPLaneNode& NextNode = G->Nodes()[Path[PathIdx]];
	FVector Goal = WaypointFor(PathIdx);
	// The last node of a nest path is the island centre (inside the mound): walk to the landing, then to a slot.
	const bool bNestNext = NextNode.Kind == EFPLaneNodeKind::Nest && !bPanic;
	if (bNestNext && PathIdx > 0)
	{
		const FVector From = G->Nodes()[Path[PathIdx - 1]].Location;
		const FVector In = (From - NextNode.Location).GetSafeNormal2D();
		Goal = NextNode.Location + In * (C->IslandRadius - 30.0f) + FVector::CrossProduct(FVector::UpVector, -In) * KeepRight * 0.5f;
		Goal.Z = Me.Z;
	}
	if (bPanic && NextNode.Kind == EFPLaneNodeKind::Nest)
	{
		++PathIdx;
		return;
	}
	// Follow the lane itself (user 2026-11-22: "why are they not following a normal path and going into water"): steer to
	// a point ~160 cm ahead on the current lane segment (keep-right), not straight at the next node. Anyone a honk or a
	// crowd pushed off the path walks back onto it first, instead of cutting across the pond and bumping the shore stop.
	const FVector NodeGoal = Goal;
	bool bPursuit = false;
	FVector LaneBack = Goal;
	if (PathIdx > 0)
	{
		const FVector A0 = G->Nodes()[Path[PathIdx - 1]].Location;
		const FVector B0 = NextNode.Location;
		const FVector Seg = (B0 - A0) * FVector(1, 1, 0);
		const float Len = Seg.Size();
		if (Len > 50.0f)
		{
			const FVector U = Seg / Len;
			const FVector A = FVector(A0.X, A0.Y, Me.Z) + FVector::CrossProduct(FVector::UpVector, U) * KeepRight;
			const FVector B = FVector(Goal.X, Goal.Y, Me.Z);
			const FVector AB = B - A;
			const float T = FMath::Clamp(FVector::DotProduct(Me - A, AB) / FMath::Max(AB.SizeSquared2D(), 1.0f), 0.0f, 1.0f);
			const FVector Proj = A + AB * T;
			LaneBack = FVector(Proj.X, Proj.Y, Me.Z);
			const float Off = FVector::Dist2D(Me, Proj);
			// Far off the lane: head back to it (mostly sideways); on it: look 160 cm ahead along it.
			const float Ahead = Off > 60.0f ? 60.0f : 160.0f;
			const float T2 = FMath::Clamp(T + Ahead / FMath::Max(AB.Size2D(), 1.0f), 0.0f, 1.0f);
			Goal = A + AB * T2;
			Goal.Z = Me.Z;
			bPursuit = true;
		}
	}
	// Leaving an island (scared off a fence slot, or the meeting is over): first walk to where the boardwalk meets the
	// island edge, then along the boardwalk. A straight line to the shore crossed the pond (visitors walking on water).
	if (bPanic || ExitIsland != INDEX_NONE)
	{
		if (AFPNest* Isle = NestActor(bPanic ? TargetNest : ExitIsland))
		{
			const FVector IsleC = Isle->GetActorLocation();
			const float FromC = FVector::Dist2D(IsleC, Me);
			if (!bPanic && FromC >= C->IslandRadius - 20.0f)
			{
				ExitIsland = INDEX_NONE;
			}
			else if (FromC < C->IslandRadius - 20.0f)
			{
				Goal = NodeGoal;
				bPursuit = false;
				const FVector Out = ((Goal - IsleC) * FVector(1, 1, 0)).GetSafeNormal();
				const FVector Exit = IsleC + Out * (C->IslandRadius - 25.0f);
				const FVector ToExit = (Exit - Me) * FVector(1, 1, 0);
				// The mound (and a closed fence on it) is solid: on the far side, walk round it on a ring, never straight
				// into it (that stuck-and-sidestep loop slid them round the shore and off it; user 2026-11-20).
				const float AMe = FMath::Atan2(Me.Y - IsleC.Y, Me.X - IsleC.X);
				const float AEx = FMath::Atan2(Out.Y, Out.X);
				const float DA = FMath::FindDeltaAngleRadians(AMe, AEx);
				if (FMath::Abs(DA) > 0.5f)
				{
					const float Ring = FMath::Clamp(FromC, C->FenceSlotRadius + 35.0f, C->IslandRadius - 45.0f);
					const float A = AMe + FMath::Sign(DA) * FMath::Min(FMath::Abs(DA), 0.6f);
					Goal = FVector(IsleC.X + FMath::Cos(A) * Ring, IsleC.Y + FMath::Sin(A) * Ring, Me.Z);
				}
				else if (ToExit.Size() > 40.0f)
				{
					Goal = FVector(Exit.X, Exit.Y, Me.Z);
				}
			}
		}
	}
	// Arrival is judged on the real waypoint, whatever detour the steering takes below.
	const FVector ArriveAt = bPursuit ? NodeGoal : Goal;
	// Never steer across the pond (user 2026-11-22: "going into water glitching"). If the straight way ahead crosses open
	// water: beside an island, walk round it on land to the boardwalk that heads toward the goal; elsewhere, step back
	// onto the lane first.
	if (Kind != EFPVisitorKind::Swan && !OverOpenWater(Me))
	{
		auto Crosses = [this, &Me](const FVector& To)
		{
			for (const float F : { 0.2f, 0.4f, 0.6f, 0.8f, 1.0f })
			{
				if (OverOpenWater(FMath::Lerp(Me, To, F))) { return true; }
			}
			return false;
		};
		if (Crosses(Goal))
		{
			AFPNest* Isle = nullptr;
			float IsleD = C->IslandRadius + 90.0f;
			for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
			{
				const float D = FVector::Dist2D(It->GetActorLocation(), Me);
				if (D < IsleD) { IsleD = D; Isle = *It; }
			}
			const int32 IsleNode = Isle ? G->NestNode(Isle->GetIndex()) : INDEX_NONE;
			if (Isle && IsleNode != INDEX_NONE)
			{
				// The island's boardwalk closest in direction to where I'm going.
				const FVector IsleC = Isle->GetActorLocation();
				const FVector Want = ((Goal - IsleC) * FVector(1, 1, 0)).GetSafeNormal();
				FVector Out = Want;
				float BestDot = -2.0f;
				for (int32 J = 0; J < G->Nodes().Num(); ++J)
				{
					if (J != IsleNode && G->FindEdge(IsleNode, J) != INDEX_NONE)
					{
						const FVector U = ((G->Nodes()[J].Location - IsleC) * FVector(1, 1, 0)).GetSafeNormal();
						const float Dot = FVector::DotProduct(U, Want);
						if (Dot > BestDot) { BestDot = Dot; Out = U; }
					}
				}
				const float AMe = FMath::Atan2(Me.Y - IsleC.Y, Me.X - IsleC.X);
				const float DA = FMath::FindDeltaAngleRadians(AMe, FMath::Atan2(Out.Y, Out.X));
				if (FMath::Abs(DA) > 0.3f)
				{
					// Round the island on its grass ring (inside the shore, outside the fence slots).
					const float Ring = FMath::Clamp(IsleD, C->FenceSlotRadius + 35.0f, C->IslandRadius - 45.0f);
					const float Ang = AMe + FMath::Sign(DA) * FMath::Min(FMath::Abs(DA), 0.6f);
					Goal = FVector(IsleC.X + FMath::Cos(Ang) * Ring, IsleC.Y + FMath::Sin(Ang) * Ring, Me.Z);
				}
				else
				{
					// Lined up with the boardwalk: step onto it.
					Goal = FVector(IsleC.X + Out.X * (C->IslandRadius + 60.0f), IsleC.Y + Out.Y * (C->IslandRadius + 60.0f), Me.Z);
				}
			}
			else if (bPursuit && !Crosses(LaneBack))
			{
				Goal = LaneBack;
			}
		}
	}
	const FVector Dir = ((Goal - Me) * FVector(1, 1, 0)).GetSafeNormal();
	// Signs and screens on the lane I'm walking.
	if (!bPanic && PathIdx > 0)
	{
		const int32 Edge = G->FindEdge(Path[PathIdx - 1], Path[PathIdx]);
		if (Edge != INDEX_NONE)
		{
			for (const TWeakObjectPtr<AFPDefence>& W : G->SignsOn(Edge))
			{
				AFPDefence* S = W.Get();
				if (!S || S->IsRemoved() || S->HasApproved(this))
				{
					continue;
				}
				const float Along = FVector::DotProduct((S->GetActorLocation() - Me) * FVector(1, 1, 0), Dir);
				if (Along > -20.0f && Along < SignStopDistance)
				{
					State = EFPVisitorState::Approval;
					AtDefence = S;
					GetCharacterMovement()->StopMovementImmediately();
					return;
				}
			}
			if (AFPDefence* Screen = G->BlockerOn(Edge))
			{
				const float Along = FVector::DotProduct((Screen->GetActorLocation() - Me) * FVector(1, 1, 0), Dir);
				if (Along > 0.0f && Along < ScreenStopDistance)
				{
					if (bIgnoringScreens)
					{
						State = EFPVisitorState::Blocked;
						AtDefence = Screen;
						GetCharacterMovement()->StopMovementImmediately();
						return;
					}
					Replan();
					return;
				}
			}
		}
	}
	if (FVector::Dist2D(ArriveAt, Me) <= ArriveRadius + (bPanic ? 30.0f : 0.0f))
	{
		++PathIdx;
		if (bNestNext)
		{
			// At the landing: the slot comes next (handled when the path runs out).
			PathIdx = Path.Num();
		}
		return;
	}
	if (!bPanic && BlockedAhead(Dir))
	{
		// D85: queue patiently, but never for ever: after a while step gently to the right and walk past.
		BlockedClock += Dt;
		if (BlockedClock < 1.2f)
		{
			StuckClock = 0.0f;
			return;
		}
		if (SidestepLeft <= 0.0f)
		{
			SidestepLeft = 0.8f;
			SidestepSign = 1;
		}
	}
	else
	{
		BlockedClock = 0.0f;
	}
	StepTowards(Goal, WalkSpeed, Dt);
	// P46 stuck check: < 30 cm in 0.6 s -> sidestep, alternating sides.
	StuckClock += Dt;
	if (StuckClock > 0.6f)
	{
		if (FVector::Dist2D(StuckFrom, Me) < 30.0f)
		{
			SidestepLeft = 0.35f;
			SidestepSign = -SidestepSign;
		}
		StuckFrom = Me;
		StuckClock = 0.0f;
	}
}

void AFPVisitor::TickSwan(float Dt)
{
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const FVector Me = GetActorLocation();
	Bird->SetMotion(GetVelocity(), AFPPark::IsWater(this, Me));
	switch (State)
	{
	case EFPVisitorState::Stunned:
		StateClock -= Dt;
		if (StateClock <= 0.0f)
		{
			State = EFPVisitorState::Seek;
		}
		return;
	case EFPVisitorState::SwanWork:
	{
		AFPDefence* T = SwanTarget.Get();
		if (!T || T->IsRemoved())
		{
			Bird->SetWorking(false);
			State = EFPVisitorState::Seek;
			return;
		}
		Bird->SetWorking(true);
		FaceYaw((T->GetActorLocation() - Me).Rotation().Yaw, Dt);
		if (T->AddSwanWork(Dt))
		{
			Bird->SetWorking(false);
			State = EFPVisitorState::Seek;
		}
		return;
	}
	default:
		break;
	}
	// Seek: the nearest standing structure (screens and signs first: they are "unauthorised").
	AFPDefence* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
	{
		if (!It->IsRemoved())
		{
			const float D = FVector::Dist2D(It->GetActorLocation(), Me);
			if (D < BestD)
			{
				BestD = D;
				Best = *It;
			}
		}
	}
	SwanTarget = Best;
	FVector Goal;
	if (Best)
	{
		Goal = Best->GetActorLocation();
		if (BestD < 115.0f)
		{
			State = EFPVisitorState::SwanWork;
			GetCharacterMovement()->StopMovementImmediately();
			return;
		}
	}
	else
	{
		// Nothing to inspect: patrol the bank by the most fenced free nest, preening.
		AFPNest* N = nullptr;
		for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
		{
			if (!It->IsFenced() && (!N || It->GetFence() > N->GetFence()))
			{
				N = *It;
			}
		}
		if (!N)
		{
			return;
		}
		// Nothing to inspect: it supervises the fencing at the most fenced free nest (counts as one more worker),
		// so leaving no structures for it to fuss over has a cost (D25).
		Goal = N->GetActorLocation() + ((Me - N->GetActorLocation()) * FVector(1, 1, 0)).GetSafeNormal() * (C->IslandRadius - 60.0f);
		if (FVector::Dist2D(Goal, Me) < 90.0f)
		{
			N->ReportWork(this, false);
			Bird->SetWorking(true);
			return;
		}
		Bird->SetWorking(false);
	}
	StepTowards(Goal, C->SwanSpeed, Dt);
	StuckClock += Dt;
	if (StuckClock > 0.6f)
	{
		if (FVector::Dist2D(StuckFrom, Me) < 25.0f)
		{
			SidestepLeft = 0.5f;
			SidestepSign = -SidestepSign;
		}
		StuckFrom = Me;
		StuckClock = 0.0f;
	}
}

void AFPVisitor::EndPlay(const EEndPlayReason::Type Reason)
{
	static const bool bSpaceLog = FParse::Param(FCommandLine::Get(), TEXT("FPSpaceLog"));
	if (bSpaceLog && Kind != EFPVisitorKind::Swan)
	{
		UE_LOG(LogFP, Display, TEXT("[FP] Space %s minPerson=%.0f contactFrames=%d minGoose=%.0f gooseContactFrames=%d gooseNearFrames=%d"),
			*GetName(), MinPersonDist, ContactFrames, MinGooseDist, GooseContactFrames, GooseNearFrames);
	}
	Super::EndPlay(Reason);
}

void AFPVisitor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode());
	const bool bLive = M && M->FP_State() == EFPMatchState::Active;
	if (Kind == EFPVisitorKind::Swan)
	{
		if (bLive)
		{
			TickSwan(DeltaSeconds);
		}
		else
		{
			Bird->SetMotion(FVector::ZeroVector, AFPPark::IsWater(this, GetActorLocation()));
		}
		return;
	}
	if (UFPAnimInstance* Anim = Cast<UFPAnimInstance>(GetMesh()->GetAnimInstance()))
	{
		// Stride from the speed along the facing: a sideways nudge (avoidance) does not spin the legs faster.
		Anim->GroundSpeed = FMath::Max(0.0f, FVector::DotProduct(GetVelocity() * FVector(1, 1, 0), GetActorForwardVector()));
		Anim->bInAir = GetCharacterMovement()->IsFalling();
	}
	if (bLive || FP_IsPanicking())
	{
		TickLane(DeltaSeconds);
		static const bool bSpaceLog = FParse::Param(FCommandLine::Get(), TEXT("FPSpaceLog"));
		// D86: measure every state (the D85 log skipped panicking and leaving people, so it missed the honked clumps).
		if (bSpaceLog)
		{
			const APlayerController* PC = GetWorld()->GetFirstPlayerController();
			const APawn* Goose = PC ? PC->GetPawn() : nullptr;
			for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
			{
				if (*It == this || It->ActorHasTag(TEXT("FP.Swan")))
				{
					continue;
				}
				const float D = FVector::Dist2D(It->GetActorLocation(), GetActorLocation());
				if (*It == Goose)
				{
					MinGooseDist = FMath::Min(MinGooseDist, D);
					GooseContactFrames += D < 85.0f ? 1 : 0;
					GooseNearFrames += D < 150.0f ? 1 : 0;
					if (D < 150.0f && GooseNearFrames % 20 == 1)
					{
						UE_LOG(LogFP, Display, TEXT("[FP] GooseNear %s(%s) d=%.0f myV=%.0f gooseV=%.0f at=(%.0f,%.0f) t=%.1f"), *GetName(), *UEnum::GetValueAsString(State),
							D, GetVelocity().Size2D(), It->GetVelocity().Size2D(), GetActorLocation().X, GetActorLocation().Y, GetWorld()->GetTimeSeconds());
					}
					if (D < 85.0f && GooseContactFrames % 30 == 1)
					{
						UE_LOG(LogFP, Display, TEXT("[FP] GooseContact %s(%s) d=%.0f myV=%.0f gooseV=%.0f at=(%.0f,%.0f) t=%.1f"), *GetName(), *UEnum::GetValueAsString(State),
							D, GetVelocity().Size2D(), It->GetVelocity().Size2D(), GetActorLocation().X, GetActorLocation().Y, GetWorld()->GetTimeSeconds());
					}
				}
				else
				{
					MinPersonDist = FMath::Min(MinPersonDist, D);
					if (D < 92.0f)   // D92: two 42 cm capsules + 8 cm (was 76 for 34 cm)
					{
						++ContactFrames;
						const AFPVisitor* OV = Cast<AFPVisitor>(*It);
						if (ContactFrames % 30 == 1)
						{
							UE_LOG(LogFP, Display, TEXT("[FP] Contact %s(%s v=%.0f path=%d/%d blk=%.1f) ~ %s(%s v=%.0f) d=%.0f at=(%.0f,%.0f) t=%.1f"), *GetName(), *UEnum::GetValueAsString(State),
								GetVelocity().Size2D(), PathIdx, Path.Num(), BlockedClock, *It->GetName(), OV ? *UEnum::GetValueAsString(OV->State) : TEXT("-"), It->GetVelocity().Size2D(), D,
								GetActorLocation().X, GetActorLocation().Y, GetWorld()->GetTimeSeconds());
						}
					}
				}
			}
		}
	}
	else if (M && M->FP_State() != EFPMatchState::Ready)
	{
		// The meeting adjourned: everyone stops and looks at the goose.
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (PC && PC->GetPawn())
		{
			FaceYaw((PC->GetPawn()->GetActorLocation() - GetActorLocation()).Rotation().Yaw, DeltaSeconds);
		}
		PlayAction(TEXT("Idle_Talking_Loop"), true);
	}
}
