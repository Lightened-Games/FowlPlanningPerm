// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPNest.generated.h"

class UStaticMeshComponent;
class UTextRenderComponent;
class UMaterialInstanceDynamic;

/**
 * A nesting island (P5 accumulating threat): surveyors standing at its fence slots raise its fence; influencers filming
 * there speed them up; the goose standing on the island pecks the tape down. 100 % locks it for good.
 * The fence is shown in the world: posts and orange netting rise round the nest mound as the percentage climbs.
 */
UCLASS()
class FOWLPLANNINGPERM_API AFPNest : public AActor
{
	GENERATED_BODY()

public:
	AFPNest();

	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<UStaticMeshComponent> Island;
	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<UStaticMeshComponent> Mound;
	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<UStaticMeshComponent> Gauge;
	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<UTextRenderComponent> NameBoard;

	/** Solid nest mound radius (cm): nobody stands inside the fence ring. */
	UPROPERTY(EditAnywhere, Category = "Tuning") float MoundRadius = 200.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning") int32 Posts = 12;

	void Setup(int32 InIndex, float InIslandRadius, const FText& InName);

	int32 GetIndex() const { return Index; }
	float GetFence() const { return Fence; }
	bool IsFenced() const { return bFenced; }
	bool IsGuarded() const { return bGuarded; }
	int32 WorkersNow() const { return Workers; }
	FText GetNestName() const { return NestName; }

	/** Claims a free fence slot (index) or INDEX_NONE when all are taken. */
	int32 ClaimSlot(AActor* Visitor);
	void ReleaseSlot(AActor* Visitor);
	FVector SlotLocation(int32 Slot) const;
	/** Visitors report each tick while they stand at their slot working. */
	void ReportWork(AActor* Visitor, bool bInfluencer);
	/** Active-state gate: fence only moves during play. */
	void SetLive(bool bInLive) { bLive = bInLive; }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void BuildLook();
	void UpdatePosts(float Dt);

	int32 Index = 0;
	float IslandRadius = 375.0f;
	FText NestName;
	float Fence = 0.0f;
	bool bFenced = false;
	bool bGuarded = false;
	bool bLive = false;
	int32 Workers = 0;
	int32 SurveyorReports = 0;
	int32 InfluencerReports = 0;
	float RiseClock = 0.0f;
	float GuardClock = 0.0f;
	int32 PostsShown = -1;
	TArray<float> PostRise;
	TArray<FVector> PostBase;
	TArray<FVector> NetBase;
	TArray<TWeakObjectPtr<AActor>> Slots;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PostMeshes;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> NetMeshes;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GaugeMID;
};
