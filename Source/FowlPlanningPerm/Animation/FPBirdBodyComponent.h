// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "FPBirdBodyComponent.generated.h"

class UStaticMeshComponent;

UENUM()
enum class EFPBirdSpecies : uint8
{
	Goose,
	Swan,
	Duck
};

/**
 * A kinematic multi-part toon bird (D11): body, three neck segments, head, beak, wings, tail, legs and webbed feet as
 * separate generated meshes, animated in code. The waddle is stride-locked: each foot is planted at a world point
 * and only the swinging foot moves, so feet cannot slide (C3 by construction). Legs stretch hip -> foot.
 * In water the legs tuck under, the body sinks to the waterline and bobs. Honk = neck thrust + beak gape + wing flare.
 * Origin of the component = the ground under the bird.
 */
UCLASS(ClassGroup = (FP), meta = (BlueprintSpawnableComponent))
class FOWLPLANNINGPERM_API UFPBirdBodyComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UFPBirdBodyComponent();

	UPROPERTY(EditAnywhere, Category = "Tuning") EFPBirdSpecies Species = EFPBirdSpecies::Goose;
	/** Overall size (goose = 1). */
	UPROPERTY(EditAnywhere, Category = "Tuning") float Size = 1.0f;
	/** Ground distance per step (cm, scaled by Size): the stride lock. */
	UPROPERTY(EditAnywhere, Category = "Tuning") float StrideLength = 36.0f; // D83: ~4 steps/s at the 150 cm/s walk (28 at 200 cm/s was 7 steps/s, scurrying)
	UPROPERTY(EditAnywhere, Category = "Tuning") float MinStepTime = 0.09f;
	/** Pelvis sits this much lower (cm, x Size): shorter visible legs, a squat goose stance. */
	UPROPERTY(EditAnywhere, Category = "Tuning") float StanceDrop = 6.0f;
	/** Fixed bird leg (PLAN_FEET step 1): upper (feathered drumstick) and lower (bare tarsus) segment lengths, x Size. The
	 *  joint between them bends backward like a goose ankle; the lengths never stretch. */
	UPROPERTY(EditAnywhere, Category = "Tuning") float UpperLeg = 15.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning") float LowerLeg = 15.0f;
	/** Both feet down between steps, as a fraction of the step time. */
	UPROPERTY(EditAnywhere, Category = "Tuning") float DoubleSupport = 0.1f;
	/** Toes turn out this much (degrees) and curl this much at mid-swing. */
	UPROPERTY(EditAnywhere, Category = "Tuning") float FootSplay = 10.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning") float ToeCurl = 40.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning") float FootLift = 7.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning") float HipWidth = 11.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning") float WaddleRoll = 9.5f;   // D82: a fuller goose waddle (was 7)
	UPROPERTY(EditAnywhere, Category = "Tuning") float SwimSink = 32.0f;   // D81: the waterline crosses the lower third of the body (20 left the belly resting on the surface, "floating")
	UPROPERTY(EditAnywhere, Category = "Tuning") float BodyTurnRate = 9.0f;

	void Build();
	/** Drive from the owner each tick: world velocity and whether it is in water. */
	void SetMotion(const FVector& Velocity, bool bInWater) { Vel = Velocity; bSwim = bInWater; }
	void Honk() { HonkT = 0.0f; }
	void Celebrate(bool bWon) { bCheer = bWon; bSulk = !bWon; }
	void Stun(float Seconds) { StunLeft = Seconds; }
	/** Pose flag: the swan "inspects" (head down pecking at a structure). */
	void SetWorking(bool bInWorking) { bWorking = bInWorking; }
	void ResetFeet();
	/** Turn the head toward a world point for Seconds (placing: the goose looks at the spot it commands). */
	void LookAt(const FVector& World, float Seconds, bool bNod = false) { LookPoint = World; LookLeft = Seconds; NodT = bNod ? 0.0f : 10.0f; }
	/** Reach the bill to a world point (a grip on a sign leg) and tug back over Seconds. */
	void Tug(const FVector& World, float Seconds) { LookPoint = World; TugT = 0.0f; TugLen = Seconds; }
	bool IsTugging() const { return TugT < TugLen; }
	bool IsBuilt() const { return bBuilt; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UStaticMeshComponent* MakePart(FName Name, FName MeshName, FName MaterialName, USceneComponent* Parent);
	void PoseLeg(int32 Side, const FVector& FootWorld, float Dt, float Curl);

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Pelvis;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Neck;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Beak;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Cheek;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> WingL;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> WingR;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Tail;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Legs;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> UpperLegs;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Feet;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Prop;

	bool bBuilt = false;
	bool bFallback = false;
	FVector Vel = FVector::ZeroVector;
	bool bSwim = false;
	float SwimBlend = 0.0f;
	float HonkT = 10.0f;
	bool bCheer = false;
	bool bSulk = false;
	bool bWorking = false;
	float StunLeft = 0.0f;
	float Time = 0.0f;
	float Yaw = 0.0f;
	float Speed = 0.0f;
	float PrevSpeed = 0.0f;
	float AccelSmooth = 0.0f;
	float TurnSmooth = 0.0f;
	FVector PrevVelDir = FVector::ZeroVector;
	FVector FootPlant[2];
	FVector FootFrom[2];
	FVector FootTo[2];
	float StepT = 1.0f;
	float GapLeft = 0.0f;
	int32 DbgPose = 0, DbgClamp = 0, DbgOver = 0;
	float DbgClock = 0.0f;
	FVector DbgLastFoot = FVector::ZeroVector;
	FVector DbgPrevPlant[2];
	float DbgErrSum = 0.0f, DbgErrMax = 0.0f, DbgPlantMove = 0.0f;
	int32 DbgErrN = 0;
	int32 Swing = 0;
	bool bFeetInit = false;
	float IdleSeed = 0.0f;
	FVector LookPoint = FVector::ZeroVector;
	float LookLeft = 0.0f;
	float NodT = 10.0f;
	float TugT = 10.0f;
	float TugLen = 0.0f;
};
