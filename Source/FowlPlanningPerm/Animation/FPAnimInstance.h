// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "FPAnimInstance.generated.h"

class UAnimSequence;

/** Worker-thread side: one locomotion clip at a time with short crossfades, an air layer and an action layer. */
struct FFPPirateAnimProxy : public FAnimInstanceProxy
{
	FFPPirateAnimProxy() = default;
	explicit FFPPirateAnimProxy(UAnimInstance* InInstance) : FAnimInstanceProxy(InInstance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	void SampleInto(const UAnimSequence* Sequence, double Time, bool bLoop, FPoseContext& Pose) const;
	/** PLAN_FEET step 3: a foot that touches down stays pinned to that world point (two-bone IK) until the clip lifts it. */
	void ApplyFootLock(FPoseContext& Output);
	struct FFootLock
	{
		bool bLocked = false;
		FVector LockW = FVector::ZeroVector;
		FVector RelFrom = FVector::ZeroVector;
		float Release = 1.0f;
		float MinZ = 1.0e9f;
	};
	FFootLock Locks[2];
	FTransform CompToWorld = FTransform::Identity;
	float LockDt = 0.0f;
	bool bFootLock = true;
	float LockRelease = 22.0f;
	uint16 LockSerial = 0;
	FCompactPoseBoneIndex LegBones[2][3] = { { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) },
		{ FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) } };

	TObjectPtr<const UAnimSequence> Idle = nullptr;
	TObjectPtr<const UAnimSequence> Run = nullptr;
	TObjectPtr<const UAnimSequence> Walk = nullptr;
	TObjectPtr<const UAnimSequence> JumpStart = nullptr;
	TObjectPtr<const UAnimSequence> JumpLoop = nullptr;
	TObjectPtr<const UAnimSequence> JumpLand = nullptr;
	TObjectPtr<const UAnimSequence> Action = nullptr;
	float RunClipSpeed = 535.0f;
	float WalkClipSpeed = 94.0f;
	float MaxWalkPlayRate = 1.5f;
	float WalkPhaseOffset = 0.0f;
	float MoveThreshold = 40.0f;
	float MinPlayRate = 0.6f;
	float MinWalkPlayRate = 0.1f;
	float MaxPlayRate = 1.6f;
	float Crossfade = 0.15f;
	float GroundSpeed = 0.0f;
	bool bInAir = false;
	float ActionTarget = 0.0f;
	float ActionBlendSpeed = 8.0f;
	float ActionRate = 1.0f;
	bool bActionLoops = true;
	bool bActionUpper = false;
	uint32 ActionSerial = 0;
	uint32 LandSerial = 0;
	TArray<float> UpperWeights;
	uint16 WeightsSerial = 0;
	FName UpperBodyRoot = TEXT("spine_01");

	double IdleTime = 0.0;
	double RunTime = 0.0;
	double WalkTime = 0.0;
	double LocoPhase = 0.0;
	bool bPhaseSeeded = false;   // D82: each character starts its walk cycle at its own phase (no lock-step groups)
	float LocoAlpha = 1.0f;
	double AirTime = 0.0;
	double LandTime = 100.0;
	double ActionTime = 0.0;
	float MoveWeight = 0.0f;
	float AirWeight = 0.0f;
	float ActionWeight = 0.0f;
	uint32 SeenActionSerial = 0;
	uint32 SeenLandSerial = 0;
	bool bWasInAir = false;
};

/**
 * Pirate locomotion with no AnimBlueprint (P38): idle or jog (never both at once, short crossfade), jog play rate =
 * ground speed / measured clip speed, jump start/loop/land layer, and one action clip at a time (pick, eat, hit, dig).
 */
UCLASS(Transient, Blueprintable)
class FOWLPLANNINGPERM_API UFPAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

	friend struct FFPPirateAnimProxy;

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation") TObjectPtr<UAnimSequence> IdleAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation") TObjectPtr<UAnimSequence> RunAnim;
	/** Walk tier (PlazaDuty recipe): slow approaches, starts, stops and heavy Iron steps use the walk, phase-synced with the jog. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation") TObjectPtr<UAnimSequence> WalkAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation") TObjectPtr<UAnimSequence> JumpStartAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation") TObjectPtr<UAnimSequence> JumpLoopAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation") TObjectPtr<UAnimSequence> JumpLandAnim;

	/** Measured ground speed of the jog clip (planted-foot speed, Tools/Editor/probe_clip_speed.py). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float RunClipSpeed = 556.0f;
	/** Measured walk clip ground speed (Tools/Editor/probe_clip_speed2.py, contact-foot median). Provisional (C8). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float WalkClipSpeed = 94.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float MaxWalkPlayRate = 1.5f;
	/** Shifts the walk cycle against the jog cycle (0-1) if their footfalls are out of step. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float WalkPhaseOffset = 0.0f;
	/** Walk starts at this ground speed: slow queue creeping walks slowly instead of gliding in the idle pose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float MoveThreshold = 8.0f;
	/** The walk clip may slow down to this rate, so its steps match any creeping speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float MinWalkPlayRate = 0.1f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float MinPlayRate = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float MaxPlayRate = 1.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float Crossfade = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float ActionBlendSpeed = 8.0f;
	/** Upper-body actions take this bone and its children from the action clip; legs keep the locomotion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") FName UpperBodyRoot = TEXT("spine_01");
	/** Pin planted feet to the ground (two-bone IK) so speed / turn mismatches cannot skate them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") bool bFootLock = true;
	/** A pinned foot lets go if the body has carried it this far (cm), e.g. a sharp turn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float FootLockRelease = 22.0f;

	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") float GroundSpeed = 0.0f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "State") bool bInAir = false;

	UFUNCTION(BlueprintCallable, Category = "FP") void PlayAction(UAnimSequence* Clip, bool bLoop, float Rate = 1.0f, bool bUpperBodyOnly = false);
	UFUNCTION(BlueprintCallable, Category = "FP") void StopAction();
	UFUNCTION(BlueprintCallable, Category = "FP") void NotifyLanded();
	UAnimSequence* GetAction() const { return ActionAnim; }

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> ActionAnim;
	float ActionTarget = 0.0f;
	float ActionRate = 1.0f;
	bool bActionLoops = true;
	bool bActionUpper = false;
	uint32 ActionSerial = 0;
	uint32 LandSerial = 0;
};
