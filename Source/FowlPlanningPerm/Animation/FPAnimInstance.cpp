// Copyright Fowl Planning Permission. All Rights Reserved.

#include "Animation/FPAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BoneContainer.h"
#include "ReferenceSkeleton.h"
#include "BonePose.h"
#include "Misc/CommandLine.h"
#include "TwoBoneIK.h"
#include "Components/SkeletalMeshComponent.h"

void UFPAnimInstance::PlayAction(UAnimSequence* Clip, bool bLoop, float Rate, bool bUpperBodyOnly)
{
	bActionUpper = bUpperBodyOnly;
	++ActionSerial;
	ActionAnim = Clip;
	bActionLoops = bLoop;
	ActionRate = Rate;
	ActionTarget = Clip ? 1.0f : 0.0f;
}

void UFPAnimInstance::StopAction()
{
	ActionTarget = 0.0f;
}

void UFPAnimInstance::NotifyLanded()
{
	++LandSerial;
}

FAnimInstanceProxy* UFPAnimInstance::CreateAnimInstanceProxy()
{
	return new FFPPirateAnimProxy(this);
}

void UFPAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}

void FFPPirateAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UFPAnimInstance* I = CastChecked<UFPAnimInstance>(InAnimInstance);
	Idle = I->IdleAnim;
	Run = I->RunAnim;
	Walk = I->WalkAnim;
	WalkClipSpeed = FMath::Max(I->WalkClipSpeed, 1.0f);
	MaxWalkPlayRate = I->MaxWalkPlayRate;
	WalkPhaseOffset = I->WalkPhaseOffset;
	JumpStart = I->JumpStartAnim;
	JumpLoop = I->JumpLoopAnim;
	JumpLand = I->JumpLandAnim;
	Action = I->ActionAnim;
	RunClipSpeed = FMath::Max(I->RunClipSpeed, 1.0f);
	MoveThreshold = I->MoveThreshold;
	MinPlayRate = I->MinPlayRate;
	MinWalkPlayRate = I->MinWalkPlayRate;
	MaxPlayRate = FMath::Max(I->MaxPlayRate, MinPlayRate);
	Crossfade = FMath::Max(I->Crossfade, 0.01f);
	GroundSpeed = I->GroundSpeed;
	if (!bPhaseSeeded)
	{
		bPhaseSeeded = true;
		// Hash of the owner's name, not FRand: the film's seeded random draws stay untouched.
		const AActor* Owner = I->GetOwningActor();
		LocoPhase = Owner ? (double)(GetTypeHash(Owner->GetName()) % 1000u) / 1000.0 : 0.0;
	}
	bInAir = I->bInAir;
	ActionTarget = I->ActionTarget;
	ActionBlendSpeed = I->ActionBlendSpeed;
	ActionRate = I->ActionRate;
	bActionLoops = I->bActionLoops;
	bActionUpper = I->bActionUpper;
	UpperBodyRoot = I->UpperBodyRoot;
	ActionSerial = I->ActionSerial;
	LandSerial = I->LandSerial;
	static const bool bNoLock = FParse::Param(FCommandLine::Get(), TEXT("FPNoFootLock"));
	bFootLock = I->bFootLock && !bNoLock;
	LockRelease = I->FootLockRelease;
	LockDt = DeltaSeconds;
	if (const USkeletalMeshComponent* SK = I->GetSkelMeshComponent())
	{
		CompToWorld = SK->GetComponentTransform();
	}
}

