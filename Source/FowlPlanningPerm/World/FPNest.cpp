// Copyright Fowl Planning Permission. All Rights Reserved.

#include "World/FPNest.h"
#include "Data/FPMatchConfig.h"
#include "Feedback/FPFeedback.h"
#include "Framework/FPEventSubsystem.h"
#include "Interfaces/FPInterfaces.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "FowlPlanningPerm.h"

AFPNest::AFPNest()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Island = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Island"));
	Island->SetupAttachment(RootComponent);
	Mound = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mound"));
	Mound->SetupAttachment(RootComponent);
	Gauge = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gauge"));
	Gauge->SetupAttachment(RootComponent);
	Gauge->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Gauge->SetCastShadow(false);
	Gauge->ComponentTags.Add(TEXT("NoCollide"));
	NameBoard = CreateDefaultSubobject<UTextRenderComponent>(TEXT("NameBoard"));
	NameBoard->SetupAttachment(RootComponent);
	NameBoard->SetHorizontalAlignment(EHTA_Center);
	NameBoard->SetVerticalAlignment(EVRTA_TextCenter);
	NameBoard->SetWorldSize(28.0f);
	NameBoard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NameBoard->ComponentTags.Add(TEXT("NoCollide"));
	// Shown only in play, and only when inside the safe frame (the HUD decides each frame).
	NameBoard->SetHiddenInGame(true);
	Tags.Add(TEXT("FP.Nest"));
}

void AFPNest::Setup(int32 InIndex, float InIslandRadius, const FText& InName)
{
	Index = InIndex;
	IslandRadius = InIslandRadius;
	NestName = InName;
}

void AFPNest::BeginPlay()
{
	Super::BeginPlay();
	Slots.SetNum(FMath::Max(1, UFPMatchConfig::Get(this)->FenceSlots));
	BuildLook();
	UpdatePosts(0.0f);
}

