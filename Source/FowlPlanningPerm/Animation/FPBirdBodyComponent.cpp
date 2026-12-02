// Copyright Fowl Planning Permission. All Rights Reserved.

#include "Animation/FPBirdBodyComponent.h"
#include "Feedback/FPFeedback.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Engine/StaticMesh.h"

namespace
{
	const float NeckSeg = 15.0f;

	const TCHAR* SpeciesName(EFPBirdSpecies S)
	{
		return S == EFPBirdSpecies::Swan ? TEXT("Swan") : S == EFPBirdSpecies::Duck ? TEXT("Duck") : TEXT("Goose");
	}

	float Smooth(float T) { T = FMath::Clamp(T, 0.0f, 1.0f); return T * T * (3.0f - 2.0f * T); }
}

UFPBirdBodyComponent::UFPBirdBodyComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UStaticMeshComponent* UFPBirdBodyComponent::MakePart(FName Name, FName MeshName, FName MaterialName, USceneComponent* Parent)
{
	AActor* Owner = GetOwner();
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner, Name);
	// Parts swing every frame: never let last frame's occlusion result cull a part that just swung out from behind the
	// body (a neck segment vanished for a frame in the tug close-up). Custom-depth primitives skip occlusion culling.
	C->SetBoundsScale(2.0f);
	C->SetRenderCustomDepth(true);
	const FString Sp = SpeciesName(Species);
	// Shared generated parts (SM_FP_Bird_<Part>); the species is in the per-slot materials.
	UStaticMesh* M = FPFeedback::FindMesh(this, FName(*FString::Printf(TEXT("Bird_%s"), *MeshName.ToString())));
	if (M)
	{
		C->SetStaticMesh(M);
		// Slot names come from the generator (Body, Belly, Wing, Dark, Neck, Eye, Cheek, Beak, Leg) -> MI_FP_<Species><Slot>.
		const TArray<FStaticMaterial>& Slots = M->GetStaticMaterials();
		for (int32 I = 0; I < Slots.Num(); ++I)
		{
			if (UMaterialInterface* SM = FPFeedback::FindMaterial(this, FName(*FString::Printf(TEXT("%s%s"), *Sp, *Slots[I].MaterialSlotName.ToString()))))
			{
				C->SetMaterial(I, SM);
			}
		}
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetReceivesDecals(false);
		C->SetCastShadow(true);
		C->SetupAttachment(Parent);
		C->RegisterComponent();
		Owner->AddInstanceComponent(C);
		return C;
	}
	if (!M)
	{
		bFallback = true;
		static const TMap<FName, FString> Shapes = {
			{ TEXT("Body"), TEXT("/Engine/BasicShapes/Sphere.Sphere") }, { TEXT("Head"), TEXT("/Engine/BasicShapes/Sphere.Sphere") },
			{ TEXT("Cheek"), TEXT("/Engine/BasicShapes/Sphere.Sphere") }, { TEXT("Beak"), TEXT("/Engine/BasicShapes/Cone.Cone") },
			{ TEXT("Neck"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder") }, { TEXT("Leg"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder") },
			{ TEXT("Wing"), TEXT("/Engine/BasicShapes/Sphere.Sphere") }, { TEXT("Tail"), TEXT("/Engine/BasicShapes/Cone.Cone") },
			{ TEXT("Foot"), TEXT("/Engine/BasicShapes/Cube.Cube") },
		};
		const FString* P = Shapes.Find(MeshName);
		M = LoadObject<UStaticMesh>(nullptr, P ? **P : TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	}
	C->SetStaticMesh(M);
	if (UMaterialInterface* Mat = FPFeedback::FindMaterial(this, FName(*FString::Printf(TEXT("%s%s"), *Sp, *MaterialName.ToString()))))
	{
		for (int32 I = 0; I < C->GetNumMaterials(); ++I)
		{
			// Generated meshes carry their own slots (MI per slot by name); only the greybox shapes get one tint.
			if (bFallback)
			{
				C->SetMaterial(I, Mat);
			}
		}
	}
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCanEverAffectNavigation(false);
	C->SetReceivesDecals(false);
	C->SetCastShadow(true);
	C->SetupAttachment(Parent);
	C->RegisterComponent();
	Owner->AddInstanceComponent(C);
	return C;
}

