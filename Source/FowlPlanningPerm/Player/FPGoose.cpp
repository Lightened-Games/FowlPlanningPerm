// Copyright Fowl Planning Permission. All Rights Reserved.

#include "Player/FPGoose.h"
#include "Animation/FPBirdBodyComponent.h"
#include "Components/FPPlacementComponent.h"
#include "World/FPDefence.h"
#include "Components/FPGameFeelComponent.h"
#include "World/FPPark.h"
#include "Data/FPMatchConfig.h"
#include "Framework/FPEventSubsystem.h"
#include "FactoryKit/FactoryFlowSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "GameFramework/GameModeBase.h"
#include "EngineUtils.h"
#include "FowlPlanningPerm.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Interfaces/FPInterfaces.h"
#include "Feedback/FPFeedback.h"

AFPGoose::AFPGoose()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(42.0f, 44.0f);   // D83: the bill and neck reach ~50 cm forward; at 30 the head poked into visitors (user 2026-11-24 screenshot)
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.0f, TurnRate, 0.0f);
	Move->MaxWalkSpeed = WalkSpeed;
	Move->MaxAcceleration = Acceleration;
	Move->BrakingDecelerationWalking = 1400.0f;
	Move->GroundFriction = 8.0f;
	Move->MaxStepHeight = 16.0f;
	Move->bUseFlatBaseForFloorChecks = true;
	Move->bUseRVOAvoidance = false;
	Move->JumpZVelocity = 0.0f;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->SetUsingAbsoluteRotation(true);
	CameraBoom->SetUsingAbsoluteLocation(true);
	// Fixed-yaw chase over an open park: nothing tall sits between camera and goose, so no probe pops (2.5.15 E).
	CameraBoom->bDoCollisionTest = false;
	CameraBoom->bEnableCameraLag = false;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;

	Bird = CreateDefaultSubobject<UFPBirdBodyComponent>(TEXT("Bird"));
	Bird->SetupAttachment(GetCapsuleComponent());
	Bird->SetRelativeLocation(FVector(0.0f, 0.0f, -44.0f));
	Placement = CreateDefaultSubobject<UFPPlacementComponent>(TEXT("Placement"));
	// D92 (review: "The duck's attacks lack a clear target"): a ring on the ground under whoever the honk will hit.
	TargetMark = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TargetMark"));
	TargetMark->SetupAttachment(RootComponent);
	TargetMark->SetUsingAbsoluteLocation(true);
	TargetMark->SetUsingAbsoluteRotation(true);
	TargetMark->SetUsingAbsoluteScale(true);
	TargetMark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TargetMark->SetCastShadow(false);
	TargetMark->ComponentTags.Add(TEXT("NoCollide"));
	TargetMark->SetVisibility(false);
	TargetPip = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TargetPip"));
	TargetPip->SetupAttachment(RootComponent);
	TargetPip->SetUsingAbsoluteLocation(true);
	TargetPip->SetUsingAbsoluteRotation(true);
	TargetPip->SetUsingAbsoluteScale(true);
	TargetPip->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TargetPip->SetCastShadow(false);
	TargetPip->ComponentTags.Add(TEXT("NoCollide"));
	TargetPip->SetVisibility(false);
	GameFeel = CreateDefaultSubobject<UFPGameFeelComponent>(TEXT("GameFeel"));
	auto MakeLight = [this](const TCHAR* Name, float Temp)
	{
		UPointLightComponent* L = CreateDefaultSubobject<UPointLightComponent>(Name);
		L->SetupAttachment(RootComponent);
		L->SetUsingAbsoluteLocation(true);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetUseTemperature(true);
		L->SetTemperature(Temp);
		L->SetAttenuationRadius(260.0f);
		L->SetCastShadows(false);
		L->SetSourceRadius(20.0f);
		// Channel 1 only: the goose's own rim/fill must not light nearby workers (reviewer 2026-11-21: "workers'
		// shirts randomly get brightly lit, with no clear source"). The goose's parts join channel 1 on the first tick.
		L->LightingChannels.bChannel0 = false;
		L->LightingChannels.bChannel1 = true;
		return L;
	};
	RimLight = MakeLight(TEXT("RimLight"), 4300.0f);
	FillLight = MakeLight(TEXT("FillLight"), 7600.0f);

	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetVisibility(false);
	Tags.Add(TEXT("FP.Player"));
}