void AFPNest::BuildLook()
{
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	const FVector Base = GetActorLocation();
	// The island: a flush, walkable grass disc (8 cm above the lawn, 6 above the water line; under the step height).
	UStaticMesh* IslandMesh = FPFeedback::FindMesh(this, TEXT("Island"));
	Island->SetStaticMesh(IslandMesh ? IslandMesh : Cyl);
	if (IslandMesh)
	{
		Island->SetWorldScale3D(FVector(IslandRadius / 375.0f, IslandRadius / 375.0f, 1.0f));
		Island->SetRelativeLocation(FVector::ZeroVector);
	}
	else
	{
		Island->SetWorldScale3D(FVector(IslandRadius / 50.0f, IslandRadius / 50.0f, 0.08f));
		Island->SetRelativeLocation(FVector(0, 0, 4.0f));
	}
	if (UMaterialInterface* M = FPFeedback::FindMaterial(this, TEXT("Lawn")))
	{
		Island->SetMaterial(0, M);
	}
	Island->SetCollisionProfileName(TEXT("BlockAll"));
	Island->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Island->CanCharacterStepUpOn = ECB_Yes;
	// The nest mound: solid (a woven reed platform), so the fence ring never closes on anyone (C2).
	UStaticMesh* MoundMesh = FPFeedback::FindMesh(this, TEXT("NestMound"));
	Mound->SetStaticMesh(MoundMesh ? MoundMesh : Cyl);
	if (MoundMesh)
	{
		Mound->SetRelativeLocation(FVector::ZeroVector);
	}
	else
	{
		Mound->SetWorldScale3D(FVector(MoundRadius / 50.0f, MoundRadius / 50.0f, 0.36f));
		Mound->SetRelativeLocation(FVector(0, 0, 18.0f));
		if (UMaterialInterface* M = FPFeedback::FindMaterial(this, TEXT("NestStraw")))
		{
			Mound->SetMaterial(0, M);
		}
	}
	// Lumen (2026-11-21): the mound's distance field fills the bowl, so the hollow read as fully occluded (pitch black).
	Mound->bAffectDistanceFieldLighting = false;
	Mound->SetCollisionProfileName(TEXT("BlockAll"));
	Mound->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Mound->CanCharacterStepUpOn = ECB_No;
	// Fence posts and netting sit on the mound rim (inside its collision): they never spawn into anyone.
	UStaticMesh* PostMesh = FPFeedback::FindMesh(this, TEXT("FencePost"));
	UStaticMesh* NetMesh = FPFeedback::FindMesh(this, TEXT("FenceNet"));
	UMaterialInterface* Orange = FPFeedback::FindMaterial(this, TEXT("HiVis"));
	const float R = MoundRadius - 18.0f;
	for (int32 I = 0; I < Posts; ++I)
	{
		const float A = 2.0f * PI * I / Posts;
		const float A2 = 2.0f * PI * (I + 1) / Posts;
		const FVector P(FMath::Cos(A) * R, FMath::Sin(A) * R, 0.0f);
		const FVector P2(FMath::Cos(A2) * R, FMath::Sin(A2) * R, 0.0f);
		UStaticMeshComponent* Post = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Post%02d"), I));
		Post->SetStaticMesh(PostMesh ? PostMesh : Cyl);
		Post->SetupAttachment(RootComponent);
		Post->SetRelativeLocation(P + FVector(0, 0, PostMesh ? 16.0f : 75.0f));
		if (!PostMesh)
		{
			Post->SetRelativeScale3D(FVector(0.08f, 0.08f, 0.9f));
		}
		Post->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Post->ComponentTags.Add(TEXT("NoCollide"));
		if (Orange) { Post->SetMaterial(0, Orange); }
		Post->RegisterComponent();
		AddInstanceComponent(Post);
		PostMeshes.Add(Post);
		UStaticMeshComponent* Net = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Net%02d"), I));
		Net->SetStaticMesh(NetMesh ? NetMesh : Cube);
		Net->SetupAttachment(RootComponent);
		const FVector Mid = (P + P2) * 0.5f;
		const float Len = FVector::Dist(P, P2);
		Net->SetRelativeLocationAndRotation(Mid + FVector(0, 0, NetMesh ? 16.0f : 70.0f), FRotator(0.0f, (P2 - P).Rotation().Yaw, 0.0f));
		Net->SetRelativeScale3D(NetMesh ? FVector(Len / 100.0f, 1.0f, 1.0f) : FVector(Len / 100.0f, 0.02f, 0.6f));
		Net->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Net->ComponentTags.Add(TEXT("NoCollide"));
		if (Orange && !NetMesh) { Net->SetMaterial(0, Orange); }
		Net->RegisterComponent();
		AddInstanceComponent(Net);
		NetMeshes.Add(Net);
	}
	// World gauge: a flat ring over the island that fills orange (diegetic progress, 8.7.2 rule 7).
	Gauge->SetStaticMesh(Cyl);
	Gauge->SetRelativeLocation(FVector(0, 0, 230.0f));
	Gauge->SetRelativeScale3D(FVector(1.2f, 1.2f, 0.01f));
	if (UMaterialInterface* GM = FPFeedback::FindMaterial(this, TEXT("NestGauge")))
	{
		GaugeMID = UMaterialInstanceDynamic::Create(GM, this);
		Gauge->SetMaterial(0, GaugeMID);
	}
	// The island's name on a green enamel board on a post, just off the south-west rim (faces the camera, clear of every
	// boardwalk; the far side, so it never stands between the camera and the goose). Was bare floating text (review 2026-11-20: "improve ui ... make it look like a proper game").
	const FVector SignDir = FVector(1.0f, 1.0f, 0.0f).GetSafeNormal();
	const FVector SignAt = SignDir * (IslandRadius + 35.0f);
	NameBoard->SetRelativeLocation(SignAt + FVector(0.0f, 0.0f, 105.0f));
	NameBoard->SetRelativeRotation(FRotator(0.0f, 225.0f, 0.0f));
	NameBoard->SetText(NestName);
	NameBoard->SetTextRenderColor(FColor(246, 238, 214));
	{
		const float W = FMath::Max(110.0f, NestName.ToString().Len() * 16.0f + 34.0f);
		UMaterialInterface* Green = FPFeedback::FindMaterial(this, TEXT("Ink"));     // A2 chip: slate face (D74)
		UMaterialInterface* Trim = FPFeedback::FindMaterial(this, TEXT("Brass"));    // brass trim like the HUD hairline
		UMaterialInterface* Wood = FPFeedback::FindMaterial(this, TEXT("Wood"));
		auto Part = [&](const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, UMaterialInterface* Mat, USceneComponent* Parent, bool bSolid)
		{
			UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(this, Name);
			M->SetStaticMesh(Mesh);
			M->SetupAttachment(Parent);
			M->SetRelativeLocation(Loc);
			M->SetRelativeScale3D(Scale);
			if (Mat) { M->SetMaterial(0, Mat); }
			M->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			if (bSolid) { M->SetCollisionProfileName(TEXT("BlockAll")); M->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore); }
			else { M->ComponentTags.Add(TEXT("NoCollide")); }
			M->SetHiddenInGame(true);
			M->RegisterComponent();
			AddInstanceComponent(M);
			return M;
		};
		// Board (behind the text: the text faces +X), a brass trim slab behind it, and the post down into the water.
		Part(TEXT("NameBoardPlank"), Cube, FVector(-4.0f, 0.0f, 0.0f), FVector(0.05f, W / 100.0f, 0.46f), Green, NameBoard, false);
		Part(TEXT("NameBoardTrim"), Cube, FVector(-7.0f, 0.0f, 0.0f), FVector(0.03f, (W + 10.0f) / 100.0f, 0.56f), Trim, NameBoard, false);
		Part(TEXT("NameBoardPost"), Cyl, FVector(-10.0f, 0.0f, -78.0f), FVector(0.08f, 0.08f, 1.1f), Wood, NameBoard, true);
	}
	(void)Base;
}