void UFPBirdBodyComponent::Build()
{
	if (bBuilt || !GetOwner())
	{
		return;
	}
	bBuilt = true;
	AActor* Owner = GetOwner();
	const float S = Size;
	IdleSeed = FMath::FRand() * 10.0f;
	auto Joint = [&](const TCHAR* Name, USceneComponent* Parent, const FVector& Rel)
	{
		USceneComponent* J = NewObject<USceneComponent>(Owner, Name);
		J->SetupAttachment(Parent);
		J->SetRelativeLocation(Rel);
		J->RegisterComponent();
		Owner->AddInstanceComponent(J);
		return J;
	};
	const bool bSwan = Species == EFPBirdSpecies::Swan;
	Pelvis = Joint(TEXT("BirdPelvis"), this, FVector::ZeroVector);
	Body = MakePart(TEXT("BirdBody"), TEXT("Body"), TEXT("Body"), Pelvis);
	Tail = MakePart(TEXT("BirdTail"), TEXT("Tail"), TEXT("Dark"), Pelvis);
	WingL = MakePart(TEXT("BirdWingL"), TEXT("Wing"), TEXT("Wing"), Pelvis);
	WingR = MakePart(TEXT("BirdWingR"), TEXT("Wing"), TEXT("Wing"), Pelvis);
	USceneComponent* Prev = Joint(TEXT("BirdNeck0J"), Pelvis, FVector(22.0f, 0.0f, 50.0f) * S);
	const int32 Segs = bSwan ? 3 : 3;
	const float SegLen = NeckSeg * S * (bSwan ? 1.45f : Species == EFPBirdSpecies::Duck ? 0.6f : 1.0f);
	TArray<USceneComponent*> NeckJoints;
	for (int32 I = 0; I < Segs; ++I)
	{
		USceneComponent* J = I == 0 ? Prev : Joint(*FString::Printf(TEXT("BirdNeck%dJ"), I), Prev, FVector(0.0f, 0.0f, SegLen));
		NeckJoints.Add(J);
		UStaticMeshComponent* Seg = MakePart(*FString::Printf(TEXT("BirdNeck%d"), I), TEXT("Neck"), TEXT("Neck"), J);
		Neck.Add(Seg);
		Prev = J;
	}
	USceneComponent* HeadJ = Joint(TEXT("BirdHeadJ"), Prev, FVector(0.0f, 0.0f, SegLen));
	Head = MakePart(TEXT("BirdHead"), TEXT("Head"), TEXT("Neck"), HeadJ);
	Cheek = MakePart(TEXT("BirdCheek"), TEXT("Cheek"), TEXT("Cheek"), HeadJ);
	Beak = MakePart(TEXT("BirdBeak"), TEXT("Beak"), TEXT("Beak"), HeadJ);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		USceneComponent* LJ = Joint(*FString::Printf(TEXT("BirdLeg%dJ"), Side), this, FVector::ZeroVector);
		LJ->SetUsingAbsoluteLocation(true);
		LJ->SetUsingAbsoluteRotation(true);
		LJ->SetUsingAbsoluteScale(true);
		Legs.Add(MakePart(*FString::Printf(TEXT("BirdLeg%d"), Side), TEXT("Leg"), TEXT("Leg"), LJ));
		USceneComponent* UJ = Joint(*FString::Printf(TEXT("BirdThigh%dJ"), Side), this, FVector::ZeroVector);
		UJ->SetUsingAbsoluteLocation(true);
		UJ->SetUsingAbsoluteRotation(true);
		UJ->SetUsingAbsoluteScale(true);
		// The upper segment (the drumstick) is thicker so the leg reads as a bird leg, not a stick.
		UpperLegs.Add(MakePart(*FString::Printf(TEXT("BirdThigh%d"), Side), TEXT("Leg"), TEXT("Leg"), UJ));
		USceneComponent* FJ = Joint(*FString::Printf(TEXT("BirdFoot%dJ"), Side), this, FVector::ZeroVector);
		FJ->SetUsingAbsoluteLocation(true);
		FJ->SetUsingAbsoluteRotation(true);
		FJ->SetUsingAbsoluteScale(true);
		Feet.Add(MakePart(*FString::Printf(TEXT("BirdFoot%d"), Side), TEXT("Foot"), TEXT("Leg"), FJ));
	}
	if (!bFallback)
	{
		// Generated parts are authored at goose size with joint pivots: place them and scale by Size.
		Body->SetRelativeLocation(FVector(0, 0, 40) * S);
		Body->SetRelativeScale3D(FVector(S));
		Tail->SetRelativeLocation(FVector(-28, 0, 46) * S);
		Tail->SetRelativeScale3D(FVector(S));
		WingL->SetRelativeLocation(FVector(-2, -15.5f, 47) * S);
		WingR->SetRelativeLocation(FVector(-2, 15.5f, 47) * S);
		WingL->SetRelativeScale3D(FVector(S));
		WingR->SetRelativeScale3D(FVector(S));
		for (UStaticMeshComponent* N : Neck)
		{
			N->SetRelativeLocation(FVector::ZeroVector);
			N->SetRelativeScale3D(FVector(S, S, SegLen / 15.0f));
		}
		Head->SetRelativeScale3D(FVector(S));
		Cheek->SetRelativeScale3D(FVector(S));
		Beak->SetRelativeScale3D(FVector(S));
		Cheek->SetVisibility(Species != EFPBirdSpecies::Duck);
		for (UStaticMeshComponent* L : Legs)
		{
			L->SetRelativeScale3D(FVector(S, S, 1.0f));
		}
		for (UStaticMeshComponent* L : UpperLegs)
		{
			// The thigh is feathered (body colour) and thick, so the visible bare leg is only the lower tarsus, as on a goose.
			L->SetRelativeScale3D(FVector(2.2f * S, 2.2f * S, 1.0f));
			if (UMaterialInterface* BM = FPFeedback::FindMaterial(this, FName(*(FString(SpeciesName(Species)) + TEXT("Body")))))
			{
				L->SetMaterial(0, BM);
			}
		}
		for (UStaticMeshComponent* F : Feet)
		{
			F->SetRelativeScale3D(FVector(S));
		}
	}
	if (bFallback)
	{
		// Greybox proportions on engine shapes (centre pivots) until the generated parts are imported.
		Body->SetRelativeLocation(FVector(0, 0, 40) * S);
		Body->SetRelativeScale3D(FVector(0.62f, 0.36f, 0.32f) * S);
		Tail->SetRelativeLocationAndRotation(FVector(-34, 0, 46) * S, FRotator(-100.0f, 0, 0));
		Tail->SetRelativeScale3D(FVector(0.14f, 0.18f, 0.16f) * S);
		WingL->SetRelativeLocation(FVector(-4, -15, 47) * S);
		WingR->SetRelativeLocation(FVector(-4, 15, 47) * S);
		WingL->SetRelativeScale3D(FVector(0.46f, 0.07f, 0.2f) * S);
		WingR->SetRelativeScale3D(FVector(0.46f, 0.07f, 0.2f) * S);
		for (UStaticMeshComponent* N : Neck)
		{
			N->SetRelativeLocation(FVector(0, 0, SegLen * 0.5f));
			N->SetRelativeScale3D(FVector(0.085f * S, 0.085f * S, SegLen / 100.0f));
		}
		Head->SetRelativeLocation(FVector(3, 0, 3) * S);
		Head->SetRelativeScale3D(FVector(0.16f, 0.12f, 0.12f) * S);
		Cheek->SetRelativeLocation(FVector(3, 0, 0) * S);
		Cheek->SetRelativeScale3D(FVector(0.1f, 0.13f, 0.08f) * S);
		Beak->SetRelativeLocationAndRotation(FVector(14, 0, 2) * S, FRotator(-90.0f, 0, 0));
		Beak->SetRelativeScale3D(FVector(0.06f, 0.05f, 0.1f) * S);
		for (UStaticMeshComponent* L : Legs)
		{
			L->SetRelativeLocation(FVector(0, 0, -50));
			L->SetRelativeScale3D(FVector(0.05f * S, 0.05f * S, 1.0f));
		}
		for (UStaticMeshComponent* F : Feet)
		{
			F->SetRelativeLocation(FVector(4, 0, 1) * S);
			F->SetRelativeScale3D(FVector(0.14f, 0.1f, 0.02f) * S);
		}
	}
	ResetFeet();
}

