// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPBreadCrumb.generated.h"

class UStaticMeshComponent;

/**
 * Bread dropped by a scared visitor (P11). Auto-picked when the goose waddles within reach (logic table: the only
 * auto-pickup in the game). Fades after its lifetime: the clock that makes chasing a trade-off.
 */
UCLASS()
class FOWLPLANNINGPERM_API AFPBreadCrumb : public AActor
{
	GENERATED_BODY()

public:
	AFPBreadCrumb();

	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<UStaticMeshComponent> Mesh;

	void Launch(const FVector& Velocity) { Vel = Velocity; }
	int32 Value = 1;
	/** Seconds left before it goes stale (read by the bot). */
	float LifeLeft() const { return Life; }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	FVector Vel = FVector::ZeroVector;
	float Life = 8.0f;
	float Age = 0.0f;
	bool bTaken = false;
	float TakenT = 0.0f;
	FVector TakenFrom = FVector::ZeroVector;
	float Spin = 0.0f;
};