void FFPPirateAnimProxy::Update(float DeltaSeconds)
{
	FAnimInstanceProxy::Update(DeltaSeconds);
	auto Advance = [DeltaSeconds](double& T, const UAnimSequence* S, float Rate, bool bLoop)
	{
		if (!S)
		{
			return;
		}
		const double Len = FMath::Max((double)S->GetPlayLength(), (double)KINDA_SMALL_NUMBER);
		T += DeltaSeconds * Rate;
		T = bLoop ? FMath::Fmod(T, Len) : FMath::Min(T, Len - 0.001);
	};
	Advance(IdleTime, Idle, 1.0f, true);
	const float PlayRate = FMath::Clamp(GroundSpeed / RunClipSpeed, MinPlayRate, MaxPlayRate);
	if (Walk && Run)
	{
		// Walk below WalkTop, jog above JogBottom, a phase-synced blend between: one shared cycle phase, each clip
		// sampled at the same fraction of its loop, the cycle rate lerped between the two clips' speed-matched rates.
		const double RunLen = FMath::Max((double)Run->GetPlayLength(), (double)KINDA_SMALL_NUMBER);
		const double WalkLen = FMath::Max((double)Walk->GetPlayLength(), (double)KINDA_SMALL_NUMBER);
		const float WalkTop = WalkClipSpeed * MaxWalkPlayRate;
		const float JogBottom = FMath::Max(RunClipSpeed * MinPlayRate, WalkTop + 1.0f);
		LocoAlpha = FMath::Clamp((GroundSpeed - WalkTop) / (JogBottom - WalkTop), 0.0f, 1.0f);
		const double WalkRate = FMath::Clamp(GroundSpeed / WalkClipSpeed, MinWalkPlayRate, MaxWalkPlayRate) / WalkLen;
		const double JogRate = PlayRate / RunLen;
		LocoPhase = FMath::Fmod(LocoPhase + DeltaSeconds * FMath::Lerp(WalkRate, JogRate, (double)LocoAlpha), 1.0);
		RunTime = LocoPhase * RunLen;
		WalkTime = FMath::Fmod(LocoPhase + WalkPhaseOffset + 1.0, 1.0) * WalkLen;
	}
	else
	{
		Advance(RunTime, Run, PlayRate, true);
	}

	if (bInAir && !bWasInAir)
	{
		AirTime = 0.0;
	}
	bWasInAir = bInAir;
	AirTime += DeltaSeconds;
	if (SeenLandSerial != LandSerial)
	{
		SeenLandSerial = LandSerial;
		LandTime = 0.0;
	}
	LandTime += DeltaSeconds;

	const float FadeRate = 1.0f / Crossfade;
	MoveWeight = FMath::FInterpConstantTo(MoveWeight, GroundSpeed > MoveThreshold ? 1.0f : 0.0f, DeltaSeconds, FadeRate);
	AirWeight = FMath::FInterpConstantTo(AirWeight, bInAir ? 1.0f : 0.0f, DeltaSeconds, FadeRate * 1.5f);

	if (SeenActionSerial != ActionSerial)
	{
		SeenActionSerial = ActionSerial;
		ActionTime = 0.0;
	}
	Advance(ActionTime, Action, ActionRate, bActionLoops);
	ActionWeight = FMath::FInterpConstantTo(ActionWeight, Action ? ActionTarget : 0.0f, DeltaSeconds, ActionBlendSpeed);
}

void FFPPirateAnimProxy::SampleInto(const UAnimSequence* Sequence, double Time, bool bLoop, FPoseContext& Pose) const
{
	FAnimationPoseData PoseData(Pose);
	Sequence->GetAnimationPose(PoseData, FAnimExtractContext(Time, false, FDeltaTimeRecord(), bLoop));
}

