// Copyright Fowl Planning Permission. All Rights Reserved.

#include "World/FPPark.h"
#include "World/FPNest.h"
#include "World/FPLaneGraph.h"
#include "World/FPDuck.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Data/FPMatchConfig.h"
#include "Feedback/FPFeedback.h"
#include "Components/StaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DataTable.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "FowlPlanningPerm.h"

AFPPark::AFPPark()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
	Tags.Add(TEXT("FP.Park"));
}

namespace
{
	TArray<FString> Split(const FString& S)
	{
		TArray<FString> V;
		S.ParseIntoArray(V, TEXT(";"));
		return V;
	}
}

void AFPPark::MarkFoliage(UPrimitiveComponent* C, const UStaticMesh* Mesh)
{
	// Nature kit meshes (leaf cards) write custom stencil 1: the cel pass draws no ink on them (no black leaf scribble).
	if (C && Mesh && Mesh->GetPathName().Contains(TEXT("/Meshes/Nature/")))
	{
		C->SetRenderCustomDepth(true);
		C->SetCustomDepthStencilValue(1);
	}
}

UStaticMeshComponent* AFPPark::AddMesh(const FString& Name, UStaticMesh* Mesh, const FVector& Location, float Yaw, const FVector& Scale, UMaterialInterface* Mat, bool bCollide, bool bSoft)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, FName(*Name));
	C->SetMobility(EComponentMobility::Static);
	C->SetStaticMesh(Mesh);
	C->SetupAttachment(RootComponent);
	MarkFoliage(C, Mesh);
	C->SetWorldLocationAndRotation(Location, FRotator(0.0f, Yaw, 0.0f));
	C->SetWorldScale3D(Scale);
	if (Mat)
	{
		for (int32 I = 0; I < C->GetNumMaterials(); ++I)
		{
			C->SetMaterial(I, Mat);
		}
	}
	if (bCollide)
	{
		// Every prop a body could touch blocks (C2), never climbable clutter (2.5.15 E), camera ignores small ones.
		C->SetCollisionProfileName(TEXT("BlockAll"));
		C->SetCanEverAffectNavigation(false);
		C->CanCharacterStepUpOn = ECB_No;
		if (Location.Z < 260.0f && Scale.GetMax() < 30.0f)
		{
			C->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		}
	}
	else
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		if (bSoft)
		{
			C->ComponentTags.Add(TEXT("NoCollide"));
		}
	}
	C->RegisterComponent();
	AddInstanceComponent(C);
	++Built;
	return C;
}

void AFPPark::BeginPlay()
{
	Super::BeginPlay();
	Build();
}