void AFPGoose::UpdateOccluders()
{
	TSet<UPrimitiveComponent*> Now;
	if (!bCloseCam)
	{
		const FVector From = Camera->GetComponentLocation();
		const FVector To = GetActorLocation();
		// Geometric test (many park props have no collision): props whose bounds cross the camera -> goose segment.
		if (OccluderCandidates.Num() == 0)
		{
			for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			{
				if (Cast<APawn>(*It))
				{
					continue;
				}
				TInlineComponentArray<UStaticMeshComponent*> Comps(*It);
				for (UStaticMeshComponent* C : Comps)
				{
					// 2026-11-21 (user: "plants ... randomly disappear"): plants and short props are never hidden (they
					// blinked out whenever the goose passed behind them); only tall solid things (trees, lamps, kiosk,
					// boards) still drop out when they would hide the goose.
					const FString N = C ? C->GetName() : FString();
					const bool bPlant = N.Contains(TEXT("Reed")) || N.Contains(TEXT("Lily")) || N.Contains(TEXT("Flower")) || N.Contains(TEXT("Grass"))
						|| N.Contains(TEXT("Detail")) || N.Contains(TEXT("Bush")) || N.Contains(TEXT("Plant"));
					// D92 (review: "Construction parts disappear unexpectedly"): only big scenery may fade (trees, lamps,
					// kiosk, cart, marquee, hoarding); built things, boards, rails and gates always stay drawn.
					const bool bScenery = N.Contains(TEXT("Tree")) || N.Contains(TEXT("Willow")) || N.Contains(TEXT("Lamp")) || N.Contains(TEXT("Kiosk"))
						|| N.Contains(TEXT("Cart")) || N.Contains(TEXT("Marquee")) || N.Contains(TEXT("Hoarding"));
					if (C && bScenery && !bPlant && !C->IsA<UInstancedStaticMeshComponent>() && C->IsVisible() && C->Bounds.SphereRadius < 600.0f && C->Bounds.BoxExtent.Z > 70.0f)
					{
						OccluderCandidates.Add(C);
					}
				}
			}
		}
		const FVector Dir = (To - From).GetSafeNormal();
		const float Len = FVector::Dist(From, To) - 60.0f;
		const FVector End = From + Dir * Len;
		for (const TWeakObjectPtr<UStaticMeshComponent>& W : OccluderCandidates)
		{
			UStaticMeshComponent* C = W.Get();
			if (!C || C->GetOwner() == this || FVector::Dist2D(C->Bounds.Origin, To) > 900.0f)
			{
				continue;
			}
			// D90 (user: "assets also flicker and glitch often"): hysteresis, so a prop on the edge of the line does not
			// blink: once faded it needs a wider clear margin before it can come back.
			const FBox Box = C->Bounds.GetBox().ExpandBy(Faded.Contains(C) ? 70.0f : 12.0f);
			if (Box.Max.Z < To.Z + 15.0f)
			{
				continue;
			}
			if (FMath::LineBoxIntersection(Box, From, End, End - From))
			{
				Now.Add(C);
			}
		}
	}
	const double T = GetWorld()->GetTimeSeconds();
	for (UPrimitiveComponent* P : Now)
	{
		FadeSeen.Add(P, T);
	}
	for (int32 I = Faded.Num() - 1; I >= 0; --I)
	{
		UPrimitiveComponent* P = Faded[I].Get();
		// D90: and it stays faded until it has been clear for half a second.
		const double* Seen = P ? FadeSeen.Find(P) : nullptr;
		if (!P || (!Now.Contains(P) && (!Seen || T - *Seen > 0.5)))
		{
			if (P)
			{
				P->SetRenderInMainPass(true);
				P->SetRenderInDepthPass(true);
			}
			Faded.RemoveAtSwap(I);
		}
	}
	for (UPrimitiveComponent* P : Now)
	{
		if (!Faded.Contains(P))
		{
			// Out of the main and depth passes (else the cel ink fills it black); it still casts its shadow.
			P->SetRenderInMainPass(false);
			P->SetRenderInDepthPass(false);
			Faded.Add(P);
		}
	}
}

