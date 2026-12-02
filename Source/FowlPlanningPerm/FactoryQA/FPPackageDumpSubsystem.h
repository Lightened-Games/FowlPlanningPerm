// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "FPPackageDumpSubsystem.generated.h"

/**
 * QA only (-FPDumpPackages[=Name]): records every /Game package the running game loads (the asset-loaded event plus a
 * sweep of the packages in memory every 2 s) and writes them, one per line, to Saved/QA/loaded_packages_<Name>.txt on
 * exit. The submission zip is cut to the union of these lists over the round types (user 2026-12-02: "remove the ones
 * that are not being used").
 */
UCLASS()
class UFPPackageDumpSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	void Sweep();
	void OnAssetLoaded(UObject* Asset);
	bool Tick(float DeltaTime);
	TSet<FString> Seen;
	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle LoadedHandle;
	float Clock = 0.0f;
};
