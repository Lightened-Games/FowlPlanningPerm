// Copyright Fowl Planning Permission. All Rights Reserved.

#include "Framework/FPPlayerController.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"
#include "Framework/FPAutoplayComponent.h"
#include "Interfaces/FPInterfaces.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/GameModeBase.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "FactoryKit/FactoryFlowSubsystem.h"
#include "UI/FPHUDWidget.h"

AFPPlayerController::AFPPlayerController()
{
	bShowMouseCursor = false;
	HUDClass = UFPHUDWidget::StaticClass();
	DefaultMouseCursor = EMouseCursor::Crosshairs;
}

void AFPPlayerController::BeginPlay()
{
	Super::BeginPlay();
	SetInputMode(FInputModeGameOnly());
	CreateHUD();
}

void AFPPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* A = NewObject<UInputAction>(this, Name);
		A->ValueType = Type;
		return A;
	};
	MoveAction = MakeAction(TEXT("IA_Waddle"), EInputActionValueType::Axis2D);
	HonkAction = MakeAction(TEXT("IA_Honk"), EInputActionValueType::Boolean);
	PlaceAction = MakeAction(TEXT("IA_Place"), EInputActionValueType::Boolean);
	TearAction = MakeAction(TEXT("IA_TearUp"), EInputActionValueType::Boolean);
	Pick1Action = MakeAction(TEXT("IA_PickScreen"), EInputActionValueType::Boolean);
	Pick2Action = MakeAction(TEXT("IA_PickSign"), EInputActionValueType::Boolean);
	Pick3Action = MakeAction(TEXT("IA_PickSprinkler"), EInputActionValueType::Boolean);
	WheelAction = MakeAction(TEXT("IA_Wheel"), EInputActionValueType::Axis1D);
	RestartAction = MakeAction(TEXT("IA_Restart"), EInputActionValueType::Boolean);
	MenuAction = MakeAction(TEXT("IA_Menu"), EInputActionValueType::Boolean);

	Mapping = NewObject<UInputMappingContext>(this, TEXT("IMC_FowlPlanningPerm"));
	auto MapMove = [this](const FKey& Key, bool bSwizzle, bool bNegate)
	{
		FEnhancedActionKeyMapping& M = Mapping->MapKey(MoveAction, Key);
		if (bSwizzle)
		{
			M.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));
		}
		if (bNegate)
		{
			M.Modifiers.Add(NewObject<UInputModifierNegate>(this));
		}
	};
	MapMove(EKeys::W, true, false);
	MapMove(EKeys::S, true, true);
	MapMove(EKeys::D, false, false);
	MapMove(EKeys::A, false, true);
	MapMove(EKeys::Up, true, false);
	MapMove(EKeys::Down, true, true);
	MapMove(EKeys::Right, false, false);
	MapMove(EKeys::Left, false, true);
	Mapping->MapKey(HonkAction, EKeys::SpaceBar);
	Mapping->MapKey(PlaceAction, EKeys::LeftMouseButton);
	Mapping->MapKey(TearAction, EKeys::RightMouseButton);
	Mapping->MapKey(Pick1Action, EKeys::One);
	Mapping->MapKey(Pick2Action, EKeys::Two);
	Mapping->MapKey(Pick3Action, EKeys::Three);
	Mapping->MapKey(WheelAction, EKeys::MouseWheelAxis);
	Mapping->MapKey(RestartAction, EKeys::R);
	Mapping->MapKey(MenuAction, EKeys::Escape);

	if (UEnhancedInputComponent* EI = Cast<UEnhancedInputComponent>(InputComponent))
	{
		EI->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AFPPlayerController::OnMove);
		EI->BindAction(MoveAction, ETriggerEvent::Completed, this, &AFPPlayerController::OnMoveStop);
		EI->BindAction(HonkAction, ETriggerEvent::Started, this, &AFPPlayerController::OnHonk);
		EI->BindAction(PlaceAction, ETriggerEvent::Started, this, &AFPPlayerController::OnPlace);
		EI->BindAction(TearAction, ETriggerEvent::Started, this, &AFPPlayerController::OnTearUp);
		EI->BindAction(Pick1Action, ETriggerEvent::Started, this, &AFPPlayerController::OnPick1);
		EI->BindAction(Pick2Action, ETriggerEvent::Started, this, &AFPPlayerController::OnPick2);
		EI->BindAction(Pick3Action, ETriggerEvent::Started, this, &AFPPlayerController::OnPick3);
		EI->BindAction(WheelAction, ETriggerEvent::Started, this, &AFPPlayerController::OnWheel);
		EI->BindAction(RestartAction, ETriggerEvent::Started, this, &AFPPlayerController::OnRestart);
		EI->BindAction(MenuAction, ETriggerEvent::Started, this, &AFPPlayerController::OnMenu);
	}
	if (ULocalPlayer* LP = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Sub = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			Sub->AddMappingContext(Mapping, 0);
		}
	}
}

void AFPPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	CreateHUD();
}

void AFPPlayerController::CreateHUD()
{
	if (HUDWidget || !IsLocalController() || !HUDClass)
	{
		return;
	}
	HUDWidget = CreateWidget<UUserWidget>(this, HUDClass);
	if (HUDWidget)
	{
		HUDWidget->AddToViewport(0);
		// QA only (look comparisons, 2026-11-21): a clean frame for HUD mockups.
		if (FParse::Param(FCommandLine::Get(), TEXT("FPNoHUD")))
		{
			HUDWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

bool AFPPlayerController::IsBotDriving() const
{
	const UFPAutoplayComponent* Bot = FindComponentByClass<UFPAutoplayComponent>();
	return Bot && Bot->IsBotActive() && (!UFactoryFlowSubsystem::Get(this) || UFactoryFlowSubsystem::Get(this)->IsBotDriving());
}

IFPPlayerInput* AFPPlayerController::Avatar() const
{
	return IsBotDriving() ? nullptr : Cast<IFPPlayerInput>(GetPawn());
}

void AFPPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	const UFactoryFlowSubsystem* Flow = UFactoryFlowSubsystem::Get(this);
	const IFPMatchInfo* Match = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode());
	const bool bPlaying = (!Flow || Flow->GetState() == EFactoryFlowState::Playing) && Match && Match->FP_State() == EFPMatchState::Active;
	const bool bWantCursor = bPlaying && !IsBotDriving();
	if (bWantCursor != bPlayCursor)
	{
		bPlayCursor = bWantCursor;
		bShowMouseCursor = bWantCursor;
		if (bWantCursor)
		{
			FInputModeGameAndUI Mode;
			Mode.SetHideCursorDuringCapture(false);
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
			SetInputMode(Mode);
		}
		else if (bPlaying || (Flow && Flow->GetState() != EFactoryFlowState::Menu))
		{
			SetInputMode(FInputModeGameOnly());
		}
	}
	// The mouse is the placement cursor: deproject onto the lawn (z = 0).
	if (IFPPlayerInput* A = Avatar())
	{
		FVector Origin, Dir;
		if (bPlaying && DeprojectMousePositionToWorld(Origin, Dir) && Dir.Z < -0.01f)
		{
			const float T = -Origin.Z / Dir.Z;
			A->FP_AimAt(Origin + Dir * T);
		}
	}
}

void AFPPlayerController::OnMove(const FInputActionValue& Value)
{
	if (IFPPlayerInput* A = Avatar())
	{
		A->FP_Move(Value.Get<FVector2D>());
	}
}

void AFPPlayerController::OnMoveStop(const FInputActionValue&)
{
	if (IFPPlayerInput* A = Avatar())
	{
		A->FP_Move(FVector2D::ZeroVector);
	}
}

void AFPPlayerController::OnHonk(const FInputActionValue&) { if (IFPPlayerInput* A = Avatar()) { A->FP_Honk(); } }
void AFPPlayerController::OnPlace(const FInputActionValue&) { if (IFPPlayerInput* A = Avatar()) { A->FP_Place(); } }
void AFPPlayerController::OnTearUp(const FInputActionValue&) { if (IFPPlayerInput* A = Avatar()) { A->FP_TearUp(); } }
void AFPPlayerController::OnPick1(const FInputActionValue&) { if (IFPPlayerInput* A = Avatar()) { A->FP_SelectDefence(EFPDefenceKind::Screen); } }
void AFPPlayerController::OnPick2(const FInputActionValue&) { if (IFPPlayerInput* A = Avatar()) { A->FP_SelectDefence(EFPDefenceKind::Sign); } }
void AFPPlayerController::OnPick3(const FInputActionValue&) { if (IFPPlayerInput* A = Avatar()) { A->FP_SelectDefence(EFPDefenceKind::Sprinkler); } }

void AFPPlayerController::OnWheel(const FInputActionValue& Value)
{
	if (IFPPlayerInput* A = Avatar())
	{
		const float V = Value.Get<float>();
		if (!FMath::IsNearlyZero(V))
		{
			A->FP_CycleDefence(V > 0.0f ? -1 : 1);
		}
	}
}

void AFPPlayerController::OnMenu(const FInputActionValue&)
{
	// Esc: back to the start screen. Not while a recording take runs (-FactoryNoTakeover): a stray Esc restarted the
	// 2026-11-21 take mid-match.
	if (IsBotDriving() && FParse::Param(FCommandLine::Get(), TEXT("FactoryNoTakeover")))
	{
		return;
	}
	if (UFactoryFlowSubsystem* Flow = UFactoryFlowSubsystem::Get(this))
	{
		Flow->MarkRestart();
		Flow->ReturnToMenu();
	}
}

void AFPPlayerController::OnRestart(const FInputActionValue&)
{
	if (IsBotDriving())
	{
		return;
	}
	if (IFPMatchInfo* Match = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode()))
	{
		Match->FP_RequestRestart();
	}
}