bool FFPPirateAnimProxy::Evaluate(FPoseContext& Output)
{
	if (!Idle || !Run)
	{
		return false;
	}
	// Ground: one clip at a time (idle or jog); the crossfade only spans the switch.
	FPoseContext Ground(Output);
	{
		FPoseContext A(Output), B(Output);
		SampleInto(Idle, IdleTime, true, A);
		if (Walk && LocoAlpha < 1.0f - KINDA_SMALL_NUMBER)
		{
			FPoseContext W(Output), J(Output);
			SampleInto(Walk, WalkTime, true, W);
			SampleInto(Run, RunTime, true, J);
			FAnimationPoseData Loco(B);
			FAnimationRuntime::BlendTwoPosesTogether(FAnimationPoseData(W), FAnimationPoseData(J), 1.0f - LocoAlpha, Loco);
		}
		else
		{
			SampleInto(Run, RunTime, true, B);
		}
		FAnimationPoseData Out(Ground);
		FAnimationRuntime::BlendTwoPosesTogether(FAnimationPoseData(A), FAnimationPoseData(B), 1.0f - MoveWeight, Out);
	}
	// Landing: a short Jump_Land over the ground pose.
	if (JumpLand && LandTime < JumpLand->GetPlayLength() * 0.6)
	{
		const float W = 1.0f - FMath::Clamp((float)(LandTime / (JumpLand->GetPlayLength() * 0.6)), 0.0f, 1.0f);
		FPoseContext L(Output);
		SampleInto(JumpLand, LandTime, false, L);
		FPoseContext Mixed(Output);
		FAnimationPoseData Out(Mixed);
		FAnimationRuntime::BlendTwoPosesTogether(FAnimationPoseData(Ground), FAnimationPoseData(L), 1.0f - W * (1.0f - MoveWeight * 0.6f), Out);
		Ground = Mixed;
	}
	FPoseContext Body(Output);
	if (AirWeight > KINDA_SMALL_NUMBER && JumpLoop)
	{
		FPoseContext Air(Output);
		const bool bStarting = JumpStart && AirTime < JumpStart->GetPlayLength();
		if (bStarting)
		{
			SampleInto(JumpStart, AirTime, false, Air);
		}
		else
		{
			SampleInto(JumpLoop, AirTime, true, Air);
		}
		FAnimationPoseData Out(Body);
		FAnimationRuntime::BlendTwoPosesTogether(FAnimationPoseData(Ground), FAnimationPoseData(Air), 1.0f - AirWeight, Out);
	}
	else
	{
		Body = Ground;
	}
	// A full-body action only owns the legs while standing still; on the move it drops to the upper body so the legs
	// keep walking (a frozen action pose dragged at 340 cm/s was the worst foot slide).
	const bool bUpperNow = bActionUpper || MoveWeight > 0.3f;
	if (Action && ActionWeight > KINDA_SMALL_NUMBER && bUpperNow)
	{
		// Upper body from the action, legs and pelvis from locomotion: no foot sliding while picking on the run.
		FPoseContext ActionPose(Output);
		SampleInto(Action, ActionTime, bActionLoops, ActionPose);
		const FBoneContainer& BC = Output.Pose.GetBoneContainer();
		if (UpperWeights.Num() != Output.Pose.GetNumBones() || WeightsSerial != BC.GetSerialNumber())
		{
			WeightsSerial = BC.GetSerialNumber();
			const FReferenceSkeleton& Ref = BC.GetReferenceSkeleton();
			UpperWeights.SetNumZeroed(Output.Pose.GetNumBones());
			for (FCompactPoseBoneIndex Idx : Output.Pose.ForEachBoneIndex())
			{
				const int32 Self = BC.MakeMeshPoseIndex(Idx).GetInt();
				int32 MeshIdx = Self;
				float W = 0.0f;
				while (MeshIdx != INDEX_NONE)
				{
					if (Ref.GetBoneName(MeshIdx) == UpperBodyRoot)
					{
						W = MeshIdx == Self ? 0.5f : 1.0f;
						break;
					}
					MeshIdx = Ref.GetParentIndex(MeshIdx);
				}
				UpperWeights[Idx.GetInt()] = W;
			}
		}
		Output = Body;
		for (FCompactPoseBoneIndex Idx : Output.Pose.ForEachBoneIndex())
		{
			const float W = UpperWeights[Idx.GetInt()] * ActionWeight;
			if (W > 0.0f)
			{
				Output.Pose[Idx].BlendWith(ActionPose.Pose[Idx], W);
			}
		}
	}
	else if (Action && ActionWeight > KINDA_SMALL_NUMBER)
	{
		FPoseContext ActionPose(Output);
		SampleInto(Action, ActionTime, bActionLoops, ActionPose);
		FAnimationPoseData Out(Output);
		FAnimationRuntime::BlendTwoPosesTogether(FAnimationPoseData(Body), FAnimationPoseData(ActionPose), 1.0f - ActionWeight, Out);
	}
	else
	{
		Output = Body;
	}
	// D83: native Rocketbox clips carry their walk travel on the root (Bip01): keep it in place (the capsule moves the
	// character) but keep its height, so the hips still bob and crouch (PlazaDuty recipe).
	if (Output.Pose.GetNumBones() > 0)
	{
		const FCompactPoseBoneIndex RootIdx(0);
		const FBoneContainer& BC = Output.Pose.GetBoneContainer();
		if (BC.GetReferenceSkeleton().GetBoneName(BC.MakeMeshPoseIndex(RootIdx).GetInt()) == FName(TEXT("Bip01")))
		{
			FTransform& Root = Output.Pose[RootIdx];
			const FVector Ref = Output.Pose.GetRefPose(RootIdx).GetTranslation();
			Root.SetTranslation(FVector(Ref.X, Ref.Y, Root.GetTranslation().Z));
		}
	}
	if (bFootLock && AirWeight < 0.5f)
	{
		ApplyFootLock(Output);
	}
	return true;
}

