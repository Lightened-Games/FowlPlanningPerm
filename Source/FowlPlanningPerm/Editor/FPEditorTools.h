// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "FPEditorTools.generated.h"

class UNiagaraSystem;
class UMaterialInterface;

/** Editor-only helpers for the content scripts (P24): Python can't reach Niagara renderers or build brushes. */
UCLASS()
class FOWLPLANNINGPERM_API UFPEditorTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Point every renderer of the system at Material. bSpritesOnly disables non-sprite renderers. Returns renderers changed. */
	UFUNCTION(BlueprintCallable, Category = "RipeRun|Editor")
	static int32 SetNiagaraRendererMaterial(UNiagaraSystem* System, UMaterialInterface* Material, bool bSpritesOnly);

	/** Spawn a BlockingVolume with a real cube brush. Editor only. */
	UFUNCTION(BlueprintCallable, Category = "RipeRun|Editor", meta = (WorldContext = "WorldContextObject"))
	static AActor* SpawnBlockingVolume(UObject* WorldContextObject, FVector Location, FVector HalfExtent, FString Label);

	/** Bone names of a skeletal mesh (to pick attachment sockets). */
	UFUNCTION(BlueprintCallable, Category = "RipeRun|Editor")
	static TArray<FString> ListBones(class USkeletalMesh* Mesh);
};
