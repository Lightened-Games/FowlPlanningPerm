// Copyright Fowl Planning Permission. All Rights Reserved.

#include "Data/FPMatchConfig.h"
#include "Interfaces/FPInterfaces.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/GameModeBase.h"

UFPMatchConfig::UFPMatchConfig()
{
	// PLAN 5 defaults (provisional, C8). Unlocks teach one rule at a time (PLAN 6): screen at 9 s, sign at 20 s, sprinkler at 35 s.
	Screen.Cost = 4;
	Screen.MaxPlaced = 3;
	Screen.Footprint = FVector(22.0f, 120.0f, 90.0f);
	Screen.bOnLane = true;
	Screen.UnlockAt = 8.0f;
	Sign.Cost = 4;
	Sign.MaxPlaced = 4;
	Sign.Footprint = FVector(25.0f, 45.0f, 90.0f);
	Sign.bOnLane = true;
	Sign.UnlockAt = 20.0f;
	Sprinkler.Cost = 5;
	Sprinkler.MaxPlaced = 2;
	Sprinkler.Footprint = FVector(35.0f, 35.0f, 50.0f);
	Sprinkler.bOnLane = false;
	Sprinkler.UnlockAt = 35.0f;
}

const FFPDefenceTuning& UFPMatchConfig::Defence(EFPDefenceKind Kind) const
{
	switch (Kind)
	{
	case EFPDefenceKind::Sign: return Sign;
	case EFPDefenceKind::Sprinkler: return Sprinkler;
	default: return Screen;
	}
}

const UFPMatchConfig* UFPMatchConfig::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const IFPMatchInfo* Match = World ? Cast<IFPMatchInfo>(World->GetAuthGameMode()) : nullptr;
	const UFPMatchConfig* Config = Match ? Match->FP_Config() : nullptr;
	return Config ? Config : GetDefault<UFPMatchConfig>();
}

int32 UFPMatchConfig::StartBreadFor(const UObject* Ctx) const
{
	const UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
	const IFPMatchInfo* M = W ? Cast<IFPMatchInfo>(W->GetAuthGameMode()) : nullptr;
	return M && M->FP_IsShowcase() ? ShowcaseStartBread : StartBread;
}

float UFPMatchConfig::CountdownFor(const UObject* Ctx) const
{
	const UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
	const IFPMatchInfo* M = W ? Cast<IFPMatchInfo>(W->GetAuthGameMode()) : nullptr;
	return (float)(M && M->FP_IsShowcase() ? ShowcaseCountdownSeconds : CountdownSeconds);
}

float UFPMatchConfig::VisitorPace(const UObject* Ctx) const
{
	const UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
	const IFPMatchInfo* M = W ? Cast<IFPMatchInfo>(W->GetAuthGameMode()) : nullptr;
	return M && M->FP_IsShowcase() ? ShowcaseVisitorPace : 1.0f;
}