void FFPPirateAnimProxy::ApplyFootLock(FPoseContext& Output)
{
	const FBoneContainer& BC = Output.Pose.GetBoneContainer();
	if (LockSerial != BC.GetSerialNumber())
	{
		LockSerial = BC.GetSerialNumber();
		static const FName UALNames[2][3] = { { TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l") }, { TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r") } };
		// D83: Rocketbox (Bip01) leg chain.
		static const FName RBNames[2][3] = { { TEXT("Bip01-L-Thigh"), TEXT("Bip01-L-Calf"), TEXT("Bip01-L-Foot") }, { TEXT("Bip01-R-Thigh"), TEXT("Bip01-R-Calf"), TEXT("Bip01-R-Foot") } };
		// D84: Quaternius Ultimate Modular (CharacterArmature) leg chain; the importer may keep or replace the '.'.
		static const FName QMNames[2][3] = { { TEXT("UpperLeg.L"), TEXT("LowerLeg.L"), TEXT("Foot.L") }, { TEXT("UpperLeg.R"), TEXT("LowerLeg.R"), TEXT("Foot.R") } };
		static const FName QMNames2[2][3] = { { TEXT("UpperLeg_L"), TEXT("LowerLeg_L"), TEXT("Foot_L") }, { TEXT("UpperLeg_R"), TEXT("LowerLeg_R"), TEXT("Foot_R") } };
		const auto& Names = BC.GetPoseBoneIndexForBoneName(UALNames[0][2]) != INDEX_NONE ? UALNames
			: BC.GetPoseBoneIndexForBoneName(QMNames[0][2]) != INDEX_NONE ? QMNames
			: BC.GetPoseBoneIndexForBoneName(QMNames2[0][2]) != INDEX_NONE ? QMNames2 : RBNames;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			for (int32 B = 0; B < 3; ++B)
			{
				const int32 MeshIdx = BC.GetPoseBoneIndexForBoneName(Names[Side][B]);
				LegBones[Side][B] = MeshIdx != INDEX_NONE ? BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIdx)) : FCompactPoseBoneIndex(INDEX_NONE);
			}
		}
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (int32 B = 0; B < 3; ++B)
		{
			if (!LegBones[Side][B].IsValid())
			{
				return;
			}
		}
	}
	const float Dt = FMath::Max(LockDt, 0.001f);
	FCSPose<FCompactPose> CS;
	CS.InitPose(Output.Pose);
	bool bChanged = false;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FFootLock& L = Locks[Side];
		FTransform Thigh = CS.GetComponentSpaceTransform(LegBones[Side][0]);
		FTransform Calf = CS.GetComponentSpaceTransform(LegBones[Side][1]);
		FTransform Foot = CS.GetComponentSpaceTransform(LegBones[Side][2]);
		const FVector AnimW = CompToWorld.TransformPosition(Foot.GetLocation());
		// Touch-down: the foot is within 2.5 cm of its own recent lowest height (in mesh space, so slopes and decks work).
		L.MinZ = FMath::Min(L.MinZ + 25.0f * Dt, (float)Foot.GetLocation().Z);
		const bool bDown = Foot.GetLocation().Z <= L.MinZ + 2.5f;
		if (bDown && !L.bLocked && L.Release >= 1.0f)
		{
			L.bLocked = true;
			L.LockW = AnimW;
		}
		if (L.bLocked && (!bDown || FVector::Dist2D(AnimW, L.LockW) > LockRelease))
		{
			// Let go and ease back to the clip over 0.12 s (no snap).
			L.bLocked = false;
			L.Release = 0.0f;
			L.RelFrom = L.LockW;
		}
		FVector TargetW = AnimW;
		if (L.bLocked)
		{
			TargetW = FVector(L.LockW.X, L.LockW.Y, AnimW.Z);
		}
		else if (L.Release < 1.0f)
		{
			L.Release = FMath::Min(1.0f, L.Release + Dt / 0.12f);
			const float A = FMath::SmoothStep(0.0f, 1.0f, L.Release);
			TargetW = FMath::Lerp(FVector(L.RelFrom.X, L.RelFrom.Y, AnimW.Z), AnimW, A);
		}
		if (FVector::DistSquared(TargetW, AnimW) < 0.01f)
		{
			continue;
		}
		const FVector Effector = CompToWorld.InverseTransformPosition(TargetW);
		// Keep the knee bending the way the clip bends it: push the pole out from the hip-foot line through the knee.
		const FVector Mid = (Thigh.GetLocation() + Foot.GetLocation()) * 0.5f;
		const FVector Pole = Calf.GetLocation() + (Calf.GetLocation() - Mid).GetSafeNormal() * 30.0f;
		AnimationCore::SolveTwoBoneIK(Thigh, Calf, Foot, Pole, Effector, false, 1.0, 1.0);
		TArray<FBoneTransform> Out;
		Out.Add(FBoneTransform(LegBones[Side][0], Thigh));
		Out.Add(FBoneTransform(LegBones[Side][1], Calf));
		Out.Add(FBoneTransform(LegBones[Side][2], Foot));
		CS.SafeSetCSBoneTransforms(Out);
		bChanged = true;
	}
	if (bChanged)
	{
		FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
	}
}
