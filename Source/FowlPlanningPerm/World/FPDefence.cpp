// Copyright Fowl Planning Permission. All Rights Reserved.

#include "World/FPDefence.h"
#include "World/FPLaneGraph.h"
#include "Interfaces/FPInterfaces.h"
#include "Data/FPMatchConfig.h"
#include "Feedback/FPFeedback.h"
#include "Framework/FPEventSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "FowlPlanningPerm.h"

AFPDefence::AFPDefence()
{
	PrimaryActorTick.bCanEverTick = true;
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	RootComponent = Blocker;
	Blocker->SetCollisionProfileName(TEXT("BlockAll"));
	Blocker->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Blocker->CanCharacterStepUpOn = ECB_No;
	Blocker->SetCanEverAffectNavigation(false);
	Blocker->SetHiddenInGame(true);
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Blocker);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ring = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ring"));
	Ring->SetupAttachment(Blocker);
	Ring->SetUsingAbsoluteRotation(true);
	Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ring->SetCastShadow(false);
	Ring->ComponentTags.Add(TEXT("NoCollide"));
	Ring->SetVisibility(false);
	Tags.Add(TEXT("FP.Defence"));
}

void AFPDefence::Init(EFPDefenceKind InKind, int32 InEdge, const FVector& LaneDir)
{
	Kind = InKind;
	Edge = InEdge;
	Dir = LaneDir.GetSafeNormal2D().IsNearlyZero() ? FVector::ForwardVector : LaneDir.GetSafeNormal2D();
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const FVector Ext = C->Defence(Kind).Footprint;
	Blocker->SetBoxExtent(Ext);
	Charges = C->SprinklerCharges;
}

void AFPDefence::BeginPlay()
{
	Super::BeginPlay();
	BuildLook();
	if (AFPLaneGraph* G = AFPLaneGraph::Get(this))
	{
		if (Kind == EFPDefenceKind::Screen)
		{
			G->SetBlocker(Edge, this);
		}
		else if (Kind == EFPDefenceKind::Sign)
		{
			G->AddSign(Edge, this);
		}
	}
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	if (Kind == EFPDefenceKind::Sprinkler)
	{
		ShowRing(1.5f);
	}
	Wobble = 1.0f;
	(void)C;
}

void AFPDefence::EndPlay(const EEndPlayReason::Type Reason)
{
	if (AFPLaneGraph* G = AFPLaneGraph::Get(this))
	{
		G->RemoveDefence(this);
	}
	Super::EndPlay(Reason);
}

void AFPDefence::BuildLook()
{
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const FVector Ext = C->Defence(Kind).Footprint;
	// Face across the lane: the actor's X axis runs along the lane, Y across it.
	SetActorRotation(FRotator(0.0f, Dir.Rotation().Yaw, 0.0f));
	const FName MeshName = Kind == EFPDefenceKind::Screen ? TEXT("ReedScreen") : Kind == EFPDefenceKind::Sign ? TEXT("ConsultSign") : TEXT("Sprinkler");
	if (UStaticMesh* M = FPFeedback::FindMesh(this, MeshName))
	{
		Body->SetStaticMesh(M);
		Body->SetRelativeLocation(FVector(0.0f, 0.0f, -Ext.Z));
	}
	else
	{
		// Greybox until the World phase imports the generated models.
		Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Body->SetRelativeScale3D(Ext / 50.0f);
		if (UMaterialInterface* Mat = FPFeedback::FindMaterial(this, TEXT("Violet")))
		{
			Body->SetMaterial(0, Mat);
		}
	}
	Body->SetCastShadow(true);
	const float RingR = Kind == EFPDefenceKind::Sprinkler ? C->SprinklerTriggerRadius : 0.0f;
	if (RingR > 0.0f)
	{
		Ring->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
		Ring->SetRelativeLocation(FVector(0.0f, 0.0f, -Ext.Z + 3.0f));
		Ring->SetWorldScale3D(FVector(RingR / 50.0f, RingR / 50.0f, 0.02f));
		if (UMaterialInterface* RM = FPFeedback::FindMaterial(this, TEXT("RangeRing")))
		{
			RingMID = UMaterialInstanceDynamic::Create(RM, this);
			Ring->SetMaterial(0, RingMID);
		}
	}
}

