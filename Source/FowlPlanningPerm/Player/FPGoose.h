// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Interfaces/FPInterfaces.h"
#include "FPGoose.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UFPBirdBodyComponent;
class UFPPlacementComponent;
class UFPGameFeelComponent;

/**
 * The furious Canada goose (D11): WASD waddles screen-relative on the fixed-yaw chase camera and swims in the pond;
 * Space honks a cone that panics visitors (bread) and stuns the swan; the mouse aims the placement ghost, LMB places,
 * RMB tears up a sign, 1/2/3 or the wheel pick a defence. Body: a generated multi-part toon goose (UFPBirdBody).
 * The camera director lives here: chase, pan ahead on route changes, widen to check the three nests.
 */
UCLASS()
class FOWLPLANNINGPERM_API AFPGoose : public ACharacter, public IFPPlayerInput, public IFPGooseInfo
{
	GENERATED_BODY()

public:
	AFPGoose();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FP") TObjectPtr<USpringArmComponent> CameraBoom;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FP") TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FP") TObjectPtr<UFPBirdBodyComponent> Bird;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FP") TObjectPtr<UFPPlacementComponent> Placement;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FP") TObjectPtr<UFPGameFeelComponent> GameFeel;
	/** 2.5.18 hero light rig: a warm rim behind the goose (from the camera's view) and a soft cool fill; no shadows. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FP") TObjectPtr<class UPointLightComponent> RimLight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FP") TObjectPtr<class UPointLightComponent> FillLight;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float RimCandelas = 18.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float FillCandelas = 11.0f;

	// ---- Tuning (PLAN 5 / 17h, provisional C8) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float WalkSpeed = 150.0f; // D83 (user 2026-11-24: "fix the leg movement speed and walking speed of the goose"; was 200, before that 300)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float SwimSpeed = 130.0f; // D83: scaled with the walk (was 170)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float Acceleration = 800.0f; // was 1050 (D92 tried 600: the bot honked less and the film lost its sprinkler beat)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float TurnRate = 540.0f;   // D92 tried 360 (fewer honks); the walk now banks and leans in FPBirdBodyComponent instead
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float CameraYaw = 45.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float CameraPitch = -25.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float CameraArm = 680.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float CameraFOV = 50.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float CameraLag = 7.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float CameraBlend = 2.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float CameraFocusHeight = 45.0f;
	/** The frame leads the waddle (cm ahead along the velocity). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float CameraLead = 110.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float WideArm = 1500.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float WidePitch = -30.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float WideFOV = 50.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float PanArm = 1450.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float PanSeconds = 1.6f;
	/** Furthest a route pan or nest check may shift the frame from the goose (cm on the ground) so it stays in view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float FramedLead = 300.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning") float FootstepSpacing = 0.32f;

	// IFPPlayerInput
	virtual void FP_Move(const FVector2D& Axis) override { MoveAxis = Axis; }
	virtual void FP_Honk() override;
	virtual void FP_AimAt(const FVector& WorldPoint) override;
	virtual void FP_SelectDefence(EFPDefenceKind Kind) override;
	virtual void FP_CycleDefence(int32 Direction) override;
	virtual void FP_Place() override;
	virtual void FP_TearUp() override;
	virtual bool FP_IsLocked() const override { return bLocked; }
	virtual void FP_SetLocked(bool bInLocked) override;
	virtual void FP_Celebrate(bool bWon) override;
	virtual void FP_RespawnAt(const FVector& Location) override;

	// IFPGooseInfo
	virtual int32 FP_Bread() const override;
	virtual EFPDefenceKind FP_Selected() const override;
	virtual int32 FP_PlacedCount(EFPDefenceKind Kind) const override;
	virtual float FP_HonkCooldownLeft() const override { return HonkCooldown; }
	virtual bool FP_IsSwimming() const override { return bSwimming; }
	virtual FVector FP_AimPoint() const override;
	virtual bool FP_CanPlaceAt(EFPDefenceKind Kind, const FVector& Point, FVector* OutSnapped = nullptr, FText* OutWhy = nullptr) const override;

	/** Screen-up direction on the ground (the bot steers with it too). */
	FVector ScreenUp() const { return FRotator(0.0f, CameraYaw, 0.0f).Vector(); }
	FVector ScreenRight() const { return FRotator(0.0f, CameraYaw + 90.0f, 0.0f).Vector(); }

	virtual void Tick(float DeltaSeconds) override;
	virtual void CalcCamera(float DeltaTime, struct FMinimalViewInfo& OutResult) override;

