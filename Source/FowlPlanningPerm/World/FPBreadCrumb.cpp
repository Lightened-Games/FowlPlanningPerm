// Copyright Fowl Planning Permission. All Rights Reserved.

#include "World/FPBreadCrumb.h"
#include "Components/FPPlacementComponent.h"
#include "Data/FPMatchConfig.h"
#include "Feedback/FPFeedback.h"
#include "Framework/FPEventSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"

AFPBreadCrumb::AFPBreadCrumb()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(true);
	// A pickup the goose walks over on purpose: no blocking collision by design (C2 exception, logic table).
	Tags.Add(TEXT("NoCollide"));
	Tags.Add(TEXT("FP.Crumb"));
}

void AFPBreadCrumb::BeginPlay()
{
	Super::BeginPlay();
	Life = UFPMatchConfig::Get(this)->CrumbLifetime;
	Spin = FMath::FRandRange(-260.0f, 260.0f);
	if (UStaticMesh* M = FPFeedback::FindMesh(this, TEXT("Bread")))
	{
		Mesh->SetStaticMesh(M);
	}
	else
	{
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Mesh->SetWorldScale3D(FVector(0.16f, 0.12f, 0.07f));
		if (UMaterialInterface* Mat = FPFeedback::FindMaterial(this, TEXT("Bread")))
		{
			Mesh->SetMaterial(0, Mat);
		}
	}
}

void AFPBreadCrumb::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	FVector P = GetActorLocation();
	if (bTaken)
	{
		// Tween into the goose's beak, then gone.
		TakenT += DeltaSeconds / 0.22f;
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const FVector To = PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() + FVector(0, 0, 30) : P;
		SetActorLocation(FMath::Lerp(TakenFrom, To, FMath::Clamp(TakenT, 0.0f, 1.0f)));
		SetActorScale3D(FVector(FMath::Max(0.05f, 1.0f - TakenT)));
		if (TakenT >= 1.0f)
		{
			Destroy();
		}
		return;
	}
	// A short ballistic hop out of the dropped bag, then it lies on the ground.
	if (!Vel.IsNearlyZero())
	{
		Vel.Z -= 980.0f * DeltaSeconds;
		P += Vel * DeltaSeconds;
		if (P.Z <= 9.0f)
		{
			P.Z = 9.0f;
			Vel = Vel.Z < -120.0f ? FVector(Vel.X * 0.4f, Vel.Y * 0.4f, -Vel.Z * 0.3f) : FVector::ZeroVector;
		}
		SetActorLocation(P);
		AddActorWorldRotation(FRotator(0.0f, Spin * DeltaSeconds, 0.0f));
	}
	Life -= DeltaSeconds;
	if (Life <= 1.0f)
	{
		// Stale: shrink and blink out over the last second.
		SetActorScale3D(FVector(FMath::Max(0.05f, Life)));
		if (Life <= 0.0f)
		{
			Destroy();
			return;
		}
	}
	if (Age < 0.35f)
	{
		return;
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APawn* Goose = PC ? PC->GetPawn() : nullptr;
	UFPPlacementComponent* Wallet = Goose ? Goose->FindComponentByClass<UFPPlacementComponent>() : nullptr;
	if (Wallet && FVector::Dist2D(Goose->GetActorLocation(), P) <= UFPMatchConfig::Get(this)->CrumbPickupRadius)
	{
		bTaken = true;
		TakenFrom = P;
		Wallet->AddBread(Value, P);
		if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
		{
			E->OnCrumbEaten.Broadcast(P, (float)Value);
		}
	}
}
