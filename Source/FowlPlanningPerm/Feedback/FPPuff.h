// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPPuff.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/**
 * Lightweight toon effects without Niagara assets (P37 spirit): a few engine shapes under our own translucent
 * materials, animated in code and gone in about a second. Presets: HonkRing, Splash, Ripple, Dust, Feathers, Spray.
 * No collision (NoCollide); nothing here is ever an obstacle.
 */
UCLASS()
class FOWLPLANNINGPERM_API AFPPuff : public AActor
{
	GENERATED_BODY()

public:
	AFPPuff();

	static void Spawn(const UObject* Ctx, FName Preset, const FVector& Location, const FRotator& Rotation, float Scale);

	virtual void Tick(float DeltaSeconds) override;

private:
	struct FBit
	{
		UStaticMeshComponent* Mesh = nullptr;
		UMaterialInstanceDynamic* MID = nullptr;
		FVector Vel = FVector::ZeroVector;
		FVector Size0 = FVector(0.1f);
		FVector Size1 = FVector(0.1f);
		float Gravity = 0.0f;
		float Spin = 0.0f;
		bool bRing = false;
	};

	void Setup(FName Preset, float Scale);
	FBit& AddBit(bool bRing, const FLinearColor& Colour, const FVector& Size0, const FVector& Size1, const FVector& Offset, const FVector& Vel, float Gravity = 0.0f);

	TArray<FBit> Bits;
	float Age = 0.0f;
	float Life = 0.8f;
	float Opacity = 0.7f;
};