void AFPGoose::UpdateHonkTarget(float Dt)
{
	// Whoever a honk right now would scare first: the nearest calm person (or the swan) in range and inside the cone,
	// the same test FP_Honk uses. The ring sits at their feet, glides between targets and pulses; it flashes on a hit.
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const FVector Me = GetActorLocation();
	const FVector Fwd = (GetActorForwardVector() * FVector(1, 1, 0)).GetSafeNormal();
	const float CosHalf = FMath::Cos(FMath::DegreesToRadians(C->HonkHalfAngle));
	AActor* Best = nullptr;
	float BestD = 1.0e9f;
	bool bBestInRange = false;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const IFPScareable* S = Cast<IFPScareable>(*It);
		if (!S || S->FP_IsPanicking() || *It == this)
		{
			continue;
		}
		const FVector D = (It->GetActorLocation() - Me) * FVector(1, 1, 0);
		const float Dist = D.Size();
		// Picked up early (twice the honk range, within 70 deg of the bill) so the player sees who is next; it turns
		// solid once a honk would actually land (the FP_Honk test).
		const float Dot = Dist > 1.0f ? FVector::DotProduct(D / Dist, Fwd) : 1.0f;
		if (Dist <= C->HonkRange * 2.0f && Dist < BestD && (Dist < 140.0f || Dot >= 0.34f))
		{
			BestD = Dist;
			Best = *It;
			bBestInRange = Dist <= C->HonkRange && (Dist < 140.0f || Dot >= CosHalf);
		}
	}
	TargetFlash = FMath::Max(0.0f, TargetFlash - Dt);
	const bool bShow = (Best != nullptr && !bLocked) || TargetFlash > 0.0f;
	if (Best)
	{
		const FVector Feet = Best->GetActorLocation() - FVector(0.0f, 0.0f, Best->GetSimpleCollisionHalfHeight() - 4.0f);
		const FVector HeadTop = Best->GetActorLocation() + FVector(0.0f, 0.0f, Best->GetSimpleCollisionHalfHeight());
		const bool bSnap = TargetAlpha <= 0.01f || Dt <= 0.0f;
		TargetAt = bSnap ? Feet : FMath::VInterpTo(TargetAt, Feet, Dt, 14.0f);
		TargetHead = bSnap ? HeadTop : FMath::VInterpTo(TargetHead, HeadTop, Dt, 14.0f);
	}
	TargetAlpha = FMath::FInterpTo(TargetAlpha, bShow ? 1.0f : 0.0f, Dt, bShow ? 10.0f : 6.0f);
	TargetMark->SetVisibility(TargetAlpha > 0.02f);
	TargetPip->SetVisibility(TargetAlpha > 0.02f);
	static const bool bDbgT = FParse::Param(FCommandLine::Get(), TEXT("FPDebug"));
	if (bDbgT && GFrameCounter % 15 == 0)
	{
		UE_LOG(LogFP, Log, TEXT("[FP] Debug target best=%s d=%.0f alpha=%.2f locked=%d mid=%d mesh=%d vis=%d at=%s"), *GetNameSafe(Best), BestD, TargetAlpha,
			bLocked ? 1 : 0, TargetMID ? 1 : 0, TargetMark->GetStaticMesh() ? 1 : 0, TargetMark->IsVisible() ? 1 : 0, *TargetAt.ToCompactString());
	}
	if (TargetAlpha > 0.02f)
	{
		const float T = GetWorld()->GetTimeSeconds();
		const float Flash = TargetFlash / 0.45f;
		const float R = (66.0f + 6.0f * FMath::Sin(T * 7.0f)) * (1.0f + 0.5f * Flash);
		TargetMark->SetWorldLocation(TargetAt + FVector(0.0f, 0.0f, 2.0f));
		TargetMark->SetWorldScale3D(FVector(R / 50.0f, R / 50.0f, 0.02f));
		// A small point-down cone bobbing over the head: the target reads even on grass and gravel.
		TargetPip->SetWorldLocation(TargetHead + FVector(0.0f, 0.0f, 38.0f + 8.0f * FMath::Sin(T * 5.0f)));
		TargetPip->SetWorldScale3D(FVector(0.26f, 0.26f, 0.32f) * (1.0f + 0.35f * Flash));
		if (TargetMID)
		{
			TargetLock = FMath::FInterpTo(TargetLock, (bBestInRange || Flash > 0.0f) ? 1.0f : 0.0f, Dt, 12.0f);
			TargetMID->SetScalarParameterValue(TEXT("Opacity"), TargetAlpha * (0.7f + 0.9f * TargetLock + 0.6f * Flash));
			TargetMID->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(FLinearColor(1.0f, 0.85f, 0.45f), FLinearColor(1.0f, 0.42f, 0.05f), TargetLock));
		}
	}
}

