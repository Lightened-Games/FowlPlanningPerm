// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPDuck.generated.h"

class UFPBirdBodyComponent;

/**
 * A smug mallard paddling a slow loop on the pond (life layer, PLAN 17b). It paddles away from a honk and turns its head
 * to watch the goose. No collision: it is scenery on the water, not an obstacle (tagged NoCollide).
 */
UCLASS()
class FOWLPLANNINGPERM_API AFPDuck : public AActor
{
	GENERATED_BODY()

public:
	AFPDuck();

	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<UFPBirdBodyComponent> Bird;

	void Setup(float InRadius, float InSpeed);
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION() void HandleHonk(FVector Location, FVector Forward, int32 Scared);

	FVector Centre = FVector::ZeroVector;
	float Radius = 300.0f;
	float Speed = 30.0f;
	float Angle = 0.0f;
	float Flee = 0.0f;
	FVector FleeDir = FVector::ZeroVector;
	FVector Last = FVector::ZeroVector;
};
