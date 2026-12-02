// Copyright Fowl Planning Permission. All Rights Reserved.

#include "World/FPDuck.h"
#include "Animation/FPBirdBodyComponent.h"
#include "Framework/FPEventSubsystem.h"
#include "Engine/World.h"

AFPDuck::AFPDuck()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Bird = CreateDefaultSubobject<UFPBirdBodyComponent>(TEXT("Bird"));
	Bird->SetupAttachment(RootComponent);
	Tags.Add(TEXT("NoCollide"));
	Tags.Add(TEXT("FP.Duck"));
}

void AFPDuck::Setup(float InRadius, float InSpeed)
{
	Radius = FMath::Max(InRadius, 50.0f);
	Speed = InSpeed;
}

void AFPDuck::BeginPlay()
{
	Super::BeginPlay();
	Centre = GetActorLocation();
	Angle = FMath::FRandRange(0.0f, 2.0f * PI);
	Bird->Species = EFPBirdSpecies::Duck;
	Bird->Size = 0.62f;
	Bird->Build();
	Last = GetActorLocation();
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnHonk.AddDynamic(this, &AFPDuck::HandleHonk);
	}
}

void AFPDuck::HandleHonk(FVector Location, FVector Forward, int32 Scared)
{
	const FVector To = (GetActorLocation() - Location) * FVector(1, 1, 0);
	if (To.Size() < 900.0f)
	{
		Flee = 1.6f;
		FleeDir = To.GetSafeNormal();
	}
}

void AFPDuck::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FVector P;
	if (Flee > 0.0f)
	{
		// Paddle off in a huff, then drift back onto the loop.
		Flee -= DeltaSeconds;
		P = GetActorLocation() + FleeDir * 160.0f * DeltaSeconds;
		const FVector Off = P - Centre;
		Angle = FMath::Atan2(Off.Y, Off.X);
	}
	else
	{
		Angle += Speed / Radius * DeltaSeconds;
		const FVector Want = Centre + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * Radius;
		P = FMath::VInterpTo(GetActorLocation(), Want, DeltaSeconds, 1.5f);
	}
	const FVector V = (P - Last) / FMath::Max(DeltaSeconds, 0.001f);
	Last = P;
	SetActorLocation(P);
	if (V.Size2D() > 3.0f)
	{
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.0f, V.Rotation().Yaw, 0.0f), DeltaSeconds, 3.0f));
	}
	Bird->SetMotion(V, true);
}