void AFPDefence::ShowRing(float Seconds)
{
	if (Ring->GetStaticMesh())
	{
		RingLeft = FMath::Max(RingLeft, Seconds);
		Ring->SetVisibility(true);
	}
}

bool AFPDefence::ProcessApproval(AActor* Visitor, float DeltaSeconds)
{
	if (bRemoved || Kind != EFPDefenceKind::Sign || !Visitor)
	{
		return true;
	}
	if (Approved.Contains(Visitor))
	{
		return true;
	}
	if (Current.IsValid() && Current.Get() != Visitor)
	{
		return false;
	}
	if (!Current.IsValid())
	{
		Current = Visitor;
		CurrentWait = 0.0f;
		Wobble = 0.6f;
		if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
		{
			E->OnQueueDing.Broadcast(GetActorLocation(), 0.0f);
		}
	}
	CurrentWait += DeltaSeconds;
	if (CurrentWait >= UFPMatchConfig::Get(this)->SignWaitSeconds)
	{
		Approved.Add(Visitor);
		Current = nullptr;
		if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
		{
			E->OnQueueDing.Broadcast(GetActorLocation(), 1.0f);
		}
		return true;
	}
	return false;
}

void AFPDefence::AddDismantle(float DeltaSeconds)
{
	if (bRemoved || Kind != EFPDefenceKind::Screen)
	{
		return;
	}
	// More hands, faster (cap 3), PLAN 5.
	DismantlersThisFrame = FMath::Min(DismantlersThisFrame + 1, 3);
	Dismantle += DeltaSeconds / FMath::Max(UFPMatchConfig::Get(this)->ScreenDismantleSeconds, 0.5f);
	Wobble = FMath::Max(Wobble, 0.25f);
	if (Dismantle >= 1.0f)
	{
		Remove(EFPLossReason::Dismantled);
	}
}

bool AFPDefence::AddSwanWork(float DeltaSeconds)
{
	if (bRemoved)
	{
		return true;
	}
	SwanProgress += DeltaSeconds / FMath::Max(UFPMatchConfig::Get(this)->SwanRemoveSeconds, 0.2f);
	Wobble = FMath::Max(Wobble, 0.35f);
	if (SwanProgress >= 1.0f)
	{
		Remove(EFPLossReason::Swan);
		return true;
	}
	return false;
}

void AFPDefence::Remove(EFPLossReason Reason)
{
	if (bRemoved)
	{
		return;
	}
	bRemoved = true;
	UE_LOG(LogFP, Log, TEXT("[FP] Defence lost: %s (%s) at %s"), *UEnum::GetValueAsString(Kind), *UEnum::GetValueAsString(Reason), *GetActorLocation().ToCompactString());
	if (AFPLaneGraph* G = AFPLaneGraph::Get(this))
	{
		G->RemoveDefence(this);
	}
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnDefenceLost.Broadcast(Kind, Reason, GetActorLocation());
	}
	if (IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode()))
	{
		if (Reason != EFPLossReason::Torn && Reason != EFPLossReason::Empty)
		{
			M->FP_CountStat(TEXT("Lost"), 1);
		}
	}
	SetActorEnableCollision(false);
	// D92 (review: "Construction parts disappear unexpectedly"): it topples away from the camera and sinks over 0.9 s,
	// so the loss reads on screen, instead of vanishing in one frame.
	RemoveAge = 0.0f;
	RemoveScale = Body->GetRelativeScale3D();
	RemoveBase = Body->GetRelativeLocation();
	SetLifeSpan(1.0f);
}

void AFPDefence::TickSprinkler(float Dt)
{
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	if (EmptyClock >= 0.0f)
	{
		EmptyClock += Dt;
		if (EmptyClock > 1.5f)
		{
			Remove(EFPLossReason::Empty);
		}
		return;
	}
	Cooldown = FMath::Max(0.0f, Cooldown - Dt);
	if (Cooldown > 0.0f || Charges <= 0)
	{
		return;
	}
	int32 Near = 0;
	const FVector Here = GetActorLocation();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const IFPScareable* S = Cast<IFPScareable>(*It);
		if (S && S->FP_Kind() != EFPVisitorKind::Swan && !S->FP_IsPanicking() && FVector::Dist2D(It->GetActorLocation(), Here) <= C->SprinklerTriggerRadius)
		{
			++Near;
		}
	}
	if (Near >= C->SprinklerMinVisitors)
	{
		Fire();
	}
}