void AFPPark::Build()
{
	if (bDone)
	{
		return;
	}
	bDone = true;
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	if (!C || !C->Placements)
	{
		UE_LOG(LogFP, Error, TEXT("[FP] Park: no placement table"));
		return;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	int32 Row = 0;
	C->Placements->ForeachRow<FFPPlacementRow>(TEXT("FPPark"), [&](const FName& Key, const FFPPlacementRow& R)
	{
		++Row;
		const FString Name = FString::Printf(TEXT("P_%s"), *Key.ToString());
		UStaticMesh* Mesh = R.Mesh.IsNull() ? nullptr : R.Mesh.LoadSynchronous();
		UMaterialInterface* Mat = R.Material.IsNull() ? nullptr : R.Material.LoadSynchronous();
		switch (R.Kind)
		{
		case EFPPlacementKind::Prop:
		case EFPPlacementKind::Soft:
		{
			const bool bSoft = R.Kind == EFPPlacementKind::Soft;
			if (Mesh && R.Param.StartsWith(TEXT("trunk=")))
			{
				// Trees: the canopy never blocks; the visible trunk does (a capsule exactly round it, C2).
				AddMesh(Name, Mesh, R.Location, R.Yaw, R.Scale, Mat, false, false);
				const float Radius = FCString::Atof(*R.Param.Mid(6));
				UCapsuleComponent* Trunk = NewObject<UCapsuleComponent>(this, FName(*(Name + TEXT("_Trunk"))));
				Trunk->SetupAttachment(RootComponent);
				Trunk->InitCapsuleSize(Radius, 160.0f);
				Trunk->SetWorldLocation(R.Location + FVector(0, 0, 160.0f));
				Trunk->SetCollisionProfileName(TEXT("BlockAll"));
				Trunk->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
				Trunk->CanCharacterStepUpOn = ECB_No;
				Trunk->SetHiddenInGame(true);
				Trunk->RegisterComponent();
				AddInstanceComponent(Trunk);
			}
			else if (Mesh && R.Param.StartsWith(TEXT("pillars=")))
			{
				// Gate arches: only the two pillars block; the gate mouth between them stays open (safe spawns, C2).
				AddMesh(Name, Mesh, R.Location, R.Yaw, R.Scale, Mat, false, false);
				const float Half = FCString::Atof(*R.Param.Mid(8));
				for (const float Side : { -1.0f, 1.0f })
				{
					UBoxComponent* Pillar = NewObject<UBoxComponent>(this, FName(*FString::Printf(TEXT("%s_Pillar%d"), *Name, Side > 0 ? 1 : 0)));
					Pillar->SetupAttachment(RootComponent);
					Pillar->SetBoxExtent(FVector(20.0f, 20.0f, 165.0f));
					Pillar->SetWorldLocationAndRotation(R.Location + FRotator(0.0f, R.Yaw, 0.0f).RotateVector(FVector(0.0f, Side * Half, 165.0f)), FRotator(0.0f, R.Yaw, 0.0f));
					Pillar->SetCollisionProfileName(TEXT("BlockAll"));
					Pillar->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
					Pillar->CanCharacterStepUpOn = ECB_No;
					Pillar->SetHiddenInGame(true);
					Pillar->RegisterComponent();
					AddInstanceComponent(Pillar);
				}
			}
			else if (Mesh)
			{
				AddMesh(Name, Mesh, R.Location, R.Yaw, R.Scale, Mat, R.bCollide && !bSoft, bSoft);
			}
			else
			{
				// Box sized in metres, bottom on Location.
				const FVector Size = R.Scale * 100.0f;
				AddMesh(Name, Cube, R.Location + FVector(0, 0, Size.Z * 0.5f), R.Yaw, R.Scale, Mat, R.bCollide && !bSoft, bSoft);
			}
			break;
		}
		case EFPPlacementKind::Water:
		{
			const FVector Half = R.Scale * 50.0f;
			WaterBoxes.Add(FBox(R.Location - FVector(Half.X, Half.Y, 200.0f), R.Location + FVector(Half.X, Half.Y, 200.0f)));
			UStaticMeshComponent* W = AddMesh(Name, Mesh ? Mesh : Cube, R.Location + FVector(0, 0, Mesh ? 0.0f : -1.0f), R.Yaw,
				Mesh ? R.Scale : FVector(R.Scale.X, R.Scale.Y, 0.08f), Mat, false, true);
			W->SetCastShadow(false);
			W->ComponentTags.Add(TEXT("FP.Water"));
			break;
		}
		case EFPPlacementKind::Nest:
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AFPNest* N = GetWorld()->SpawnActorDeferred<AFPNest>(AFPNest::StaticClass(), FTransform(FRotator(0, R.Yaw, 0), R.Location), this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (N)
			{
				N->Setup(FCString::Atoi(*R.Param.Left(1)), R.Scale.X * 100.0f, FText::FromString(R.Param.Mid(2)));
				N->FinishSpawning(FTransform(FRotator(0, R.Yaw, 0), R.Location));
			}
			break;
		}
		case EFPPlacementKind::Light:
		{
			const TArray<FString> V = Split(R.Param);
			UPointLightComponent* L = NewObject<UPointLightComponent>(this, FName(*Name));
			L->SetupAttachment(RootComponent);
			L->SetWorldLocation(R.Location);
			L->SetIntensityUnits(ELightUnits::Candelas);
			L->SetIntensity((V.Num() > 0 ? FCString::Atof(*V[0]) : 20.0f) * LampIntensityScale);
			L->SetUseTemperature(true);
			L->SetTemperature(V.Num() > 1 ? FCString::Atof(*V[1]) : 3200.0f);
			L->SetAttenuationRadius(V.Num() > 2 ? FCString::Atof(*V[2]) : 600.0f);
			// Practicals cast their own soft shadows (2.5.18); few lamps, small radius.
			L->SetCastShadows(bLampShadows);
			L->SetSourceRadius(8.0f);
			L->RegisterComponent();
			AddInstanceComponent(L);
			if (Mesh)
			{
				AddMesh(Name + TEXT("_Bulb"), Mesh, R.Location, R.Yaw, R.Scale, Mat, false, true);
			}
			break;
		}
		case EFPPlacementKind::Scatter:
		{
			if (!Mesh)
			{
				break;
			}
			const TArray<FString> V = Split(R.Param);
			const int32 Count = V.Num() > 0 ? FCString::Atoi(*V[0]) : 10;
			const float Radius = V.Num() > 1 ? FCString::Atof(*V[1]) : 300.0f;
			FRandomStream Rand(V.Num() > 2 ? FCString::Atoi(*V[2]) : Row);
			UHierarchicalInstancedStaticMeshComponent* H = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, FName(*Name));
			H->SetStaticMesh(Mesh);
			H->SetupAttachment(RootComponent);
			H->SetMobility(EComponentMobility::Static);
			MarkFoliage(H, Mesh);
			if (Mat)
			{
				H->SetMaterial(0, Mat);
			}
			H->SetCollisionEnabled(R.bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			if (R.bCollide)
			{
				H->SetCollisionProfileName(TEXT("BlockAll"));
				H->CanCharacterStepUpOn = ECB_No;
			}
			else
			{
				H->ComponentTags.Add(TEXT("NoCollide"));
			}
			H->RegisterComponent();
			AddInstanceComponent(H);
			for (int32 I = 0; I < Count; ++I)
			{
				const float A = Rand.FRandRange(0.0f, 2.0f * PI);
				const float D = Radius * FMath::Sqrt(Rand.FRand());
				const FVector P = R.Location + FVector(FMath::Cos(A) * D, FMath::Sin(A) * D, 0.0f);
				const float S = Rand.FRandRange(0.75f, 1.25f);
				H->AddInstance(FTransform(FRotator(0.0f, Rand.FRandRange(0.0f, 360.0f), 0.0f), P, R.Scale * S), true);
			}
			++Built;
			break;
		}
		case EFPPlacementKind::Duck:
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (AFPDuck* D = GetWorld()->SpawnActor<AFPDuck>(R.Location, FRotator(0, R.Yaw, 0), SP))
			{
				const TArray<FString> V = Split(R.Param);
				D->Setup(V.Num() > 0 ? FCString::Atof(*V[0]) : 300.0f, V.Num() > 1 ? FCString::Atof(*V[1]) : 30.0f);
			}
			break;
		}
		case EFPPlacementKind::Board:
		{
			// The name on both faces of the gate board, centred on the board (not inside it or above its top edge).
			const FVector Fwd = FRotator(0.0f, R.Yaw, 0.0f).Vector();
			const FVector Centre(R.Location.X, R.Location.Y, R.Location.Z - BoardTextDrop);
			for (int32 Face = 0; Face < 2; ++Face)
			{
				UTextRenderComponent* T = NewObject<UTextRenderComponent>(this, FName(*FString::Printf(TEXT("%s_%d"), *Name, Face)));
				T->SetupAttachment(RootComponent);
				T->SetWorldLocationAndRotation(Centre + Fwd * (Face == 0 ? BoardTextOut : -BoardTextOut), FRotator(0.0f, R.Yaw + (Face == 0 ? 0.0f : 180.0f), 0.0f));
				T->SetHorizontalAlignment(EHTA_Center);
				T->SetVerticalAlignment(EVRTA_TextCenter);
				T->SetWorldSize(R.Scale.X > 0.0f ? R.Scale.X * 0.85f : 34.0f);
				T->SetText(FText::FromString(R.Param));
				// Dark council ink on the cream board face (cream on cream read as blank).
				T->SetTextRenderColor(FColor(24, 40, 30));
				T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				T->ComponentTags.Add(TEXT("NoCollide"));
				if (Mat)
				{
					T->SetTextMaterial(Mat);
				}
				T->RegisterComponent();
				AddInstanceComponent(T);
			}
			break;
		}
		}
	});
	// Gate boards: the name goes on the camera-side cream face of its arch board (the layout yaw ignores the arch).
	{
		TInlineComponentArray<UTextRenderComponent*> Texts(this);
		TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
		for (UTextRenderComponent* T : Texts)
		{
			FString Base = T->GetName();
			if (!Base.StartsWith(TEXT("P_Board_")))
			{
				continue;
			}
			const bool bBack = Base.EndsWith(TEXT("_1"));
			Base = Base.LeftChop(2).Replace(TEXT("Board_"), TEXT("Arch_"));
			for (UStaticMeshComponent* A : Meshes)
			{
				if (A->GetName() == Base)
				{
					// One name per board, on the face toward the fixed camera side (the park is always seen from the
					// south-west). The other copy is removed so
					// nothing shows through the board mirrored.
					FVector N = (A->GetForwardVector() * FVector(1, 1, 0)).GetSafeNormal();
					if (FVector::DotProduct(N, FRotator(0.0f, ViewerYaw, 0.0f).Vector()) < 0.0f)
					{
						N = -N;
					}
					if (bBack)
					{
						T->DestroyComponent();
						break;
					}
					const FVector At = A->GetComponentLocation();
					// Checked in frame: a text render reads correctly when its +X points toward the reader.
					T->SetWorldLocationAndRotation(FVector(At.X, At.Y, At.Z + 300.0f) + N * BoardTextOut, FRotator(0.0f, N.Rotation().Yaw, 0.0f));
				}
			}
		}
	}
	// Toon sky: an unlit gradient dome and a few flat cloud puffs on the far side (no collision, no shadow).
	if (UMaterialInterface* SkyMat = FPFeedback::FindMaterial(this, TEXT("SkyDome")))
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UStaticMeshComponent* Dome = AddMesh(TEXT("SkyDome"), Sphere, FVector(0, 0, -2000.0f), 0.0f, FVector(600.0f), SkyMat, false, true);
		Dome->SetCastShadow(false);
		Dome->bAffectDistanceFieldLighting = false;
		UMaterialInterface* CloudMat = FPFeedback::FindMaterial(this, TEXT("Cloud"));
		FRandomStream R(5);
		for (int32 I = 0; I < 9; ++I)
		{
			const float A = FMath::DegreesToRadians(R.FRandRange(-20.0f, 110.0f));
			const float D = R.FRandRange(14000.0f, 22000.0f);
			for (int32 J = 0; J < 3; ++J)
			{
				const float Sc = R.FRandRange(10.0f, 18.0f) * (1.0f - 0.25f * J);
				const FVector P(FMath::Cos(A) * D + J * R.FRandRange(500.0f, 900.0f), FMath::Sin(A) * D + J * R.FRandRange(-300.0f, 300.0f), R.FRandRange(3500.0f, 6500.0f) + J * 80.0f);
				UStaticMeshComponent* CloudC = AddMesh(FString::Printf(TEXT("Cloud_%d_%d"), I, J), Sphere, P, 0.0f, FVector(Sc * 1.8f, Sc * 1.4f, Sc * 0.55f), CloudMat, false, true);
				CloudC->SetCastShadow(false);
			}
		}
	}
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (Sun && Sun->CastShadows)
		{
			Sun->LightSourceAngle = SunSourceAngle;
			Sun->ContactShadowLength = ContactShadowLength;
			Sun->MarkRenderStateDirty();
		}
	}
	// 2.5.18 grounding: screen-space AO in the unbound look volume (feet, props and decks sit in soft occlusion).
	for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It)
	{
		if (It->bUnbound)
		{
			It->Settings.bOverride_AmbientOcclusionIntensity = true;
			It->Settings.AmbientOcclusionIntensity = AOIntensity;
			It->Settings.bOverride_AmbientOcclusionRadius = true;
			It->Settings.AmbientOcclusionRadius = AORadius;
		}
	}
	UE_LOG(LogFP, Log, TEXT("[FP] Park built: %d rows, %d components, %d water boxes"), Row, Built, WaterBoxes.Num());
}

