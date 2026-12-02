// FactoryQA UI layout check (design guide 2.10: the reviewer's rejections #1 and #2, 2026-11-09).
// Active with -FactoryQA or -UILayoutLog. Every SampleSeconds it measures each visible UMG text on screen (in 1080p pixels)
// and logs "[FactoryQA] UI-LAYOUT ..." lines plus ui_layout.txt / ui_layout.json next to report.json:
//   overlap     two text boxes intersect for >= HoldSeconds                      (FAIL)
//   on-hero     a text box lies on the player's projected body box for >= 0.4 s  (FAIL)
//   small-text  rendered text under MinTextPx at 1080p                            (warning; provisional, C8)
//   margin      a text box outside the SafeMarginPx frame                         (warning; provisional, C8)
// Thresholds are config ([/Script/<Module>.FactoryUILayoutMonitor] in DefaultGame.ini).

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FactoryUILayoutMonitor.generated.h"

UCLASS(Config = Game)
class UFactoryUILayoutMonitor : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	UPROPERTY(Config, EditAnywhere, Category = "Tuning") float SampleSeconds = 0.1f;
	UPROPERTY(Config, EditAnywhere, Category = "Tuning") float HoldSeconds = 0.15f;
	UPROPERTY(Config, EditAnywhere, Category = "Tuning") float HeroHoldSeconds = 0.4f;
	/** Smallest readable text height at 1080p (px). Reviewer-backed default from 2026-11-09; provisional. */
	UPROPERTY(Config, EditAnywhere, Category = "Tuning") float MinTextPx = 28.0f;
	/** Safe frame at 1080p (px). Provisional. */
	UPROPERTY(Config, EditAnywhere, Category = "Tuning") float SafeMarginPx = 64.0f;
	/** The hero's projected box is narrowed by this fraction before testing text on it. */
	UPROPERTY(Config, EditAnywhere, Category = "Tuning") float HeroBoxShrink = 0.18f;
	UPROPERTY(Config, EditAnywhere, Category = "Tuning") float WarmupSeconds = 1.0f;

private:
	struct FTextBox { FString Name; FString Text; FBox2D Box; float FontPx = 0.0f; };
	struct FEvent { FString Kind; FString What; float First = 0.0f; float Held = 0.0f; bool bReported = false; int32 Samples = 0; };

	void Sample();
	bool HeroBox(FBox2D& Out, float Scale) const;
	void Track(const FString& Kind, const FString& What, float Hold, bool bNow);
	void WriteReport();

	TMap<FString, FEvent> Events;
	TSet<FString> SeenThisSample;
	float Elapsed = 0.0f;
	float SinceSample = 0.0f;
	float SinceWrite = 0.0f;
	int32 Samples = 0;
};
