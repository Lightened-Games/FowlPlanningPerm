// Copyright Fowl Planning Permission. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Data/FPTypes.h"
#include "FPHUDWidget.generated.h"

class UCanvasPanel;
class UCanvasPanelSlot;
class UTextBlock;
class UImage;
class UWidget;
class UBorder;
class UTexture2D;

/**
 * HUD A2 "Council Dashboard (compact)" (D69, 2026-11-21): slate plates with a brass hairline and corner ticks, Barlow
 * Condensed (OFL) small-caps labels over large values, segmented fence gauges, key-capped tool cards, a bottom-left
 * controls plate listing only the actions usable now. Earlier notes:
 * The HUD (P21, design guide 8.7 / 2.5.16), C++ built, themed from the FactoryKit settings (one source) plus the council
 * sign textures. Numbers and icons over words (user 2026-11-19): two mirrored enamel sign plates in the top corners
 * (left: three nest eggs + NESTS n/3; right: the meeting clock + bread + the three defence slots with their costs),
 * one prompt plate low centre, a one-line banner, the 3-2-1, "+N" bread pops, edge arrows to off-screen nests being
 * fenced, a hi-vis edge vignette, and the end screen: a planning notice with a rubber stamp headline, one story line,
 * an egg rating, four icon stats and the keys. It only listens to the event bus and reads the interfaces.
 */
UCLASS()
class FOWLPLANNINGPERM_API UFPHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Style") FString UIRoot = TEXT("/Game/FP/UI");
	UPROPERTY(EditAnywhere, Category = "Style") float Margin = 26.0f;   // plates hug the corners (user 2026-11-21: "move HUD to corners"; was 64)

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	struct FPop
	{
		UTextBlock* Text = nullptr;
		UWidget* Box = nullptr;      // A2: the pop sits on a small plate with a bread icon (no bare floating numbers)
		FVector World = FVector::ZeroVector;
		float Age = 100.0f;
	};
	/** Key flash (D75, RULES §7 "in play, only the key flash"): one key cap + verb at bottom centre per action used. */
	struct FCtl
	{
		FName Id;
		FText Key;
		FText Verb;
	};

	UWidget* KeyCap(const FText& Key, UTextBlock** OutText = nullptr, UImage** OutCap = nullptr, float MinWidth = 44.0f, float Height = 52.0f, float SidePad = 14.0f);

	void BuildTree();
	void BuildEndCard();
	UTexture2D* Tex(const TCHAR* Name) const;
	UTextBlock* Txt(const FText& Text, int32 Size, int32 Face, const FLinearColor& Colour, int32 Tracking = 0);
	UImage* Img(UTexture2D* T, const FVector2D& Size, const FLinearColor& Tint = FLinearColor::White);
	UBorder* Plate(UTexture2D* T, const FMargin& Padding, float BoxMargin = 0.2f);
	UCanvasPanelSlot* Place(UWidget* W, const FVector2D& Anchor, const FVector2D& Alignment, const FVector2D& Position);
	void ShowPrompt(const FText& Text, bool bDanger, float Seconds);
	void Pop(const FText& Text, const FVector& World, const FLinearColor& Colour);
	void Flash(float Strength);
	FLinearColor Col(const TCHAR* Hex, float A = 1.0f) const;
	void FillEndCard();
	void TickArrows();
	void TickWorldLabels(class APlayerController* PC, const class IFPMatchInfo* M);

	UFUNCTION() void HandleMatchState(EFPMatchState State, EFPDefeatReason Reason);
	UFUNCTION() void HandleCountdown(int32 SecondsLeft);
	UFUNCTION() void HandlePrompt(FName PromptId, FText Text, FVector WorldLocation, bool bDanger);
	UFUNCTION() void HandleBanner(FText Title, FText SubLine);
	UFUNCTION() void HandleBread(int32 Total, int32 Delta);
	UFUNCTION() void HandleCrumbEaten(FVector Location, float Value);
	UFUNCTION() void HandleNestFenced(int32 Nest, float Fence, FVector Location);
	UFUNCTION() void HandleDenied(EFPDefenceKind Kind, FText Why);
	UFUNCTION() void HandleLost(EFPDefenceKind Kind, EFPLossReason Reason, FVector Location);
	UFUNCTION() void HandleKey(FName KeyId);

	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> Root;
	UPROPERTY(Transient) TObjectPtr<UWidget> LeftPlate;
	UPROPERTY(Transient) TObjectPtr<UWidget> RightPlate;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> NestCount;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> Eggs;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> NestSegs;      // 3 nests x 6 fence segments
	UPROPERTY(Transient) TObjectPtr<UImage> AgendaFill;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> BannerSub;
	UPROPERTY(Transient) TObjectPtr<UWidget> KeyFlashPlate;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> KeyFlashKey;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> KeyFlashVerb;
	UPROPERTY(Transient) TObjectPtr<UImage> KeyFlashCap;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Clock;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> BreadText;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> SlotIcons;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> SlotCosts;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> SlotLines;
	UPROPERTY(Transient) TObjectPtr<UWidget> PromptBox;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PromptText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Banner;
	UPROPERTY(Transient) TObjectPtr<UWidget> BannerPlate;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> CountdownText;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> Vignette;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> Arrows;
	UPROPERTY(Transient) TObjectPtr<UWidget> EndCard;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EndHeadline;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EndStory;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> EndEggs;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> EndStats;
	TArray<FPop> Pops;
	TArray<FCtl> Ctls;
	TArray<TWeakObjectPtr<class UTextRenderComponent>> LabelCache;
	float LabelScanLeft = 0.0f;

	EFPMatchState LastState = EFPMatchState::Ready;
	EFPDefeatReason LastReason = EFPDefeatReason::None;
	float PromptLeft = 0.0f;
	float BannerAge = 100.0f;
	float CountdownAge = 100.0f;
	float FlashLevel = 0.0f;
	float EndAge = -1.0f;
	float BreadPulse = 0.0f;
	float DeniedPulse = 0.0f;
	int32 BreadShown = 0;
	bool bPlaying = false;
	bool bAreaLogged = false;
	float KeyFlashLeft = 0.0f;
	float KeyFlashGlow = 0.0f;
	float LastMoveKey = -10.0f;
};