void AFPGoose::CloseShot(FName Verb, float Delay)
{
	int32& N = CloseShots.FindOrAdd(Verb);
	if (!bCloseCam || N >= 2)
	{
		return;
	}
	++N;
	const FString Name = FString::Printf(TEXT("Close_%s_%d"), *Verb.ToString(), N);
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([Name]()
	{
		FScreenshotRequest::RequestScreenshot(Name, false, false);
		UE_LOG(LogFP, Log, TEXT("[FP] Close-up %s"), *Name);
	}), Delay, false);
}

void AFPGoose::BeginPlay()
{
	Super::BeginPlay();
	bCloseCam = FParse::Param(FCommandLine::Get(), TEXT("FPCloseCam"));
	bSwanCam = FParse::Param(FCommandLine::Get(), TEXT("FPSwanCam"));
	bVisitorCam = FParse::Param(FCommandLine::Get(), TEXT("FPVisitorCam"));
	TargetMark->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	if (UMaterialInterface* RM = FPFeedback::FindMaterial(this, TEXT("RangeRing")))
	{
		TargetMID = UMaterialInstanceDynamic::Create(RM, this);
		TargetMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.55f, 0.08f));
		TargetMark->SetMaterial(0, TargetMID);
		TargetPip->SetMaterial(0, TargetMID);
	}
	TargetPip->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone")));
	TargetPip->SetWorldRotation(FRotator(180.0f, 0.0f, 0.0f));
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = WalkSpeed;
	Move->MaxAcceleration = Acceleration;
	Move->RotationRate = FRotator(0.0f, TurnRate, 0.0f);
	Bird->Species = EFPBirdSpecies::Goose;
	Bird->Build();
	CamFocus = GetActorLocation();
	CamArm = CameraArm;
	CamPitch = CameraPitch;
	CamFOV = CameraFOV;
	UpdateCamera(0.0f);
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnNestCheck.AddDynamic(this, &AFPGoose::HandleNestCheck);
		E->OnRouteChanged.AddDynamic(this, &AFPGoose::HandleRoute);
		E->OnNestFenced.AddDynamic(this, &AFPGoose::HandleNestFenced);
	}
	FP_SetLocked(true);
}

void AFPGoose::Key(FName Id)
{
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnKey.Broadcast(Id);
	}
	if (UFactoryFlowSubsystem* Flow = UFactoryFlowSubsystem::Get(this))
	{
		Flow->PulseLegend(Id);
	}
}

void AFPGoose::FP_Honk()
{
	Key(TEXT("Honk"));
	if (bLocked)
	{
		return;
	}
	UFPEventSubsystem* E = UFPEventSubsystem::Get(this);
	if (HonkCooldown > 0.0f)
	{
		if (E)
		{
			E->OnHonkDud.Broadcast(GetActorLocation(), HonkCooldown);
		}
		return;
	}
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	HonkCooldown = C->HonkCooldown;
	Bird->Honk();
	const FVector Me = GetActorLocation();
	const FVector Fwd = GetActorForwardVector() * FVector(1, 1, 0);
	const float CosHalf = FMath::Cos(FMath::DegreesToRadians(C->HonkHalfAngle));
	int32 Scared = 0;
	float NearestScared = 1.0e9f;
	FVector HonkAt = Me + Fwd * 300.0f;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		IFPScareable* S = Cast<IFPScareable>(*It);
		if (!S || S->FP_IsPanicking())
		{
			continue;
		}
		const FVector D = (It->GetActorLocation() - Me) * FVector(1, 1, 0);
		const float Dist = D.Size();
		// The cone, plus a small all-round ring so a visitor brushing the goose's side still jumps.
		if (Dist <= C->HonkRange && (Dist < 140.0f || FVector::DotProduct(D.GetSafeNormal(), Fwd.GetSafeNormal()) >= CosHalf))
		{
			Scared += S->FP_Scare(this, false) ? 1 : 0;
			if (Dist < NearestScared)
			{
				NearestScared = Dist;
				HonkAt = It->GetActorLocation();
			}
		}
	}
	if (IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode()))
	{
		M->FP_CountStat(TEXT("Honks"), 1);
	}
	// The open bill points at whoever it is honking at (2.5.17).
	Bird->LookAt(HonkAt, 0.6f);
	if (Scared > 0)
	{
		TargetFlash = 0.45f;
		TargetAt = HonkAt;
	}
	CloseShot(TEXT("Honk"), 0.12f);
	if (E)
	{
		// D92: the sound wave heads at the person hit, not just straight ahead.
		const FVector ToHit = (HonkAt - Me) * FVector(1, 1, 0);
		E->OnHonk.Broadcast(Me, Scared > 0 && !ToHit.IsNearlyZero() ? ToHit.GetSafeNormal() : Fwd, Scared);
	}
}