bool AFPPark::IsWater(const UObject* WorldContext, const FVector& Point)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return false;
	}
	static TWeakObjectPtr<AFPPark> Cached;
	if (!Cached.IsValid() || Cached->GetWorld() != World)
	{
		Cached = nullptr;
		for (TActorIterator<AFPPark> It(World); It; ++It)
		{
			Cached = *It;
			break;
		}
	}
	const AFPPark* Park = Cached.Get();
	if (!Park)
	{
		return false;
	}
	bool bIn = false;
	for (const FBox& B : Park->WaterBoxes)
	{
		if (B.IsInsideXY(Point))
		{
			bIn = true;
			break;
		}
	}
	if (!bIn)
	{
		return false;
	}
	const UFPMatchConfig* C = UFPMatchConfig::Get(WorldContext);
	for (TActorIterator<AFPNest> It(World); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), Point) < C->IslandRadius - 10.0f)
		{
			return false;
		}
	}
	if (const AFPLaneGraph* G = AFPLaneGraph::Get(WorldContext))
	{
		FVector P;
		float Along = 0.0f;
		const int32 E = G->ClosestEdge(Point, 140.0f, P, Along);
		if (E != INDEX_NONE && G->Edges()[E].bBoardwalk && FVector::Dist2D(P, Point) < G->Edges()[E].Width * 0.5f)
		{
			return false;
		}
	}
	return true;
}

void AFPPark::NestCentres(const UObject* WorldContext, TArray<FVector>& Out)
{
	Out.Reset();
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	Out.SetNum(3);
	for (TActorIterator<AFPNest> It(World); It; ++It)
	{
		if (Out.IsValidIndex(It->GetIndex()))
		{
			Out[It->GetIndex()] = It->GetActorLocation();
		}
	}
}

