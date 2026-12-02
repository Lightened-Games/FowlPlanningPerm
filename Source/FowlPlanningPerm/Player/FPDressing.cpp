// Copyright Fowl Planning Permission. All Rights Reserved.

#include "Player/FPDressing.h"
#include "Feedback/FPFeedback.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Animation/FPAnimInstance.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "FowlPlanningPerm.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"

namespace
{
	const TCHAR* UALRoot = TEXT("/Game/FP/Characters/UAL/UAL1_Standard/SkeletalMeshes/");

	template <typename T>
	T* LoadPath(const FString& Path)
	{
		return Path.IsEmpty() ? nullptr : Cast<T>(FSoftObjectPath(Path).TryLoad());
	}
}

namespace FPDressing
{
	const TCHAR* RBRoot = TEXT("/Game/FP/Characters/Rocketbox/");

	/** A Rocketbox mocap clip (D83) by its RB_ name. */
	UAnimSequence* RBClip(const TCHAR* Name)
	{
		return LoadPath<UAnimSequence>(FString::Printf(TEXT("%sAnims/%s.%s"), RBRoot, Name, Name));
	}

	UAnimSequence* Clip(FName Name)
	{
		// D83: visitors are Rocketbox avatars; the gameplay code still asks by the old UAL clip names, mapped here to the
		// closest native Rocketbox mocap (same Bip01 skeleton as the avatars, no retarget).
		static const TMap<FName, const TCHAR*> ToRB = {
			{ TEXT("Idle_Loop"), TEXT("RB_Idle") }, { TEXT("Walk_Loop"), TEXT("RB_Walk") }, { TEXT("Jog_Fwd_Loop"), TEXT("RB_Run") },
			{ TEXT("Hit_Head"), TEXT("RB_ScratchHead") }, { TEXT("Idle_Talking_Loop"), TEXT("RB_Talk") }, { TEXT("Push_Loop"), TEXT("RB_Work") },
			{ TEXT("Idle_Torch_Loop"), TEXT("RB_Documents") }, { TEXT("Fixing_Kneeling"), TEXT("RB_CrouchWork") } };
		if (const TCHAR* const* RB = ToRB.Find(Name))
		{
			if (UAnimSequence* A = RBClip(*RB))
			{
				return A;
			}
		}
		const FString S = Name.ToString();
		return LoadPath<UAnimSequence>(FString::Printf(TEXT("%sUAL1_Standard%s.UAL1_Standard%s"), UALRoot, *S, *S));
	}

