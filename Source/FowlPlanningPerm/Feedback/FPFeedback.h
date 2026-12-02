// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "FPFeedback.generated.h"

class USoundBase;
class UNiagaraSystem;
class UAudioComponent;
class UStaticMesh;
class UMaterialInterface;

/** Name-based lookups of feedback and art assets under the config roots (S_FP_*, NS_FP_*, SM_FP_*, MI_FP_*). */
namespace FPFeedback
{
	FOWLPLANNINGPERM_API USoundBase* FindSound(const UObject* Ctx, FName Cue);
	FOWLPLANNINGPERM_API UNiagaraSystem* FindVfx(const UObject* Ctx, FName Name);
	FOWLPLANNINGPERM_API UStaticMesh* FindMesh(const UObject* Ctx, FName Name);
	FOWLPLANNINGPERM_API UMaterialInterface* FindMaterial(const UObject* Ctx, FName Name);
	FOWLPLANNINGPERM_API void Sound(const UObject* Ctx, FName Cue, const FVector& Location, float Volume = 1.0f, float Pitch = 1.0f);
	FOWLPLANNINGPERM_API void Sound2D(const UObject* Ctx, FName Cue, float Volume = 1.0f, float Pitch = 1.0f);
	FOWLPLANNINGPERM_API void Vfx(const UObject* Ctx, FName Name, const FVector& Location, const FRotator& Rotation = FRotator::ZeroRotator, float Scale = 1.0f);
	FOWLPLANNINGPERM_API UAudioComponent* Loop2D(const UObject* Ctx, FName Cue, float Volume = 1.0f);
}

/** Heavy shake: a sea fall, a gull strike, a barricade smash. */
UCLASS()
class FOWLPLANNINGPERM_API UFPImpactShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UFPImpactShake(const FObjectInitializer& ObjectInitializer);
};

/** Micro shake: landings, picks, eats. */
UCLASS()
class FOWLPLANNINGPERM_API UFPMicroShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UFPMicroShake(const FObjectInitializer& ObjectInitializer);
};
