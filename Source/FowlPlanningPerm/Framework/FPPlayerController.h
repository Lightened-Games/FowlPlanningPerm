// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "FPPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class UUserWidget;
struct FInputActionValue;

/**
 * Runtime Enhanced Input (no template Input assets) routed to the pawn's IFPPlayerInput; creates the HUD on possess.
 * In play the mouse cursor is visible and deprojected onto the lawn as the placement cursor.
 */
UCLASS()
class FOWLPLANNINGPERM_API AFPPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AFPPlayerController();

	UPROPERTY(EditAnywhere, Category = "HUD") TSubclassOf<UUserWidget> HUDClass;

	virtual void PlayerTick(float DeltaTime) override;

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void OnPossess(APawn* InPawn) override;

private:
	void CreateHUD();
	bool IsBotDriving() const;
	class IFPPlayerInput* Avatar() const;

	void OnMove(const FInputActionValue& Value);
	void OnMoveStop(const FInputActionValue& Value);
	void OnHonk(const FInputActionValue& Value);
	void OnPlace(const FInputActionValue& Value);
	void OnTearUp(const FInputActionValue& Value);
	void OnPick1(const FInputActionValue& Value);
	void OnPick2(const FInputActionValue& Value);
	void OnPick3(const FInputActionValue& Value);
	void OnWheel(const FInputActionValue& Value);
	void OnRestart(const FInputActionValue& Value);
	void OnMenu(const FInputActionValue& Value);

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> Mapping;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> HonkAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> PlaceAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TearAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Pick1Action;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Pick2Action;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Pick3Action;
	UPROPERTY(Transient) TObjectPtr<UInputAction> WheelAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> RestartAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MenuAction;
	UPROPERTY(Transient) TObjectPtr<UUserWidget> HUDWidget;
	bool bPlayCursor = false;
};
