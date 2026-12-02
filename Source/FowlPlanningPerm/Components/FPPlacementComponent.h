// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/FPTypes.h"
#include "FPPlacementComponent.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class AFPDefence;

/**
 * Bread and placement (P13 + new system #2): the goose's purse, the selected defence, the ground cursor and the
 * placement ghost (violet = valid, red-orange = not, with the reason). Screens and signs snap to the nearest lane;
 * sprinklers sit on free ground out of the water. RMB tears up the nearest own sign for half its cost back.
 */
UCLASS(ClassGroup = (FP), meta = (BlueprintSpawnableComponent))
class FOWLPLANNINGPERM_API UFPPlacementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFPPlacementComponent();

	int32 GetBread() const { return Bread; }
	void AddBread(int32 Amount, const FVector& At);
	EFPDefenceKind GetSelected() const { return Selected; }
	void Select(EFPDefenceKind Kind);
	void Cycle(int32 Direction);
	void SetAim(const FVector& Point) { Aim = Point; }
	FVector GetAim() const { return Aim; }
	int32 CountPlaced(EFPDefenceKind Kind) const;
	bool CanPlace(EFPDefenceKind Kind, const FVector& Point, FVector* OutSnapped, FText* OutWhy, int32* OutEdge = nullptr, FVector* OutDir = nullptr) const;
	/** Places the selected defence at the aim point. Returns true on success. */
	bool Place();
	bool TearUp(class AFPDefence* Sign);
	class AFPDefence* NearestOwnSign(const FVector& Point, float MaxDist) const;
	void SetGhostEnabled(bool bEnabled) { bGhost = bEnabled; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

private:
	void BuildGhosts();

	int32 Bread = 6;
	EFPDefenceKind Selected = EFPDefenceKind::Screen;
	FVector Aim = FVector::ZeroVector;
	bool bGhost = true;
	float DeniedFlash = 0.0f;
	mutable FString LastBlocker;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Ghosts;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> GhostRing;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RingMID;
};
