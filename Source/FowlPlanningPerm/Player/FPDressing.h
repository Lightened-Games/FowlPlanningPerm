// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Data/FPTypes.h"

class ACharacter;
class UAnimSequence;

/**
 * Character dressing shared by the park visitors (CC0 Quaternius, PlazaDuty recipe): a hidden UAL driver
 * rig plays the native clips through UFPAnimInstance, and skinned outfit/head parts follow it on the leader pose.
 * Missing assets are skipped (greybox builds run with the capsule only).
 */
namespace FPDressing
{
	/** Loads the UAL driver mesh + locomotion clips onto the character's mesh. Returns false if the rig is not imported. */
	FOWLPLANNINGPERM_API bool SetupDriver(ACharacter* Character, float MeshYaw = -90.0f);
	/** Adds one follower part (skinned mesh path) with optional per-slot materials (empty string = keep). */
	FOWLPLANNINGPERM_API class USkeletalMeshComponent* AddPart(ACharacter* Character, const TCHAR* MeshPath, const TArray<FString>& Materials = {});
	/** Surveyors (hi-vis, hard hat) and influencers (bright outfit, ring-light stick); Look varies body, skin, hair. */
	FOWLPLANNINGPERM_API void DressVisitor(ACharacter* Character, EFPVisitorKind Kind, int32 Look);
	/** A UAL clip by name (Idle_Loop, Jog_Fwd_Loop, ...), loaded. */
	FOWLPLANNINGPERM_API UAnimSequence* Clip(FName Name);
	/** The clip for this character's rig (Quaternius visitors map the UAL names to their own set; D84). */
	FOWLPLANNINGPERM_API UAnimSequence* ClipFor(const ACharacter* Character, FName Name);
}