int32 AFPNest::ClaimSlot(AActor* Visitor)
{
	for (int32 I = 0; I < Slots.Num(); ++I)
	{
		if (Slots[I].Get() == Visitor)
		{
			return I;
		}
	}
	// Prefer the free slot nearest the visitor (no crossing paths on the island).
	int32 Best = INDEX_NONE;
	float BestD = TNumericLimits<float>::Max();
	for (int32 I = 0; I < Slots.Num(); ++I)
	{
		if (!Slots[I].IsValid())
		{
			const float D = FVector::Dist2D(SlotLocation(I), Visitor->GetActorLocation());
			if (D < BestD)
			{
				BestD = D;
				Best = I;
			}
		}
	}
	if (Best != INDEX_NONE)
	{
		Slots[Best] = Visitor;
	}
	return Best;
}

void AFPNest::ReleaseSlot(AActor* Visitor)
{
	for (TWeakObjectPtr<AActor>& S : Slots)
	{
		if (S.Get() == Visitor)
		{
			S = nullptr;
		}
	}
}

FVector AFPNest::SlotLocation(int32 Slot) const
{
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const float A = 2.0f * PI * Slot / FMath::Max(1, Slots.Num()) + PI * 0.25f;
	return GetActorLocation() + FVector(FMath::Cos(A), FMath::Sin(A), 0.0f) * C->FenceSlotRadius;
}

void AFPNest::ReportWork(AActor* Visitor, bool bInfluencer)
{
	(bInfluencer ? InfluencerReports : SurveyorReports) += 1;
}

