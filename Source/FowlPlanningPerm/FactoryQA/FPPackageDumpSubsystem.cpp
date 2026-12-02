// Copyright Fowl Planning Permission. All Rights Reserved.

#include "FactoryQA/FPPackageDumpSubsystem.h"
#include "UObject/UObjectIterator.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "FowlPlanningPerm.h"

bool UFPPackageDumpSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return FParse::Param(FCommandLine::Get(), TEXT("FPDumpPackages")) || FCommandLine::Get() && FString(FCommandLine::Get()).Contains(TEXT("-FPDumpPackages="));
}

void UFPPackageDumpSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadedHandle = FCoreUObjectDelegates::OnAssetLoaded.AddUObject(this, &UFPPackageDumpSubsystem::OnAssetLoaded);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UFPPackageDumpSubsystem::Tick));
	Sweep();
}

void UFPPackageDumpSubsystem::OnAssetLoaded(UObject* Asset)
{
	if (Asset)
	{
		const FString P = Asset->GetOutermost()->GetName();
		if (P.StartsWith(TEXT("/Game/")))
		{
			Seen.Add(P);
		}
	}
}

void UFPPackageDumpSubsystem::Sweep()
{
	for (TObjectIterator<UPackage> It; It; ++It)
	{
		const FString P = It->GetName();
		if (P.StartsWith(TEXT("/Game/")))
		{
			Seen.Add(P);
		}
	}
}

bool UFPPackageDumpSubsystem::Tick(float DeltaTime)
{
	Clock += DeltaTime;
	if (Clock >= 2.0f)
	{
		Clock = 0.0f;
		Sweep();
	}
	return true;
}

void UFPPackageDumpSubsystem::Deinitialize()
{
	Sweep();
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	FCoreUObjectDelegates::OnAssetLoaded.Remove(LoadedHandle);
	FString Name = TEXT("run");
	FParse::Value(FCommandLine::Get(), TEXT("FPDumpPackages="), Name);
	TArray<FString> Lines = Seen.Array();
	Lines.Sort();
	const FString Out = FPaths::ProjectSavedDir() / TEXT("QA") / FString::Printf(TEXT("loaded_packages_%s.txt"), *Name);
	FFileHelper::SaveStringArrayToFile(Lines, *Out);
	UE_LOG(LogFP, Display, TEXT("[FP] PackageDump %d /Game packages -> %s"), Lines.Num(), *Out);
	Super::Deinitialize();
}
