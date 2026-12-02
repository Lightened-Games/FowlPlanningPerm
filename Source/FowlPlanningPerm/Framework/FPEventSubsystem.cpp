// Copyright Fowl Planning Permission. All Rights Reserved.

#include "Framework/FPEventSubsystem.h"
#include "Engine/World.h"
#include "Engine/Engine.h"

UFPEventSubsystem* UFPEventSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UFPEventSubsystem>() : nullptr;
}

bool UFPEventSubsystem::PromptOnce(FName PromptId, const FText& Text, const FVector& WorldLocation, bool bDanger)
{
	if (Prompted.Contains(PromptId))
	{
		return false;
	}
	Prompted.Add(PromptId);
	OnPrompt.Broadcast(PromptId, Text, WorldLocation, bDanger);
	return true;
}

void UFPEventSubsystem::Prompt(FName PromptId, const FText& Text, const FVector& WorldLocation, bool bDanger, float MinGap)
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (const double* Last = LastPrompt.Find(PromptId))
	{
		if (Now - *Last < MinGap)
		{
			return;
		}
	}
	LastPrompt.Add(PromptId, Now);
	Prompted.Add(PromptId);
	OnPrompt.Broadcast(PromptId, Text, WorldLocation, bDanger);
}
