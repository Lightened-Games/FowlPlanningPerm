// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Interfaces/FPInterfaces.h"
#include "FPVisitor.generated.h"

class AFPLaneGraph;
class AFPNest;
class AFPDefence;
class UStaticMeshComponent;

UENUM()
enum class EFPVisitorState : uint8
{
	Walk,
	Approval,
	Blocked,
	Fencing,
	Waiting,
	Panic,
	Leave,
	Seek,
	SwanWork,
	Stunned,
	Idle
};

/**
 * A park visitor on the lane graph (P9 + new system #1): surveyors walk gate -> nest and raise its fence; influencers come
 * in packs, walk faster and make the surveyors at a nest work faster. Signs stop them for an approval; screens make them
 * re-route or dismantle. A honk or a sprinkler panics them back to a gate, dropping bread. Kind Swan is the officious
 * swan: it ignores lanes, waddles or swims straight to the nearest defence and removes it; a honk only stuns it.
 * Solid (Pawn blocking, follow-the-leader spacing on lanes, keep-right offset, RVO between lanes; C2).
 */
UCLASS()
class FOWLPLANNINGPERM_API AFPVisitor : public ACharacter, public IFPScareable
{
	GENERATED_BODY()

public:
	AFPVisitor();

	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<UStaticMeshComponent> Prop;
	/** Swan body (generated bird parts) when Kind == Swan. */
	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<class UFPBirdBodyComponent> Bird;

	/** Keep to the right of the lane centre (cm) so two-way traffic never meets head-on. */
	UPROPERTY(EditAnywhere, Category = "Tuning") float KeepRight = 62.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning") float ArriveRadius = 45.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning") float SignStopDistance = 75.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning") float ScreenStopDistance = 135.0f;

	/** Set before FinishSpawning. */
	void Init(EFPVisitorKind InKind, int32 InGateNode, int32 InNest, int32 InLook);

	// IFPScareable
	virtual bool FP_Scare(AActor* By, bool bSoaked) override;
	virtual bool FP_IsPanicking() const override { return State == EFPVisitorState::Panic || State == EFPVisitorState::Leave; }
	virtual EFPVisitorKind FP_Kind() const override { return Kind; }
	virtual void FP_LeaveMeeting() override { if (Kind != EFPVisitorKind::Swan) { FP_Scare(nullptr, false); } }

	EFPVisitorState GetState() const { return State; }
	int32 GetTargetNest() const { return TargetNest; }
	/** True while queued at a sign or stuck behind a screen: a standing target worth a honk (bot). */
	bool IsStanding() const { return State == EFPVisitorState::Approval || State == EFPVisitorState::Blocked || State == EFPVisitorState::Fencing || State == EFPVisitorState::Waiting; }
	AFPDefence* GetSwanTarget() const { return SwanTarget.Get(); }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void TickLane(float Dt);
	void TickSwan(float Dt);
	void Replan();
	void PlanTo(int32 Goal, bool bPanic);
	void StepTowards(const FVector& Goal, float Speed, float Dt);
	bool BlockedAhead(const FVector& Dir) const;
	FVector WaypointFor(int32 PathIndex) const;
	AFPNest* NestActor(int32 Nest) const;
	bool OverOpenWater(const FVector& P) const;
	UPROPERTY(EditAnywhere, Category = "Tuning") float WaterLookAhead = 55.0f;
	/** D85 personal space (cm, centre to centre): people ease around each other inside it. */
	UPROPERTY(EditAnywhere, Category = "Tuning") float PersonalSpace = 150.0f;
	/** D85: room kept around the goose while walking (panicking people flee it anyway). */
	UPROPERTY(EditAnywhere, Category = "Tuning") float GooseSpace = 190.0f;
	/** D85: how hard personal space bends the route (1 = up to about 45 deg at contact). */
	UPROPERTY(EditAnywhere, Category = "Tuning") float PersonalPush = 2.0f;
	/** D85: inside this distance the later-spawned of two people stops and gives way. */
	UPROPERTY(EditAnywhere, Category = "Tuning") float YieldDistance = 100.0f;
	/** D85: heading smoothing rate (1/s); lower = steadier, wider turns. */
	UPROPERTY(EditAnywhere, Category = "Tuning") float HeadingSmoothing = 3.5f;
	void PickNewNest();
	void DropBread();
	void FaceYaw(float Yaw, float Dt);
	void PlayAction(FName Clip, bool bLoop, float Rate = 1.0f);

	EFPVisitorKind Kind = EFPVisitorKind::Surveyor;
	EFPVisitorState State = EFPVisitorState::Walk;
	int32 Look = 0;
	int32 GateNode = INDEX_NONE;
	int32 TargetNest = 0;
	TArray<int32> Path;
	/** Re-targeted off a fenced island: walk out along its boardwalk first (INDEX_NONE once off the island). */
	int32 ExitIsland = INDEX_NONE;
	FVector ExitDir = FVector::ZeroVector;
	float ExitClock = 0.0f;
	/** Last position on land or deck (the hard shoreline stop returns here). */
	FVector LastDry = FVector::ZeroVector;
	bool bHasDry = false;
	int32 ShoreStops = 0;
	int32 PathIdx = 0;
	int32 PlannedVersion = -1;
	bool bIgnoringScreens = false;
	int32 Slot = INDEX_NONE;
	float StateClock = 0.0f;
	/** D86: a scared person flinches on the spot this long before walking off, so a honked group leaves staggered, not in a clump. */
	float PanicReact = 0.0f;
	int32 GooseNearFrames = 0;
	float StuckClock = 0.0f;
	FVector StuckFrom = FVector::ZeroVector;
	/** Side kept while dodging the pond edge (no left-right flicker at the shore; user 2026-11-22). */
	float WaterSide = 1.0f;
	int32 ArriveRetries = 0;
	int32 SidestepSign = 1;
	float SidestepLeft = 0.0f;
	float BlockedClock = 0.0f;
	/** D85: the smoothed walking direction (StepTowards). */
	FVector SmoothDir = FVector::ZeroVector;
	/** QA (-FPSpaceLog): closest walking distance to another person / to the goose, and frames under contact range. */
	float MinPersonDist = 1.0e9f;
	float MinGooseDist = 1.0e9f;
	int32 ContactFrames = 0;
	int32 GooseContactFrames = 0;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	FName CurrentClip;
	TWeakObjectPtr<AFPLaneGraph> Graph;
	TWeakObjectPtr<AFPDefence> AtDefence;
	TWeakObjectPtr<AFPDefence> SwanTarget;
	float LastHonked = -10.0f;
};