void AFPNest::UpdatePosts(float Dt)
{
	// D92 (review: "Construction parts disappear unexpectedly"): posts and netting rise out of the rim and fold back
	// down instead of popping, and a standing post only folds once the fence is 6 % below its step (the tug of war
	// between workers and the goose used to flick the last post on and off).
	if (PostRise.Num() != PostMeshes.Num())
	{
		PostRise.Init(0.0f, PostMeshes.Num());
		PostBase.SetNum(PostMeshes.Num());
		NetBase.SetNum(NetMeshes.Num());
		for (int32 I = 0; I < PostMeshes.Num(); ++I)
		{
			PostBase[I] = PostMeshes[I]->GetRelativeScale3D();
			NetBase[I] = NetMeshes[I]->GetRelativeScale3D();
		}
	}
	const int32 N = PostMeshes.Num();
	for (int32 I = 0; I < N; ++I)
	{
		const float Step = 100.0f * (I + 1) / FMath::Max(N, 1);
		const bool bUp = bFenced || Fence >= Step || (PostRise[I] > 0.5f && Fence >= Step - 6.0f);
		const float Target = bUp ? 1.0f : 0.0f;
		PostRise[I] = Dt <= 0.0f ? Target : FMath::FInterpConstantTo(PostRise[I], Target, Dt, bUp ? 3.0f : 1.6f);
		const float R = PostRise[I];
		const float NetR = (I + 1 < N) ? FMath::Min(R, PostRise[I + 1]) : (bFenced ? FMath::Min(R, PostRise[0]) : 0.0f);
		const float E = R * R * (3.0f - 2.0f * R);
		const float EN = NetR * NetR * (3.0f - 2.0f * NetR);
		PostMeshes[I]->SetVisibility(R > 0.01f);
		PostMeshes[I]->SetRelativeScale3D(FVector(PostBase[I].X, PostBase[I].Y, PostBase[I].Z * FMath::Max(E, 0.01f)));
		NetMeshes[I]->SetVisibility(NetR > 0.01f);
		NetMeshes[I]->SetRelativeScale3D(FVector(NetBase[I].X, NetBase[I].Y, NetBase[I].Z * FMath::Max(EN, 0.01f)));
	}
}

void AFPNest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	Workers = SurveyorReports;
	const bool bBoost = InfluencerReports > 0;
	const int32 Surveyors = SurveyorReports;
	SurveyorReports = 0;
	InfluencerReports = 0;
	// Drop slots whose visitor is gone.
	for (TWeakObjectPtr<AActor>& S : Slots)
	{
		if (S.IsValid())
		{
			const IFPScareable* V = Cast<IFPScareable>(S.Get());
			if (V && V->FP_IsPanicking())
			{
				S = nullptr;
			}
		}
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Goose = PC ? PC->GetPawn() : nullptr;
	bGuarded = !bFenced && Goose && FVector::Dist2D(Goose->GetActorLocation(), GetActorLocation()) <= IslandRadius;
	if (bLive && !bFenced)
	{
		const float Up = Surveyors * C->FenceRatePerSurveyor * (bBoost ? C->InfluencerBoost : 1.0f);
		const float Down = bGuarded ? C->GuardDecay : 0.0f;
		const float Before = Fence;
		Fence = FMath::Clamp(Fence + (Up - Down) * DeltaSeconds, 0.0f, 100.0f);
		UFPEventSubsystem* E = UFPEventSubsystem::Get(this);
		RiseClock += DeltaSeconds;
		GuardClock += DeltaSeconds;
		if (E && Fence > Before && RiseClock > 0.25f)
		{
			RiseClock = 0.0f;
			E->OnFenceRising.Broadcast(Index, Fence, GetActorLocation());
		}
		if (E && Fence < Before && GuardClock > 0.5f)
		{
			GuardClock = 0.0f;
			E->OnNestGuarded.Broadcast(Index, Fence, GetActorLocation());
		}
		if (Fence >= 100.0f)
		{
			bFenced = true;
			UE_LOG(LogFP, Log, TEXT("[FP] Nest %d FENCED"), Index);
			if (E)
			{
				E->OnNestFenced.Broadcast(Index, 100.0f, GetActorLocation());
			}
		}
	}
	UpdatePosts(DeltaSeconds);
	if (GaugeMID)
	{
		GaugeMID->SetScalarParameterValue(TEXT("Fill"), Fence / 100.0f);
		GaugeMID->SetScalarParameterValue(TEXT("Fenced"), bFenced ? 1.0f : 0.0f);
	}
	Gauge->SetVisibility(!bFenced && Fence > 0.5f);
}