protected:
	virtual void BeginPlay() override;

private:
	void Key(FName Id);
	void UpdateCamera(float Dt);
	UFUNCTION() void HandleNestCheck(FVector Location, float Hold);
	UFUNCTION() void HandleRoute(int32 Phase, FVector Focus);
	UPROPERTY(EditAnywhere, Category = "Tuning") float FencePanSeconds = 2.2f;
	UPROPERTY(EditAnywhere, Category = "Tuning") float FencePanMaxArm = 3200.0f;

	FVector2D MoveAxis = FVector2D::ZeroVector;
	/** 2.5.17 tear-up: the goose must stand within bill reach of the sign, turns to it, grips the leg and yanks. */
	UPROPERTY(EditAnywhere, Category = "Tuning") float TearReach = 160.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning") float TearTugSeconds = 0.7f;
	UPROPERTY(EditAnywhere, Category = "Tuning") float TearPullAt = 0.46f;
	/** Goose centre to sign centre at which the bill closes on the post (the step-in stops here). */
	UPROPERTY(EditAnywhere, Category = "Tuning") float TearGripDistance = 85.0f;
	TWeakObjectPtr<class AFPDefence> TearSign;
	/** QA only (-FPCloseCam): a low side close-up that follows the goose and shoots each contact verb (2.5.17 check). */
	bool bCloseCam = false;
	/** QA only (-FPSwanCam): frame the swan whenever it is on the map and shoot it dismantling a structure (bodies vs props). */
	bool bSwanCam = false;
	/** QA only (-FPVisitorCam): side-on follow of the nearest walking visitor (feet check). */
	bool bVisitorCam = false;
	bool bLightChannelsSet = false;
	float SwanWorkClock = 0.0f;
	bool bSwanShot = false;
	TMap<FName, int32> CloseShots;
	/** Props between the camera and the goose stop drawing in the main pass (their shadows stay) so the hero is never hidden. */
	TArray<TWeakObjectPtr<class UPrimitiveComponent>> Faded;
	void UpdateOccluders();
	TArray<TWeakObjectPtr<class UStaticMeshComponent>> OccluderCandidates;
	void CloseShot(FName Verb, float Delay);
	float TearClock = -1.0f;
	float FaceYaw = 0.0f;
	float FaceLeft = 0.0f;
	bool bLocked = true;
	bool bSwimming = false;
	float HonkCooldown = 0.0f;
	float StepClock = 0.0f;
	FVector CamFocus = FVector::ZeroVector;
	float CamArm = 620.0f;
	float CamPitch = -26.0f;
	float CamFOV = 45.0f;
	float WideLeft = 0.0f;
	float PanLeft = 0.0f;
	/** The current pan frames a nest being fenced: both it and the goose must fit (wider arm, no lead clamp). */
	bool bFencePan = false;
	UFUNCTION() void HandleNestFenced(int32 Nest, float Fence, FVector Location);
	FVector PanFocus = FVector::ZeroVector;
	bool bCamInit = false;
	void UpdateHonkTarget(float Dt);
	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<class UStaticMeshComponent> TargetMark;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> TargetMID;
	FVector TargetAt = FVector::ZeroVector;
	float TargetAlpha = 0.0f;
	float TargetFlash = 0.0f;
	float TargetLock = 0.0f;
	FVector TargetHead = FVector::ZeroVector;
	UPROPERTY(VisibleAnywhere, Category = "FP") TObjectPtr<class UStaticMeshComponent> TargetPip;
	uint64 CamFrame = 0;
	FVector LeadVel = FVector::ZeroVector;
	TMap<TWeakObjectPtr<class UPrimitiveComponent>, double> FadeSeen;
};