void AFPGoose::FP_AimAt(const FVector& WorldPoint)
{
	Placement->SetAim(WorldPoint);
}

void AFPGoose::FP_SelectDefence(EFPDefenceKind Kind)
{
	Key(Kind == EFPDefenceKind::Screen ? TEXT("Pick1") : Kind == EFPDefenceKind::Sign ? TEXT("Pick2") : TEXT("Pick3"));
	Placement->Select(Kind);
}

void AFPGoose::FP_CycleDefence(int32 Direction)
{
	Key(TEXT("Wheel"));
	Placement->Cycle(Direction);
}

void AFPGoose::FP_Place()
{
	Key(TEXT("Place"));
	if (!bLocked && Placement->Place())
	{
		// The goose looks down at the spot it just claimed (the build itself pops in with dust; 2.5.17 fallback).
		Bird->LookAt(Placement->GetAim(), 0.9f, true);
		CloseShot(TEXT("Place"), 0.3f);
	}
}

void AFPGoose::FP_TearUp()
{
	Key(TEXT("TearUp"));
	if (bLocked || TearClock >= 0.0f)
	{
		return;
	}
	// Prefer the sign under the cursor, but only if the goose can reach it with its bill; else the nearest one in reach.
	const FVector Me = GetActorLocation();
	AFPDefence* Sign = Placement->NearestOwnSign(Placement->GetAim(), 220.0f);
	if (!Sign || FVector::Dist2D(Sign->GetActorLocation(), Me) > TearReach)
	{
		Sign = Placement->NearestOwnSign(Me, TearReach);
	}
	if (!Sign)
	{
		if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
		{
			E->OnPlaceDenied.Broadcast(EFPDefenceKind::Sign, NSLOCTEXT("FP", "TearCloser", "WADDLE TO A SIGN"));
		}
		return;
	}
	const FVector S = Sign->GetActorLocation();
	const FVector To = (S - Me) * FVector(1, 1, 0);
	FaceYaw = To.Rotation().Yaw;
	FaceLeft = TearTugSeconds;
	// Grip: the near face of the post, about 45 cm above the ground (sign actor origin = footprint centre).
	const UFPMatchConfig* C = UFPMatchConfig::Get(this);
	const FVector Grip = S - To.GetSafeNormal() * 24.0f - FVector(0, 0, C->Sign.Footprint.Z - 45.0f);
	Bird->Tug(Grip, TearTugSeconds);
	CloseShot(TEXT("Tear"), 0.3f);
	TearSign = Sign;
	TearClock = 0.0f;
}

void AFPGoose::FP_SetLocked(bool bInLocked)
{
	bLocked = bInLocked;
	if (bLocked)
	{
		MoveAxis = FVector2D::ZeroVector;
		GetCharacterMovement()->StopMovementImmediately();
	}
}

void AFPGoose::FP_Celebrate(bool bWon)
{
	FP_SetLocked(true);
	Bird->Celebrate(bWon);
}

void AFPGoose::FP_RespawnAt(const FVector& Location)
{
	TeleportTo(Location, FRotator(0.0f, CameraYaw, 0.0f), false, true);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	Bird->ResetFeet();
	CamFocus = Location;
}

int32 AFPGoose::FP_Bread() const { return Placement->GetBread(); }
EFPDefenceKind AFPGoose::FP_Selected() const { return Placement->GetSelected(); }
int32 AFPGoose::FP_PlacedCount(EFPDefenceKind Kind) const { return Placement->CountPlaced(Kind); }
FVector AFPGoose::FP_AimPoint() const { return Placement->GetAim(); }
bool AFPGoose::FP_CanPlaceAt(EFPDefenceKind Kind, const FVector& Point, FVector* OutSnapped, FText* OutWhy) const
{
	return Placement->CanPlace(Kind, Point, OutSnapped, OutWhy);
}

