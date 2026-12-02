// Copyright Fowl Planning Permission. All Rights Reserved.

#include "FactoryQA/FPFootLogSubsystem.h"
#include "Interfaces/FPInterfaces.h"
#include "World/FPPark.h"
#include "Animation/FPAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Misc/CommandLine.h"
#include "FowlPlanningPerm.h"

namespace
{
	constexpr float PlantBand = 2.5f;      // cm above the foot's own recent lowest point
	constexpr float MinDecay = 30.0f;      // cm/s the remembered lowest point creeps up (follows slopes / decks)
}

bool UFPFootLogSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && W->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("FPFootLog"));
}

void UFPFootLogSubsystem::TrackFoot(const FString& Key, const FString& Class, const FVector& Pos, float Dt, bool bBird, AActor* Owner)
{
	FFoot& F = Feet.FindOrAdd(Key);
	if (!F.bInit)
	{
		F.bInit = true;
		F.Last = Pos;
		F.MinZ = Pos.Z;
		return;
	}
	F.MinZ = FMath::Min(F.MinZ + MinDecay * Dt, Pos.Z);
	// Bird feet are exact (code-driven): 1 cm; skeletal foot bones wobble a little more in the clip.
	const bool bPlanted = Pos.Z <= F.MinZ + (bBird ? 1.0f : PlantBand);
	const float Step = FVector::Dist2D(Pos, F.Last);
	// Ignore teleports (respawns): no real foot moves 60 cm in one frame.
	if (bPlanted && F.bPlanted && Step < 60.0f)
	{
		F.StanceDrift += Step;
		F.StanceTime += Dt;
	}
	if (!bPlanted && F.bPlanted)
	{
		if (F.StanceTime > 0.08f && F.StanceTime <= 0.8f)
		{
			// A walking/running step.
			Stats.FindOrAdd(Class).Drifts.Add(F.StanceDrift);
		}
		else if (F.StanceTime > 0.8f)
		{
			// Standing (queue, fence work): report the drift rate instead.
			FStats& S = Stats.FindOrAdd(Class);
			S.IdleDrift += F.StanceDrift;
			S.IdleTime += F.StanceTime;
			static int32 Logged = 0;
			if (Owner && F.StanceDrift / F.StanceTime > 30.0f && Logged < 15)
			{
				++Logged;
				FString Clip = TEXT("-");
				TInlineComponentArray<USkeletalMeshComponent*> Ms(Owner);
				for (USkeletalMeshComponent* M : Ms)
				{
					if (UFPAnimInstance* AI = Cast<UFPAnimInstance>(M->GetAnimInstance()))
					{
						Clip = GetNameSafe(AI->GetAction());
						Clip += FString::Printf(TEXT(" gs=%.0f"), AI->GroundSpeed);
					}
				}
				UE_LOG(LogFP, Log, TEXT("[FP] FootLog long stance %s %.1fs drift %.0f cm vel=%.0f clip=%s"), *Owner->GetName(), F.StanceTime, F.StanceDrift, Owner->GetVelocity().Size2D(), *Clip);
			}
		}
		F.StanceDrift = 0.0f;
		F.StanceTime = 0.0f;
	}
	if (bPlanted && bBird && Owner)
	{
		// How far a planted bird foot floats above (or sinks below) the real ground.
		FHitResult H;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(FPFootLog), false, Owner);
		if (GetWorld()->LineTraceSingleByChannel(H, Pos + FVector(0, 0, 30.0f), Pos - FVector(0, 0, 60.0f), ECC_WorldStatic, Q))
		{
			const float Gap = FMath::Abs(Pos.Z - H.ImpactPoint.Z);
			FStats& S = Stats.FindOrAdd(Class);
			S.FloatSum += Gap;
			S.FloatN += 1;
			S.FloatMax = FMath::Max(S.FloatMax, Gap);
		}
	}
	F.bPlanted = bPlanted;
	F.Last = Pos;
}