	bool DressRocketbox(ACharacter* Character, bool bInfluencer, int32 LookIndex)
	{
		static const TCHAR* Surveyors[] = { TEXT("SK_RB_Surveyor1"), TEXT("SK_RB_Surveyor2"), TEXT("SK_RB_Surveyor3"), TEXT("SK_RB_Surveyor4") };
		static const TCHAR* Influencers[] = { TEXT("SK_RB_Influencer1"), TEXT("SK_RB_Influencer2"), TEXT("SK_RB_Influencer3") };
		const TCHAR* Name = bInfluencer ? Influencers[LookIndex % UE_ARRAY_COUNT(Influencers)] : Surveyors[LookIndex % UE_ARRAY_COUNT(Surveyors)];
		USkeletalMesh* SK = LoadPath<USkeletalMesh>(FString::Printf(TEXT("%s%s.%s"), RBRoot, Name, Name));
		UAnimSequence* Idle = RBClip(TEXT("RB_Idle"));
		UAnimSequence* Walk = RBClip(TEXT("RB_Walk"));
		UAnimSequence* Run = RBClip(TEXT("RB_Run"));
		if (!SK || !Idle || !Walk || !Run)
		{
			return false;
		}
		USkeletalMeshComponent* Body = Character->GetMesh();
		Body->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));   // Rocketbox faces +Y
		Body->SetSkeletalMesh(SK);
		Body->SetAnimInstanceClass(UFPAnimInstance::StaticClass());
		if (UFPAnimInstance* A = Cast<UFPAnimInstance>(Body->GetAnimInstance()))
		{
			A->IdleAnim = Idle;
			A->WalkAnim = Walk;
			A->RunAnim = Run;
			// Measured root travel (Tools/Editor/rb_stages.py stage_rbprobe): walk 101, run 288 cm/s.
			A->WalkClipSpeed = 101.0f;
			A->RunClipSpeed = 288.0f;
			A->UpperBodyRoot = TEXT("Bip01-Spine1");
		}
		Body->SetCastShadow(true);
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Body->SetReceivesDecals(false);
		Body->SetBoundsScale(1.5f);
		return true;
	}

	/** D84: mesh yaw and scale of the Quaternius import (QA override: -FPQMYaw= / -FPQMScale=). */
	static float QMParam(const TCHAR* Key, float Default)
	{
		float V = Default;
		FParse::Value(FCommandLine::Get(), Key, V);
		return V;
	}
	static const float QMYaw = QMParam(TEXT("FPQMYaw="), -90.0f);
	static const float QMScale = QMParam(TEXT("FPQMScale="), 1.0f);
	static const float QMPitch = QMParam(TEXT("FPQMPitch="), 0.0f);
	static const float QMRoll = QMParam(TEXT("FPQMRoll="), 0.0f);

	/** D84: Quaternius Ultimate Modular humans (CC0, official FBX; Tools/Editor/qm_stages.py). Short name, female (slower clips). */
	struct FQMAvatar { const TCHAR* Folder; bool bFemale; };
	static const FQMAvatar QMSurveyors[] = { { TEXT("WorkerM"), false }, { TEXT("WorkerF"), true } };
	static const FQMAvatar QMInfluencers[] = { { TEXT("HoodieM"), false }, { TEXT("PunkF"), true }, { TEXT("CasualM"), false }, { TEXT("CasualF"), true } };
	const TCHAR* QMRoot = TEXT("/Game/FP/Characters/QMF/");
	const FName QMTagPrefix = TEXT("FPQM");

	UAnimSequence* QMClip(const FString& Folder, const TCHAR* Name)
	{
		const FString Asset = FString::Printf(TEXT("SK_QM_%sCharacterArmature_%s"), *Folder, Name);
		return LoadPath<UAnimSequence>(FString::Printf(TEXT("%s%s/%s.%s"), QMRoot, *Folder, *Asset, *Asset));
	}

	bool DressQuaternius(ACharacter* Character, bool bInfluencer, int32 LookIndex)
	{
		const FQMAvatar& Av = bInfluencer ? QMInfluencers[LookIndex % UE_ARRAY_COUNT(QMInfluencers)] : QMSurveyors[LookIndex % UE_ARRAY_COUNT(QMSurveyors)];
		USkeletalMesh* SK = LoadPath<USkeletalMesh>(FString::Printf(TEXT("%s%s/SK_QM_%s.SK_QM_%s"), QMRoot, Av.Folder, Av.Folder, Av.Folder));
		const FString Folder = Av.Folder;
		UAnimSequence* Idle = QMClip(Folder, TEXT("Idle"));
		UAnimSequence* Walk = QMClip(Folder, TEXT("Walk"));
		UAnimSequence* Run = QMClip(Folder, TEXT("Run"));
		if (!SK || !Idle || !Walk || !Run)
		{
			UE_LOG(LogFP, Warning, TEXT("[FP] Dressing: Quaternius %s not imported"), Av.Folder);
			return false;
		}
		USkeletalMeshComponent* Body = Character->GetMesh();
		Body->SetRelativeRotation(FRotator(QMPitch, QMYaw, QMRoll));
		Body->SetRelativeScale3D(FVector(QMScale));
		Body->SetSkeletalMesh(SK);
		Body->SetAnimInstanceClass(UFPAnimInstance::StaticClass());
		if (UFPAnimInstance* A = Cast<UFPAnimInstance>(Body->GetAnimInstance()))
		{
			A->IdleAnim = Idle;
			A->WalkAnim = Walk;
			A->RunAnim = Run;
			// Measured foot-stance speed (numpy FK on the same clips; asset-library/Models/Quaternius/UltimateModular/SOURCE.txt).
			A->WalkClipSpeed = Av.bFemale ? 105.0f : 130.0f;
			A->RunClipSpeed = Av.bFemale ? 240.0f : 290.0f;
			A->UpperBodyRoot = TEXT("Torso");
		}
		Character->Tags.Add(FName(*FString::Printf(TEXT("%s:%s"), *QMTagPrefix.ToString(), Av.Folder)));
		Body->SetCastShadow(true);
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Body->SetReceivesDecals(false);
		Body->SetBoundsScale(1.5f);
		return true;
	}

	UAnimSequence* ClipFor(const ACharacter* Character, FName Name)
	{
		// The gameplay code asks by the old UAL clip names; Quaternius visitors map them to their own 24-clip set.
		static const TMap<FName, const TCHAR*> ToQM = {
			{ TEXT("Idle_Loop"), TEXT("Idle") }, { TEXT("Walk_Loop"), TEXT("Walk") }, { TEXT("Jog_Fwd_Loop"), TEXT("Run") },
			{ TEXT("Hit_Head"), TEXT("HitRecieve") }, { TEXT("Idle_Talking_Loop"), TEXT("Wave") }, { TEXT("Push_Loop"), TEXT("Interact") },
			{ TEXT("Idle_Torch_Loop"), TEXT("Idle_Neutral") }, { TEXT("Fixing_Kneeling"), TEXT("Interact") } };
		if (Character)
		{
			const FString Prefix = QMTagPrefix.ToString() + TEXT(":");
			for (const FName& T : Character->Tags)
			{
				const FString S = T.ToString();
				if (S.StartsWith(Prefix))
				{
					const TCHAR* const* Q = ToQM.Find(Name);
					return Q ? QMClip(S.RightChop(Prefix.Len()), *Q) : nullptr;
				}
			}
		}
		return Clip(Name);
	}

	bool SetupDriver(ACharacter* Character, float MeshYaw)
	{
		USkeletalMeshComponent* Body = Character->GetMesh();
		USkeletalMesh* SK = LoadPath<USkeletalMesh>(FString::Printf(TEXT("%sUAL1_Standard.UAL1_Standard"), UALRoot));
		if (!SK)
		{
			UE_LOG(LogFP, Verbose, TEXT("[FP] Dressing: UAL rig not imported yet (greybox)"));
			return false;
		}
		Body->SetRelativeRotation(FRotator(0.0f, MeshYaw, 0.0f));
		Body->SetSkeletalMesh(SK);
		Body->SetAnimInstanceClass(UFPAnimInstance::StaticClass());
		if (UFPAnimInstance* A = Cast<UFPAnimInstance>(Body->GetAnimInstance()))
		{
			A->IdleAnim = Clip(TEXT("Idle_Loop"));
			A->RunAnim = Clip(TEXT("Jog_Fwd_Loop"));
			A->WalkAnim = Clip(TEXT("Walk_Loop"));
			A->JumpStartAnim = Clip(TEXT("Jump_Start"));
			A->JumpLoopAnim = Clip(TEXT("Jump_Loop"));
			A->JumpLandAnim = Clip(TEXT("Jump_Land"));
		}
		if (UMaterialInterface* Invisible = LoadPath<UMaterialInterface>(TEXT("/Game/FP/Materials/MI_FP_Invisible.MI_FP_Invisible")))
		{
			for (int32 S = 0; S < Body->GetNumMaterials(); ++S)
			{
				Body->SetMaterial(S, Invisible);
			}
		}
		Body->SetCastShadow(false);
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Body->SetReceivesDecals(false);
		return true;
	}

	USkeletalMeshComponent* AddPart(ACharacter* Character, const TCHAR* MeshPath, const TArray<FString>& Materials)
	{
		USkeletalMesh* Mesh = LoadPath<USkeletalMesh>(MeshPath);
		if (!Mesh)
		{
			UE_LOG(LogFP, Warning, TEXT("[FP] Dressing: missing part %s"), MeshPath);
			return nullptr;
		}
		USkeletalMeshComponent* Body = Character->GetMesh();
		USkeletalMeshComponent* C = NewObject<USkeletalMeshComponent>(Character);
		C->SetSkeletalMesh(Mesh);
		for (int32 S = 0; S < Materials.Num(); ++S)
		{
			if (UMaterialInterface* M = LoadPath<UMaterialInterface>(Materials[S]))
			{
				C->SetMaterial(S, M);
			}
		}
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(true);
		C->bCastDynamicShadow = true;
		C->SetReceivesDecals(false);
		C->SetupAttachment(Body);
		C->RegisterComponent();
		C->SetLeaderPoseComponent(Body);
		Character->AddInstanceComponent(C);
		return C;
	}

	// Parts and looks are filled in by the World phase (FPDressingLooks.inl) once the CC0 outfits are imported.
#include "Player/FPDressingLooks.inl"
}