// D92 (review: "Random zoom-in and zoom-out effects occur during gameplay"): the nest check, route change and nest
// fenced events no longer pull the camera out to 14-32 m and back; the follow camera keeps one distance, and the
// banners and nest name boards carry those moments. (Before: WideLeft / PanLeft set here.)
void AFPGoose::HandleNestCheck(FVector Location, float Hold)
{
}

void AFPGoose::HandleRoute(int32 Phase, FVector Focus)
{
	PanFocus = Focus;
}

void AFPGoose::HandleNestFenced(int32 Nest, float Fence, FVector Location)
{
	PanFocus = Location;
}

void AFPGoose::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	if (CamFrame != GFrameCounter)
	{
		CamFrame = GFrameCounter;
		UpdateCamera(GetWorld() ? GetWorld()->GetDeltaSeconds() : DeltaTime);
	}
	Super::CalcCamera(DeltaTime, OutResult);
}

void AFPGoose::UpdateCamera(float Dt)
{
	// D90: lead along a smoothed velocity (the raw one wobbles with every small steering correction).
	LeadVel = (Dt > 0.0f && bCamInit) ? FMath::VInterpTo(LeadVel, GetVelocity() * FVector(1, 1, 0), Dt, 3.0f) : GetVelocity() * FVector(1, 1, 0);
	// Targets: chase (default) -> pan ahead along a new route -> wide check over all three nests.
	FVector WantFocus = GetActorLocation() + LeadVel.GetSafeNormal2D() * CameraLead * FMath::Clamp(LeadVel.Size2D() / WalkSpeed, 0.0f, 1.0f);
	float WantArm = CameraArm;
	float WantPitch = CameraPitch;
	float WantFOV = CameraFOV;
	float Speed = CameraLag;
	if (PanLeft > 0.0f)
	{
		PanLeft -= Dt;
		WantFocus = FMath::Lerp(GetActorLocation(), PanFocus, 0.5f);
		WantArm = PanArm;
		if (bFencePan)
		{
			// Fit both: half the frame width at arm A is about 0.47 A, so A >= 1.07 * distance + margin.
			WantArm = FMath::Clamp(FVector::Dist2D(GetActorLocation(), PanFocus) * 1.07f + 300.0f, PanArm, FencePanMaxArm);
		}
		WantPitch = WidePitch;
		Speed = CameraBlend;
	}
	else if (WideLeft > 0.0f)
	{
		WideLeft -= Dt;
		TArray<FVector> Nests;
		AFPPark::NestCentres(this, Nests);
		FVector C = FVector::ZeroVector;
		for (const FVector& N : Nests)
		{
			C += N;
		}
		WantFocus = Nests.Num() > 0 ? FMath::Lerp(C / Nests.Num(), GetActorLocation(), 0.25f) : GetActorLocation();
		WantArm = WideArm;
		WantPitch = WidePitch;
		WantFOV = WideFOV;
		Speed = CameraBlend;
	}
	// The hero always stays in frame: a pan or a wide check may lead the goose, never leave it (recurring miss).
	{
		const FVector Me = GetActorLocation();
		const float MaxLead = (PanLeft > 0.0f && bFencePan) ? 1.0e6f : (PanLeft > 0.0f || WideLeft > 0.0f) ? FramedLead : CameraLead * 1.5f;
		const FVector Off = (WantFocus - Me) * FVector(1, 1, 0);
		WantFocus = Me + Off.GetClampedToMaxSize(MaxLead);
	}
	WantFocus.Z = GetActorLocation().Z + CameraFocusHeight;
	if (!bCamInit || Dt <= 0.0f)
	{
		bCamInit = true;
		CamFocus = WantFocus;
	}
	else
	{
		// D92: height eases on its own slower curve (stepping into the pond or onto a boardwalk no longer bobs the view).
		const float FocusZ = FMath::FInterpTo(CamFocus.Z, WantFocus.Z, Dt, 2.0f);
		CamFocus = FMath::VInterpTo(CamFocus, WantFocus, Dt, Speed);
		CamFocus.Z = FocusZ;
		CamArm = FMath::FInterpTo(CamArm, WantArm, Dt, CameraBlend);
		CamPitch = FMath::FInterpTo(CamPitch, WantPitch, Dt, CameraBlend);
		CamFOV = FMath::FInterpTo(CamFOV, WantFOV, Dt, CameraBlend);
	}
	// C1 cap: never steeper than -30 (user, 2026-11-19).
	CamPitch = FMath::Max(CamPitch, -30.0f);
	CameraBoom->SetWorldLocation(CamFocus);
	CameraBoom->SetWorldRotation(FRotator(CamPitch, CameraYaw, 0.0f));
	CameraBoom->TargetArmLength = CamArm;
	Camera->SetFieldOfView(CamFOV);
	if (bVisitorCam)
	{
		AActor* Best = nullptr;
		float BestD = 1.0e9f;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			const IFPScareable* Sc = Cast<IFPScareable>(*It);
			if (Sc && Sc->FP_Kind() != EFPVisitorKind::Swan && It->GetVelocity().Size2D() > 60.0f)
			{
				const float D = FVector::Dist2D(It->GetActorLocation(), GetActorLocation());
				if (D < BestD)
				{
					BestD = D;
					Best = *It;
				}
			}
		}
		if (Best)
		{
			CameraBoom->SetWorldLocation(Best->GetActorLocation() - FVector(0, 0, 50.0f));
			CameraBoom->SetWorldRotation(FRotator(-6.0f, Best->GetActorRotation().Yaw + 90.0f, 0.0f));
			CameraBoom->TargetArmLength = 330.0f;
			Camera->SetFieldOfView(45.0f);
		}
	}
	if (bSwanCam)
	{
		AActor* Swan = nullptr;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			const IFPScareable* Sc = Cast<IFPScareable>(*It);
			if (Sc && Sc->FP_Kind() == EFPVisitorKind::Swan)
			{
				Swan = *It;
			}
		}
		if (Swan)
		{
			CameraBoom->SetWorldLocation(Swan->GetActorLocation());
			CameraBoom->SetWorldRotation(FRotator(-18.0f, CameraYaw, 0.0f));
			CameraBoom->TargetArmLength = 520.0f;
			// Working = standing still beside one of our structures.
			bool bByStructure = false;
			for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
			{
				bByStructure |= !It->IsRemoved() && FVector::Dist2D(It->GetActorLocation(), Swan->GetActorLocation()) < 220.0f;
			}
			SwanWorkClock = (bByStructure && Swan->GetVelocity().Size2D() < 20.0f) ? SwanWorkClock + Dt : 0.0f;
			if (SwanWorkClock > 1.0f && !bSwanShot)
			{
				bSwanShot = true;
				FScreenshotRequest::RequestScreenshot(TEXT("Close_SwanWork"), false, false);
				UE_LOG(LogFP, Log, TEXT("[FP] Close-up Close_SwanWork"));
			}
		}
	}
	if (bCloseCam)
	{
		// Side-on (the goose's left), low and close; controls keep using CameraYaw so steering is unchanged.
		CameraBoom->SetWorldLocation(GetActorLocation() + FVector(0, 0, -5.0f));
		CameraBoom->SetWorldRotation(FRotator(-8.0f, GetActorRotation().Yaw + 90.0f, 0.0f));
		CameraBoom->TargetArmLength = 290.0f;
		Camera->SetFieldOfView(45.0f);
	}
}

