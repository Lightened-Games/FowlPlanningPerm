// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Data/FPTypes.h"
#include "FPDefence.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class UMaterialInstanceDynamic;

/**
 * A defence the goose bought (PLAN 4 rule 2, new system #2):
 *  - Reed screen: stands across a lane and blocks it; visitors re-route, or dismantle it when no other way is left.
 *  - Consultation sign: stands beside a lane; every visitor passing stops for an "approval", one at a time (a queue).
 *  - Sprinkler valve: fires on its own when a crowd comes near, soaking them (they panic) and flooding signs in range.
 * The swan removes any of them; RMB tears up a sign for half its cost back.
 */
UCLASS()
class FOWLPLANNINGPERM_API AFPDefence : public AActor
{
	GENERATED_BODY()

public:
	AFPDefence();

	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<UBoxComponent> Blocker;
	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<UStaticMeshComponent> Body;
	/** Range ring (sprinkler trigger / flood radius), shown while placing nearby and when it fires. */
	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<UStaticMeshComponent> Ring;

	/** Set before FinishSpawning. */
	void Init(EFPDefenceKind InKind, int32 InEdge, const FVector& LaneDir);

	EFPDefenceKind GetKind() const { return Kind; }
	int32 GetEdge() const { return Edge; }
	bool IsRemoved() const { return bRemoved; }
	/** 0..1 dismantle (screen) or removal (swan) progress. */
	float GetDamage() const { return FMath::Max(Dismantle, SwanProgress); }
	int32 ChargesLeft() const { return Charges; }

	/** Sign: one visitor at a time gets its approval; returns true when Visitor may walk on. */
	bool ProcessApproval(AActor* Visitor, float DeltaSeconds);
	bool HasApproved(const AActor* Visitor) const { return Approved.Contains(Visitor); }
	bool IsBusy() const { return Current.IsValid(); }
	/** Screen: a visitor stuck behind it works at it. */
	void AddDismantle(float DeltaSeconds);
	/** Swan: returns true when removed. */
	bool AddSwanWork(float DeltaSeconds);
	void Remove(EFPLossReason Reason);
	void ShowRing(float Seconds);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void TickSprinkler(float Dt);
	void Fire();
	void BuildLook();

	EFPDefenceKind Kind = EFPDefenceKind::Screen;
	int32 Edge = INDEX_NONE;
	FVector Dir = FVector::ForwardVector;
	bool bRemoved = false;
	float Dismantle = 0.0f;
	int32 DismantlersThisFrame = 0;
	float SwanProgress = 0.0f;
	int32 Charges = 3;
	float Cooldown = 0.0f;
	float EmptyClock = -1.0f;
	float RingLeft = 0.0f;
	float SprayLeft = 0.0f;
	float Wobble = 0.0f;
	float RemoveAge = -1.0f;
	FVector RemoveScale = FVector::OneVector;
	FVector RemoveBase = FVector::ZeroVector;
	TWeakObjectPtr<AActor> Current;
	float CurrentWait = 0.0f;
	TSet<TWeakObjectPtr<const AActor>> Approved;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RingMID;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
};