void UFPBirdBodyComponent::ResetFeet()
{
	const FTransform T = GetComponentTransform();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector P = T.TransformPosition(FVector(2.0f, (Side == 0 ? -HipWidth : HipWidth), 0.0f) * Size);
		FootPlant[Side] = FootFrom[Side] = FootTo[Side] = P;
	}
	StepT = 1.0f;
	bFeetInit = true;
}

void UFPBirdBodyComponent::PoseLeg(int32 Side, const FVector& FootWorld, float Dt, float Curl)
{
	if (!Legs.IsValidIndex(Side))
	{
		return;
	}
	const float S = Size;
	const FTransform PT = Pelvis->GetComponentTransform();
	const FVector Fwd = GetComponentTransform().GetUnitAxis(EAxis::X);
	const FVector Hip = PT.TransformPosition(FVector(-2.0f, Side == 0 ? -HipWidth : HipWidth, 30.0f) * S);
	const FVector Ankle = FootWorld + FVector(0, 0, 2.5f * S);
	// Two-bone solve with fixed lengths; the middle joint bends backward (a goose's "knee" is its ankle).
	const float L1 = UpperLeg * S;
	const float L2 = LowerLeg * S;
	const FVector ToA = Ankle - Hip;
	const float DRaw = ToA.Size();
	const float D = FMath::Clamp(DRaw, FMath::Abs(L1 - L2) + 0.5f, L1 + L2 - 0.05f);
	DbgClamp += DRaw > L1 + L2 - 0.05f ? 1 : 0;
	DbgPose += 1;
	const FVector Dir = DRaw > KINDA_SMALL_NUMBER ? ToA / DRaw : FVector(0, 0, -1);
	const FVector Reach = Hip + Dir * D;
	const float Along = (L1 * L1 - L2 * L2 + D * D) / (2.0f * D);
	const float Out = FMath::Sqrt(FMath::Max(L1 * L1 - Along * Along, 0.0f));
	FVector Bend = (-Fwd) - Dir * FVector::DotProduct(-Fwd, Dir);
	Bend = Bend.IsNearlyZero() ? -Fwd : Bend.GetSafeNormal();
	const FVector Knee = Hip + Dir * Along + Bend * Out;
	auto Aim = [&](USceneComponent* J, const FVector& From, const FVector& To, float Len)
	{
		// The leg mesh runs 100 cm down its joint's -Z: point -Z from -> to and scale to the fixed length.
		J->SetWorldLocation(From);
		J->SetWorldRotation(FRotationMatrix::MakeFromZX((From - To).GetSafeNormal(), Fwd).Rotator());
		J->SetWorldScale3D(FVector(1.0f, 1.0f, Len / 100.0f));
	};
	if (UpperLegs.IsValidIndex(Side))
	{
		Aim(UpperLegs[Side]->GetAttachParent(), Hip, Knee, L1);
	}
	Aim(Legs[Side]->GetAttachParent(), Knee, Reach, L2);
	// Foot: under the shin, toes along the body's heading, turned out a little; toes curl down mid-swing.
	USceneComponent* FJ = Feet[Side]->GetAttachParent();
	FJ->SetWorldLocation(Reach - FVector(0, 0, 2.5f * S));
	DbgLastFoot = Reach - FVector(0, 0, 2.5f * S);
	FJ->SetWorldRotation(FRotator(-Curl, GetComponentRotation().Yaw + (Side == 0 ? -FootSplay : FootSplay), 0.0f));
}

void UFPBirdBodyComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bBuilt)
	{
		return;
	}
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	Time += Dt;
	HonkT += Dt;
	StunLeft = FMath::Max(0.0f, StunLeft - Dt);
	const float S = Size;
	Speed = Vel.Size2D();
	SwimBlend = FMath::FInterpTo(SwimBlend, bSwim ? 1.0f : 0.0f, Dt, 6.0f);
	const FTransform T = GetComponentTransform();
	const FVector Fwd = T.GetUnitAxis(EAxis::X);
	const FVector Right = T.GetUnitAxis(EAxis::Y);
	const FVector Ground = T.GetLocation();
	const float Walk = FMath::Clamp(Speed / 120.0f, 0.0f, 1.0f) * (1.0f - SwimBlend);

	// ---- Feet: a walk cycle with both feet down between steps; legs fold under in water ----
	if (!bFeetInit)
	{
		ResetFeet();
	}
	const bool bMoving = Speed > 15.0f;
	// Swing time follows speed so each step covers the ground the body covers; a short double-support gap follows.
	const float Period = FMath::Clamp(StrideLength * S / FMath::Max(Speed, 1.0f), MinStepTime, 0.30f);
	const float Cycle = Period * (1.0f + DoubleSupport);
	auto RestFor = [&](int32 Side, float Lead)
	{
		return Ground + Fwd * Lead + Right * (Side == 0 ? -HipWidth : HipWidth) * S;
	};
	auto GroundAt = [&](const FVector& P)
	{
		float GroundZ = Ground.Z;
		FHitResult FH;
		FCollisionQueryParams FQ(SCENE_QUERY_STAT(FPBirdFoot), false, GetOwner());
		if (GetWorld()->LineTraceSingleByChannel(FH, FVector(P.X, P.Y, Ground.Z + 25.0f * S), FVector(P.X, P.Y, Ground.Z - 30.0f * S), ECC_WorldStatic, FQ))
		{
			// Only small steps (slopes, deck lips): never reach down to a pond bed the leg cannot span.
			GroundZ = FMath::Clamp(FH.ImpactPoint.Z, Ground.Z - 6.0f * S, Ground.Z + 12.0f * S);
		}
		return GroundZ;
	};
	// Horizontal reach the fixed legs allow at standing hip height (a planted foot beyond it would be dragged).
	const float HipH = (30.0f - StanceDrop - 2.5f) * S;
	const float LegMax = 0.95f * (UpperLeg + LowerLeg) * S;
	const float MaxReach = FMath::Sqrt(FMath::Max(LegMax * LegMax - HipH * HipH, 25.0f));
	if (SwimBlend < 0.5f)
	{
		// Spend this frame's time exactly: finish a swing, wait the double-support gap, start the next swing, all
		// inside one frame if they fit (whole-frame rounding made every cycle ~30 % long at 30 fps and feet ran out of reach).
		auto StartStep = [&]()
		{
			// A planted foot near the end of its reach goes first; otherwise feet alternate.
			const FVector OffOther = (FootPlant[1 - Swing] - RestFor(1 - Swing, 0.0f)) * FVector(1, 1, 0);
			const FVector OffThis = (FootPlant[Swing] - RestFor(Swing, 0.0f)) * FVector(1, 1, 0);
			if (OffOther.Size() > MaxReach * 0.85f && OffOther.Size() > OffThis.Size())
			{
				Swing = 1 - Swing;
				DbgOver += 1;
			}
			// Aim where the hip will be at landing, plus half a cycle of lead: the foot lands ahead and leaves behind.
			const float Lead = bMoving ? FMath::Min(Speed * Cycle * 0.5f + Speed * Period, StrideLength * S * 1.6f) : 2.0f * S;
			const FVector Want = RestFor(Swing, Lead);
			if (bMoving || FVector::Dist2D(FootPlant[Swing], RestFor(Swing, 2.0f * S)) > 5.0f * S)
			{
				FootFrom[Swing] = FootPlant[Swing];
				FootTo[Swing] = Want;
				FootTo[Swing].Z = GroundAt(Want);
				StepT = 0.0f;
				return true;
			}
			return false;
		};
		float TimeLeft = Dt;
		for (int32 Guard = 0; Guard < 6 && TimeLeft > 0.0f; ++Guard)
		{
			if (StepT < 1.0f)
			{
				const float Need = (1.0f - StepT) * Period;
				if (Need > TimeLeft)
				{
					StepT += TimeLeft / Period;
					TimeLeft = 0.0f;
					break;
				}
				TimeLeft -= Need;
				StepT = 1.0f;
				FootPlant[Swing] = FootTo[Swing];
				Swing = 1 - Swing;
				GapLeft = bMoving ? Period * DoubleSupport : 0.0f;
			}
			else if (GapLeft > 0.0f)
			{
				const float Use = FMath::Min(GapLeft, TimeLeft);
				GapLeft -= Use;
				TimeLeft -= Use;
			}
			else if (!StartStep())
			{
				break;
			}
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			FVector P = FootPlant[Side];
			float Curl = 0.0f;
			if (Side == Swing && StepT < 1.0f)
			{
				P = FMath::Lerp(FootFrom[Side], FootTo[Side], Smooth(StepT));
				P.Z = FMath::Lerp(FootFrom[Side].Z, FootTo[Side].Z, StepT) + FMath::Sin(PI * StepT) * FootLift * S;
				Curl = ToeCurl * FMath::Sin(PI * FMath::Min(1.0f, StepT * 1.3f));
			}
			else
			{
				P.Z = GroundAt(P);
				FootPlant[Side].Z = P.Z;
			}
			// A foot the body has teleported away from (respawn) snaps home rather than stretching.
			if (FVector::Dist2D(P, Ground) > 60.0f * S)
			{
				ResetFeet();
				P = FootPlant[Side];
			}
			// Blend toward the tucked pose while entering water.
			const FVector Tuck = Ground + Fwd * (-6.0f * S) + Right * (Side == 0 ? -HipWidth : HipWidth) * 0.7f * S + FVector(0, 0, 12.0f * S);
			const float TuckA = FMath::Clamp(SwimBlend * 2.0f, 0.0f, 1.0f);
			PoseLeg(Side, FMath::Lerp(P, Tuck, TuckA), Dt, FMath::Lerp(Curl, ToeCurl, TuckA));
			if (!(Side == Swing && StepT < 1.0f))
			{
				const float Err = FVector::Dist(DbgLastFoot, P);
				DbgErrSum += Err; DbgErrN += 1; DbgErrMax = FMath::Max(DbgErrMax, Err);
				DbgPlantMove += FVector::Dist2D(P, DbgPrevPlant[Side]) < 30.0f ? FVector::Dist2D(P, DbgPrevPlant[Side]) : 0.0f;
			}
			DbgPrevPlant[Side] = P;
		}
	}
	else
	{
		// Swimming: legs folded under the body, paddling slowly below the waterline (nothing pops in or out).
		ResetFeet();
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float Paddle = FMath::Sin(Time * (3.0f + Speed * 0.03f) + Side * PI) * 4.0f * S;
			const FVector Tuck = Ground + Fwd * (-6.0f * S + Paddle) + Right * (Side == 0 ? -HipWidth : HipWidth) * 0.7f * S
				+ FVector(0, 0, (12.0f - SwimSink) * S);
			PoseLeg(Side, Tuck, Dt, ToeCurl);
		}
	}

	DbgClock += Dt;
	if (DbgClock > 3.0f && Species == EFPBirdSpecies::Goose && FParse::Param(FCommandLine::Get(), TEXT("FPFootLog")))
	{
		UE_LOG(LogTemp, Log, TEXT("[FP] Debug legs: poses=%d clamped=%d overreach=%d drawn-vs-plant mean=%.2f max=%.2f plant-move=%.1f speed=%.0f"), DbgPose, DbgClamp, DbgOver, DbgErrN ? DbgErrSum / DbgErrN : 0.0f, DbgErrMax, DbgPlantMove, Speed);
		DbgClock = 0.0f; DbgPose = DbgClamp = DbgOver = 0; DbgErrSum = DbgErrMax = DbgPlantMove = 0.0f; DbgErrN = 0;
	}
	// ---- Pelvis: waddle roll toward the stance foot, bob, swim sink ----
	const float StepWave = StepT < 1.0f ? FMath::Sin(PI * StepT) : 0.0f;
	const float Roll = WaddleRoll * Walk * StepWave * (Swing == 0 ? 1.0f : -1.0f) + SwimBlend * FMath::Sin(Time * 2.3f + IdleSeed) * 2.0f;
	// D92 (review: "The duck's movement is too steady and unnatural"): a real bounce on every step, the body leans
	// into speeding up and rocks back when it brakes, and it banks into turns (it used to glide level at one height).
	const float Bob = 3.6f * S * Walk * StepWave + SwimBlend * (FMath::Sin(Time * 2.2f + IdleSeed) * 1.5f - SwimSink * S);
	const bool bGripping = TugT < TugLen;
	const float AccelNow = Dt > 0.0f ? (Speed - PrevSpeed) / Dt : 0.0f;
	PrevSpeed = Speed;
	AccelSmooth = FMath::FInterpTo(AccelSmooth, AccelNow, Dt, 6.0f);
	const FVector VDir = Vel.GetSafeNormal2D();
	float TurnNow = 0.0f;
	if (Speed > 20.0f && !PrevVelDir.IsNearlyZero() && Dt > 0.0f)
	{
		TurnNow = FMath::RadiansToDegrees(FMath::Atan2(FVector::CrossProduct(PrevVelDir, VDir).Z, FVector::DotProduct(PrevVelDir, VDir))) / Dt;
	}
	PrevVelDir = Speed > 20.0f ? VDir : PrevVelDir;
	TurnSmooth = FMath::FInterpTo(TurnSmooth, TurnNow, Dt, 5.0f);
	const float SurgeLean = FMath::Clamp(-AccelSmooth * 0.012f, -7.0f, 6.0f) * (1.0f - SwimBlend * 0.6f);
	const float Bank = FMath::Clamp(TurnSmooth * 0.035f, -9.0f, 9.0f) * FMath::Clamp(Speed / 80.0f, 0.0f, 1.0f);
	const float Lean = (bGripping ? -3.0f : -6.0f * Walk - (bCheer ? -8.0f : 0.0f)) + SurgeLean;
	// While gripping, the body stays upright and the feet stay planted (no waddle roll).
	// Fully afloat the folded legs are under the water (a swimming goose shows none); they fold during the transition.
	const bool bLegsShown = SwimBlend < 0.8f;
	for (UStaticMeshComponent* L : Legs) { L->SetVisibility(bLegsShown); }
	for (UStaticMeshComponent* L : UpperLegs) { L->SetVisibility(bLegsShown); }
	for (UStaticMeshComponent* F : Feet) { F->SetVisibility(bLegsShown); }
	// The body shifts over the stance foot (the waddle).
	const float Shift = 1.8f * S * Walk * StepWave * (Swing == 0 ? 1.0f : -1.0f);
	// Swimming (D81): each paddle stroke pushes the body forward a little and dips the chest, so the goose does not
	// glide like a toy on rails; the surge follows the paddle rhythm and fades out when it stops.
	const float SwimMove = SwimBlend * FMath::Clamp(Speed / 120.0f, 0.0f, 1.0f);
	const float Stroke = FMath::Sin(Time * 2.0f * (3.0f + Speed * 0.03f));
	const float Surge = SwimMove * Stroke * 1.6f * S;
	const float SwimPitch = SwimMove * (-2.5f - 1.5f * Stroke);
	// D82: the body yaws toward the stance foot as it waddles (a goose walk swings the whole body, not just the roll).
	const float SwayYaw = bGripping ? 0.0f : 5.0f * Walk * StepWave * (Swing == 0 ? 1.0f : -1.0f);
	Pelvis->SetRelativeLocationAndRotation(FVector(Surge, Shift, Bob - StanceDrop * S * (1.0f - SwimBlend)), FRotator(Lean + SwimPitch, SwayYaw, bGripping ? 0.0f : Roll + Bank));

	// ---- Neck and head ----
	const float Honk = HonkT < 0.45f ? FMath::Sin(PI * FMath::Clamp(HonkT / 0.45f, 0.0f, 1.0f)) : 0.0f;
	const float Breath = FMath::Sin(Time * 1.7f + IdleSeed);
	float L0 = 18.0f + 10.0f * Walk + 4.0f * Breath * (1.0f - Walk);
	float L1 = -6.0f;
	float L2 = -16.0f;
	// Walking: the head bobs forward and back once per step.
	// D92: a stronger pump, and the head swings into the turn ahead of the body.
	const float NeckBob = 11.0f * Walk * FMath::Sin(2.0f * PI * StepT);
	L1 += NeckBob;
	// Honk: neck thrusts forward and low, like a real goose hissing.
	L0 += 42.0f * Honk;
	L1 += 18.0f * Honk;
	L2 += 10.0f * Honk;
	if (bWorking)
	{
		const float Peck = 0.5f + 0.5f * FMath::Sin(Time * 9.0f);
		L0 += 45.0f; L1 += 25.0f + 15.0f * Peck; L2 += 10.0f;
	}
	if (bCheer)
	{
		L0 -= 14.0f; L1 -= 6.0f;
	}
	if (bSulk)
	{
		L0 += 30.0f; L1 += 22.0f; L2 += 20.0f;
	}
	// Tug: the neck stretches forward and down so the bill closes on a grip about 80 cm ahead at 45-55 cm high,
	// holds, then yanks back (2.5.17: the contact is visible, nothing passes into the mesh).
	if (TugT < TugLen)
	{
		TugT += Dt;
		const float U = FMath::Clamp(TugT / FMath::Max(TugLen, 0.05f), 0.0f, 1.0f);
		const float In = Smooth(FMath::Clamp(U / 0.45f, 0.0f, 1.0f));
		const float Back = Smooth(FMath::Clamp((U - 0.65f) / 0.35f, 0.0f, 1.0f));
		const float A = In * (1.0f - 0.55f * Back);
		// A forward reach, not a collapse: the neck lowers ~40 deg in total and the head stays level (reviewer: no
		// "dead bird" read).
		// Swimming, the body already sits at the waterline: reach flatter so the neck never dips under the water.
		L0 = FMath::Lerp(L0, FMath::Lerp(48.0f, 34.0f, SwimBlend), A);
		L1 = FMath::Lerp(L1, FMath::Lerp(14.0f, 6.0f, SwimBlend), A);
		L2 = FMath::Lerp(L2, FMath::Lerp(6.0f, 0.0f, SwimBlend), A);
	}
	// Idle look-around (yaw on the head joint).
	float HeadYaw = (1.0f - Walk) * 25.0f * FMath::Sin(Time * 0.6f + IdleSeed) * FMath::Sin(Time * 0.23f + IdleSeed * 2.0f)
		+ FMath::Clamp(TurnSmooth * 0.08f, -25.0f, 25.0f);
	if (StunLeft > 0.0f)
	{
		HeadYaw = 28.0f * FMath::Sin(Time * 16.0f);
	}
	if (LookLeft > 0.0f || TugT < TugLen)
	{
		// Look-at: the head turns toward the point (clamped to the neck's comfortable range).
		LookLeft = FMath::Max(0.0f, LookLeft - Dt);
		const FVector Local = GetComponentTransform().InverseTransformPosition(LookPoint);
		HeadYaw = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)), -70.0f, 70.0f);
	}
	const float Lns[3] = { L0, L1, L2 };
	float Sum = 0.0f;
	for (int32 I = 0; I < Neck.Num(); ++I)
	{
		Sum += Lns[FMath::Min(I, 2)];
		Neck[I]->GetAttachParent()->SetRelativeRotation(FRotator(-Lns[FMath::Min(I, 2)], 0.0f, 0.0f));
	}
	if (Head)
	{
		// Keep the beak near level whatever the neck does.
		// Place: the head dips toward the spot it builds on and comes back up (2.5.17 "head sets it down").
		NodT += Dt;
		const float Nod = NodT < 0.7f ? 34.0f * FMath::Sin(PI * NodT / 0.7f) : 0.0f;
		Head->GetAttachParent()->SetRelativeRotation(FRotator(Sum * 0.92f - 4.0f - 14.0f * Honk - Nod, HeadYaw, 0.0f));
	}

	// ---- Wings ----
	// D82: a hurrying goose holds its wings a little off the body, lifting with each step (geese balance with them).
	float Wing = 4.0f + 22.0f * Honk + Walk * (5.0f + 3.0f * StepWave);
	if (bCheer)
	{
		Wing = 60.0f + 25.0f * FMath::Sin(Time * 11.0f);
	}
	if (StunLeft > 0.0f)
	{
		Wing = 12.0f + 8.0f * FMath::Sin(Time * 20.0f);
	}
	WingL->SetRelativeRotation(FRotator(0.0f, 0.0f, -Wing));
	WingR->SetRelativeRotation(FRotator(0.0f, 0.0f, Wing));
	Tail->SetRelativeRotation(FRotator(bFallback ? -100.0f : 0.0f, 12.0f * Walk * FMath::Sin(2.0f * PI * StepT), 0.0f));
}