void AFPGoose::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bLightChannelsSet)
	{
		bLightChannelsSet = true;
		TInlineComponentArray<UPrimitiveComponent*> Prims(this);
		for (UPrimitiveComponent* P : Prims)
		{
			P->SetLightingChannels(true, true, false);
		}
	}
	HonkCooldown = FMath::Max(0.0f, HonkCooldown - DeltaSeconds);
	const FVector Me = GetActorLocation();
	// Swim only when the whole body is over water (D81, user 2026-11-22: "looks like she is floating on water"): the
	// centre alone flipped the swim pose on while half the goose still sat on the bank. Enter at a 48 cm footprint,
	// leave as soon as a 24 cm footprint touches land (hysteresis, no flicker along the edge).
	auto Footprint = [&](float R)
	{
		if (!AFPPark::IsWater(this, Me))
		{
			return false;
		}
		const FVector F = GetActorForwardVector() * FVector(1, 1, 0);
		const FVector Rt = GetActorRightVector() * FVector(1, 1, 0);
		return AFPPark::IsWater(this, Me + F * R) && AFPPark::IsWater(this, Me - F * R)
			&& AFPPark::IsWater(this, Me + Rt * R) && AFPPark::IsWater(this, Me - Rt * R);
	};
	const bool bWater = bSwimming ? Footprint(24.0f) : Footprint(48.0f);
	if (bWater != bSwimming)
	{
		bSwimming = bWater;
		if (FParse::Param(FCommandLine::Get(), TEXT("FPShoreLog")))
		{
			UE_LOG(LogTemp, Log, TEXT("[FP] GooseSwim %s at=%s t=%.1f"), bSwimming ? TEXT("on") : TEXT("off"), *Me.ToCompactString(), GetWorld()->GetTimeSeconds());
		}
		GetCharacterMovement()->MaxWalkSpeed = bSwimming ? SwimSpeed : WalkSpeed;
		if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
		{
			E->OnSplash.Broadcast(Me, bSwimming ? 1.0f : 0.0f);
		}
	}
	if (TearClock >= 0.0f)
	{
		// Mid-tug: step in to bill reach while the neck reaches, then plant; the sign comes out on the yank back.
		TearClock += DeltaSeconds;
		if (TearSign.IsValid() && TearClock < TearPullAt * 0.8f)
		{
			const FVector To = (TearSign->GetActorLocation() - Me) * FVector(1, 1, 0);
			if (To.Size() > TearGripDistance)
			{
				AddMovementInput(To.GetSafeNormal(), 0.8f);
			}
		}
		if (TearClock >= TearPullAt && TearSign.IsValid())
		{
			if (!TearSign->IsRemoved())
			{
				Placement->TearUp(TearSign.Get());
			}
			TearSign.Reset();
		}
		if (TearClock >= TearTugSeconds)
		{
			TearClock = -1.0f;
		}
	}
	if (FaceLeft > 0.0f)
	{
		FaceLeft -= DeltaSeconds;
		const FRotator R = GetActorRotation();
		SetActorRotation(FRotator(0.0f, FMath::FixedTurn(R.Yaw, FaceYaw, TurnRate * 1.5f * DeltaSeconds), 0.0f));
	}
	if (!bLocked && TearClock < 0.0f && !MoveAxis.IsNearlyZero())
	{
		const FVector Dir = ScreenUp() * MoveAxis.Y + ScreenRight() * MoveAxis.X;
		AddMovementInput(Dir.GetClampedToMaxSize(1.0f), 1.0f);
		Key(TEXT("Move"));
	}
	Bird->SetMotion(GetVelocity(), bSwimming);
	if (bCloseCam && GetVelocity().Size2D() > 220.0f && !bSwimming && GetGameTimeSinceCreation() > 12.0f)
	{
		CloseShot(TEXT("Walk"), 0.0f);
	}
	const float Speed = GetVelocity().Size2D();
	if (Speed > 40.0f)
	{
		StepClock += DeltaSeconds;
		if (StepClock >= FootstepSpacing * (bSwimming ? 1.6f : 1.0f))
		{
			StepClock = 0.0f;
			if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
			{
				E->OnFootstep.Broadcast(Me - FVector(0, 0, 44.0f), bSwimming ? 1.0f : 0.0f);
			}
		}
	}
	// D90: the camera now follows in CalcCamera, after the movement component has moved the goose this frame (from
	// here it aimed at last frame's position, a one-frame lag that shook with every uneven frame).
	UpdateHonkTarget(DeltaSeconds);
	UpdateOccluders();
	{
		// Rim sits beyond the goose as seen from the camera, high; fill sits on the camera side, low and to the left.
		const FVector Fwd = FRotator(0.0f, CameraYaw, 0.0f).Vector();
		const FVector Right = FRotator(0.0f, CameraYaw + 90.0f, 0.0f).Vector();
		RimLight->SetWorldLocation(Me + Fwd * 110.0f + Right * 40.0f + FVector(0, 0, 90.0f));
		RimLight->SetIntensity(RimCandelas);
		FillLight->SetWorldLocation(Me - Fwd * 150.0f - Right * 90.0f + FVector(0, 0, 30.0f));
		FillLight->SetIntensity(FillCandelas);
	}
}