void AFPDefence::Fire()
{
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const FVector Here = GetActorLocation();
	--Charges;
	Cooldown = C->SprinklerCooldown;
	SprayLeft = 1.2f;
	ShowRing(1.2f);
	int32 Soaked = 0;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		IFPScareable* S = Cast<IFPScareable>(*It);
		if (S && S->FP_Kind() != EFPVisitorKind::Swan && FVector::Dist2D(It->GetActorLocation(), Here) <= C->SprinklerTriggerRadius)
		{
			Soaked += S->FP_Scare(this, true) ? 1 : 0;
		}
	}
	// The rule clash (PLAN 4 rule 2): every sign in the flood radius goes soggy and falls over.
	int32 Flooded = 0;
	for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
	{
		if (*It != this && It->GetKind() == EFPDefenceKind::Sign && !It->IsRemoved() && FVector::Dist2D(It->GetActorLocation(), Here) <= C->SprinklerFloodRadius)
		{
			It->Remove(EFPLossReason::Flooded);
			++Flooded;
		}
	}
	UE_LOG(LogFP, Log, TEXT("[FP] Sprinkler fired at %s: soaked %d, flooded %d signs, charges left %d"), *Here.ToCompactString(), Soaked, Flooded, Charges);
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnSprinkler.Broadcast(Here, (float)Flooded);
	}
	if (Charges <= 0)
	{
		EmptyClock = 0.0f;
	}
}

void AFPDefence::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bRemoved)
	{
		if (RemoveAge >= 0.0f)
		{
			RemoveAge += DeltaSeconds;
			const float Tip = FMath::Clamp(RemoveAge / 0.55f, 0.0f, 1.0f);
			const float Sink = FMath::Clamp((RemoveAge - 0.45f) / 0.45f, 0.0f, 1.0f);
			Body->SetRelativeRotation(FRotator(-80.0f * Tip * Tip, 0.0f, 0.0f));
			Body->SetRelativeLocation(RemoveBase + FVector(0.0f, 0.0f, -30.0f * Sink));
			Body->SetRelativeScale3D(RemoveScale * FMath::Max(1.0f - Sink, 0.01f));
			Ring->SetVisibility(false);
		}
		return;
	}
	if (Kind == EFPDefenceKind::Sprinkler)
	{
		TickSprinkler(DeltaSeconds);
	}
	if (Kind == EFPDefenceKind::Sign && Current.IsValid())
	{
		// The visitor being processed left (panicked): free the desk.
		const IFPScareable* S = Cast<IFPScareable>(Current.Get());
		if (S && S->FP_IsPanicking())
		{
			Current = nullptr;
		}
	}
	else if (Kind == EFPDefenceKind::Sign && !Current.IsValid())
	{
		Current = nullptr;
	}
	DismantlersThisFrame = 0;
	// Juice: a pop-in wobble when placed or worked on, a shiver while being dismantled.
	Wobble = FMath::Max(0.0f, Wobble - DeltaSeconds * 1.6f);
	const float T = GetWorld()->GetTimeSeconds();
	const float S = 1.0f + 0.12f * Wobble * FMath::Sin(T * 28.0f);
	Body->SetRelativeScale3D(Body->GetStaticMesh() && Body->GetStaticMesh()->GetName() == TEXT("Cube")
		? (UFPMatchConfig::Get(this)->Defence(Kind).Footprint / 50.0f) * S : FVector(S, S, 1.0f / FMath::Max(S, 0.5f)));
	if (RingLeft > 0.0f)
	{
		RingLeft -= DeltaSeconds;
		if (RingMID)
		{
			RingMID->SetScalarParameterValue(TEXT("Opacity"), 0.45f * FMath::Clamp(RingLeft / 0.4f, 0.0f, 1.0f));
		}
		if (RingLeft <= 0.0f)
		{
			Ring->SetVisibility(false);
		}
	}
}
