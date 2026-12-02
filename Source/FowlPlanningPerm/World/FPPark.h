// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPPark.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;

/**
 * The council park, built from DT_FP_Placements (P40: Tools/layout.py writes the CSV): lawn, pond water, the three
 * nest islands (spawned as AFPNest), props, soft dressing, practical lights and name boards. Also answers "is this
 * point water?" for the goose's swim and the swan.
 */
UCLASS()
class FOWLPLANNINGPERM_API AFPPark : public AActor
{
	GENERATED_BODY()

public:
	AFPPark();

	static bool IsWater(const UObject* WorldContext, const FVector& Point);
	/** Nest island centres (index order) for the camera and the bot. */
	static void NestCentres(const UObject* WorldContext, TArray<FVector>& Out);

	int32 GetBuilt() const { return Built; }

	/** 2.5.18 look: a soft sun disc (degrees) for soft shadow edges, screen-space contact shadows, lit practicals. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float SunSourceAngle = 2.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ContactShadowLength = 0.05f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float LampIntensityScale = 3.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") bool bLampShadows = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float AOIntensity = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float AORadius = 90.0f;
	/** Gate board names: drop from the layout height to the board centre, and distance out from the board core (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float BoardTextDrop = 30.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float BoardTextOut = 9.6f;
	/** Direction the park is viewed from (the camera sits this way from the action). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ViewerYaw = 225.0f;

protected:
	virtual void BeginPlay() override;

private:
	void MarkFoliage(UPrimitiveComponent* C, const UStaticMesh* Mesh);
	UStaticMeshComponent* AddMesh(const FString& Name, UStaticMesh* Mesh, const FVector& Location, float Yaw, const FVector& Scale, UMaterialInterface* Mat, bool bCollide, bool bSoft);
	void Build();

	TArray<FBox> WaterBoxes;
	int32 Built = 0;
	bool bDone = false;
};
