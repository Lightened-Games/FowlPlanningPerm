// Copyright Fowl Planning Permission. All Rights Reserved.

#include "Feedback/FPPuff.h"
#include "Feedback/FPFeedback.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

AFPPuff::AFPPuff()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Tags.Add(TEXT("NoCollide"));
	SetActorEnableCollision(false);
}

void AFPPuff::Spawn(const UObject* Ctx, FName Preset, const FVector& Location, const FRotator& Rotation, float Scale)
{
	UWorld* World = Ctx ? Ctx->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AFPPuff* A = World->SpawnActor<AFPPuff>(Location, FRotator(0.0f, Rotation.Yaw, 0.0f), P))
	{
		A->Setup(Preset, Scale);
	}
}

AFPPuff::FBit& AFPPuff::AddBit(bool bRing, const FLinearColor& Colour, const FVector& Size0, const FVector& Size1, const FVector& Offset, const FVector& Vel, float Gravity)
{
	// Strong refs: a raw static pointer was garbage-collected once no puff used the mesh, and the next splash crashed
	// ("Pure virtual function being called" in SetCollisionEnabled, 2026-11-20).
	static TStrongObjectPtr<UStaticMesh> Sphere(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	static TStrongObjectPtr<UStaticMesh> Cyl(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	FBit B;
	B.Mesh = NewObject<UStaticMeshComponent>(this);
	B.Mesh->SetStaticMesh(bRing ? Cyl.Get() : Sphere.Get());
	B.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	B.Mesh->SetCastShadow(false);
	B.Mesh->ComponentTags.Add(TEXT("NoCollide"));
	B.Mesh->SetupAttachment(RootComponent);
	B.Mesh->SetRelativeLocation(Offset);
	B.Mesh->SetRelativeScale3D(Size0);
	B.Mesh->RegisterComponent();
	if (UMaterialInterface* M = FPFeedback::FindMaterial(this, bRing ? TEXT("PuffRing") : TEXT("Puff")))
	{
		B.MID = UMaterialInstanceDynamic::Create(M, this);
		B.MID->SetVectorParameterValue(TEXT("Color"), Colour);
		B.MID->SetScalarParameterValue(TEXT("Opacity"), Opacity);
		B.Mesh->SetMaterial(0, B.MID);
	}
	B.Vel = Vel;
	B.Size0 = Size0;
	B.Size1 = Size1;
	B.Gravity = Gravity;
	B.bRing = bRing;
	Bits.Add(B);
	return Bits.Last();
}

void AFPPuff::Setup(FName Preset, float Scale)
{
	const float S = FMath::Max(Scale, 0.1f);
	const FLinearColor White(1.0f, 0.98f, 0.92f);
	const FLinearColor Water(0.75f, 0.95f, 1.0f);
	const FLinearColor Dust(0.85f, 0.78f, 0.62f);
	const FLinearColor Violet(0.27f, 0.07f, 1.0f);
	if (Preset == TEXT("HonkRing"))
	{
		// The honk's shockwave: a flat ring racing out over the ground, plus a second faint one behind it.
		Life = 0.45f;
		Opacity = 0.7f;
		AddBit(true, White, FVector(1.0f, 1.0f, 0.01f), FVector(8.6f, 8.6f, 0.01f) * S, FVector(0, 0, -40), FVector::ZeroVector);
		AddBit(true, Violet, FVector(0.6f, 0.6f, 0.01f), FVector(6.0f, 6.0f, 0.01f) * S, FVector(0, 0, -38), FVector::ZeroVector);
	}
	else if (Preset == TEXT("Splash") || Preset == TEXT("Spray"))
	{
		const bool bSpray = Preset == TEXT("Spray");
		Life = bSpray ? 1.1f : 0.6f;
		Opacity = 0.75f;
		AddBit(true, Water, FVector(0.4f, 0.4f, 0.01f), FVector(bSpray ? 9.0f : 3.2f, bSpray ? 9.0f : 3.2f, 0.01f) * S, FVector(0, 0, 4), FVector::ZeroVector);
		const int32 N = bSpray ? 16 : 7;
		for (int32 I = 0; I < N; ++I)
		{
			const float A = 2.0f * PI * I / N + FMath::FRandRange(-0.2f, 0.2f);
			const float Out = bSpray ? FMath::FRandRange(260.0f, 420.0f) : FMath::FRandRange(80.0f, 160.0f);
			const float Up = bSpray ? FMath::FRandRange(420.0f, 620.0f) : FMath::FRandRange(220.0f, 360.0f);
			const float R = FMath::FRandRange(0.08f, 0.14f) * S;
			AddBit(false, Water, FVector(R), FVector(R * 0.5f), FVector(0, 0, bSpray ? 90.0f : 10.0f),
				FVector(FMath::Cos(A) * Out, FMath::Sin(A) * Out, Up) * S, 980.0f);
		}
	}
	else if (Preset == TEXT("Ripple"))
	{
		Life = 0.9f;
		Opacity = 0.45f;
		AddBit(true, Water, FVector(0.3f, 0.3f, 0.01f), FVector(1.8f, 1.8f, 0.01f) * S, FVector::ZeroVector, FVector::ZeroVector);
	}
	else if (Preset == TEXT("Dust"))
	{
		Life = 0.7f;
		Opacity = 0.5f;
		for (int32 I = 0; I < 6; ++I)
		{
			const float A = 2.0f * PI * I / 6.0f;
			AddBit(false, Dust, FVector(0.2f) * S, FVector(0.75f) * S, FVector(FMath::Cos(A) * 30.0f, FMath::Sin(A) * 30.0f, 10.0f) * S,
				FVector(FMath::Cos(A) * 90.0f, FMath::Sin(A) * 90.0f, 60.0f) * S);
		}
	}
	else if (Preset == TEXT("Feathers"))
	{
		Life = 1.0f;
		Opacity = 0.85f;
		for (int32 I = 0; I < 6; ++I)
		{
			const float A = FMath::FRandRange(0.0f, 2.0f * PI);
			FBit& B = AddBit(false, I % 2 ? White : FLinearColor(0.45f, 0.4f, 0.34f), FVector(0.07f, 0.03f, 0.01f) * S * 1.6f, FVector(0.05f, 0.02f, 0.01f) * S * 1.6f,
				FVector(0, 0, 50), FVector(FMath::Cos(A) * 120.0f, FMath::Sin(A) * 120.0f, FMath::FRandRange(120.0f, 220.0f)), 260.0f);
			B.Spin = FMath::FRandRange(-500.0f, 500.0f);
		}
	}
	else
	{
		Life = 0.01f;
	}
}

void AFPPuff::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float T = FMath::Clamp(Age / Life, 0.0f, 1.0f);
	const float Ease = 1.0f - FMath::Pow(1.0f - T, 3.0f);
	for (FBit& B : Bits)
	{
		B.Vel.Z -= B.Gravity * DeltaSeconds;
		FVector P = B.Mesh->GetRelativeLocation() + B.Vel * DeltaSeconds;
		if (B.Gravity > 0.0f && P.Z < 2.0f)
		{
			P.Z = 2.0f;
			B.Vel = FVector::ZeroVector;
		}
		B.Mesh->SetRelativeLocation(P);
		B.Mesh->SetRelativeScale3D(FMath::Lerp(B.Size0, B.Size1, Ease));
		if (B.Spin != 0.0f)
		{
			B.Mesh->AddRelativeRotation(FRotator(B.Spin * DeltaSeconds, B.Spin * 0.7f * DeltaSeconds, 0.0f));
		}
		if (B.MID)
		{
			B.MID->SetScalarParameterValue(TEXT("Opacity"), Opacity * (1.0f - T));
		}
	}
	if (Age >= Life)
	{
		Destroy();
	}
}