void UFPFootLogSubsystem::Tick(float DeltaTime)
{
	const float Dt = FMath::Max(DeltaTime, 0.001f);
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* A = *It;
		FString Class;
		bool bWaterMatters = false;
		if (const IFPScareable* Sc = Cast<IFPScareable>(A))
		{
			const EFPVisitorKind K = Sc->FP_Kind();
			Class = K == EFPVisitorKind::Swan ? TEXT("Swan") : K == EFPVisitorKind::Influencer ? TEXT("Influencer") : TEXT("Surveyor");
			bWaterMatters = K != EFPVisitorKind::Swan;
		}
		else if (Cast<APawn>(A))
		{
			Class = TEXT("Goose");
		}
		else if (A->GetClass()->GetName().Contains(TEXT("Duck")))
		{
			Class = TEXT("Duck");
		}
		else
		{
			continue;
		}
		const FString Id = A->GetName();
		if (!Seen.Contains(Id))
		{
			Seen.Add(Id);
			Stats.FindOrAdd(Class).Bodies += 1;
		}
		// Over open water, not on a boardwalk deck (deck tops are +10 cm, so a capsule there stands at ~100 cm).
		if (bWaterMatters && A->GetActorLocation().Z < 95.0f && AFPPark::IsWater(this, A->GetActorLocation()))
		{
			Stats.FindOrAdd(Class).WaterSeconds += Dt;
			static TSet<FString> WaterLogged;
			if (!WaterLogged.Contains(Id) && WaterLogged.Num() < 12)
			{
				WaterLogged.Add(Id);
				float NearIsle = 1.0e9f;
				TArray<FVector> Isles;
				AFPPark::NestCentres(this, Isles);
				for (const FVector& C : Isles)
				{
					NearIsle = FMath::Min(NearIsle, FVector::Dist2D(C, A->GetActorLocation()));
				}
				const IFPScareable* Sc = Cast<IFPScareable>(A);
				FHitResult H;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(FPFootLogW), false, A);
				const FVector P = A->GetActorLocation();
				const bool bHit = GetWorld()->LineTraceSingleByChannel(H, P, P - FVector(0, 0, 200.0f), ECC_WorldStatic, Q);
				UE_LOG(LogFP, Log, TEXT("[FP] FootLog water %s at %s isle=%.0f panic=%d vel=%.0f under=%s z=%.1f"), *Id, *P.ToCompactString(), NearIsle,
					Sc && Sc->FP_IsPanicking() ? 1 : 0, A->GetVelocity().Size2D(), bHit ? *GetNameSafe(H.GetComponent()) : TEXT("none"), bHit ? H.ImpactPoint.Z : -999.0f);
			}
		}
		// Bird feet: the generated foot parts.
		bool bBirdFeet = false;
		TInlineComponentArray<UStaticMeshComponent*> Parts(A);
		for (UStaticMeshComponent* P : Parts)
		{
			const FString N = P->GetName();
			if (N.StartsWith(TEXT("BirdFoot")) && P->IsVisible())
			{
				bBirdFeet = true;
				// Swimming birds fold their feet under them (they move with the body by design): only land steps count.
				if (AFPPark::IsWater(this, A->GetActorLocation()))
				{
					Feet.Remove(Id + TEXT(".") + N);
					continue;
				}
				TrackFoot(Id + TEXT(".") + N, Class, P->GetComponentLocation(), Dt, true, A);
			}
		}
		if (bBirdFeet)
		{
			continue;
		}
		// Visitor feet: the foot bones of the driving skeletal mesh.
		TInlineComponentArray<USkeletalMeshComponent*> Meshes(A);
		for (USkeletalMeshComponent* M : Meshes)
		{
			if (!M->GetAnimInstance() || !M->GetSkeletalMeshAsset())
			{
				continue;
			}
			if (LeftBone.IsNone())
			{
				const FReferenceSkeleton& Ref = M->GetSkeletalMeshAsset()->GetRefSkeleton();
				// Prefer the ankle (foot_l / foot_r): the bone the foot lock pins; toe leaf bones roll with the step.
				if (Ref.FindBoneIndex(TEXT("foot_l")) != INDEX_NONE && Ref.FindBoneIndex(TEXT("foot_r")) != INDEX_NONE)
				{
					LeftBone = TEXT("foot_l");
					RightBone = TEXT("foot_r");
				}
				for (int32 B = 0; B < Ref.GetNum() && LeftBone.IsNone(); ++B)
				{
					const FString BN = Ref.GetBoneName(B).ToString().ToLower();
					if (BN.Contains(TEXT("ball")) || BN.Contains(TEXT("toe")))
					{
						if (BN.EndsWith(TEXT("_l")) || BN.Contains(TEXT("left"))) { LeftBone = Ref.GetBoneName(B); }
						if (BN.EndsWith(TEXT("_r")) || BN.Contains(TEXT("right"))) { RightBone = Ref.GetBoneName(B); }
					}
				}
				UE_LOG(LogFP, Log, TEXT("[FP] FootLog bones: %s / %s"), *LeftBone.ToString(), *RightBone.ToString());
			}
			if (!LeftBone.IsNone())
			{
				TrackFoot(Id + TEXT(".L"), Class, M->GetSocketLocation(LeftBone), Dt, false, A);
			}
			if (!RightBone.IsNone())
			{
				TrackFoot(Id + TEXT(".R"), Class, M->GetSocketLocation(RightBone), Dt, false, A);
			}
			break;
		}
	}
}

void UFPFootLogSubsystem::Report()
{
	if (bReported)
	{
		return;
	}
	bReported = true;
	for (TPair<FString, FStats>& P : Stats)
	{
		TArray<float>& D = P.Value.Drifts;
		D.Sort();
		const float Mean = D.Num() > 0 ? [&D]() { float S = 0.0f; for (float V : D) { S += V; } return S / D.Num(); }() : 0.0f;
		const float P90 = D.Num() > 0 ? D[FMath::Min(D.Num() - 1, FMath::FloorToInt(D.Num() * 0.9f))] : 0.0f;
		const float Max = D.Num() > 0 ? D.Last() : 0.0f;
		UE_LOG(LogFP, Log, TEXT("[FP] FootLog %-10s bodies=%d steps=%d step slide mean=%.1f p90=%.1f max=%.1f cm | standing drift %.1f cm/s | float mean=%.1f max=%.1f cm | over water %.1f s"),
			*P.Key, P.Value.Bodies, D.Num(), Mean, P90, Max, P.Value.IdleTime > 0.0f ? P.Value.IdleDrift / P.Value.IdleTime : 0.0f,
			P.Value.FloatN > 0 ? P.Value.FloatSum / P.Value.FloatN : 0.0f, P.Value.FloatMax, P.Value.WaterSeconds);
	}
}

void UFPFootLogSubsystem::Deinitialize()
{
	if (bActive)
	{
		Report();
	}
	Super::Deinitialize();
}
