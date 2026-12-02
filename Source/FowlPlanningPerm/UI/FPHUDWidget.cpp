// Copyright Fowl Planning Permission. All Rights Reserved.

#include "UI/FPHUDWidget.h"
#include "FowlPlanningPerm.h"
#include "Framework/FPEventSubsystem.h"
#include "Interfaces/FPInterfaces.h"
#include "Data/FPMatchConfig.h"
#include "World/FPPark.h"
#include "World/FPNest.h"
#include "Components/TextRenderComponent.h"
#include "EngineUtils.h"
#include "FactoryKit/FactoryKitSettings.h"
#include "FactoryKit/FactoryKitStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/Border.h"
#include "Components/SizeBox.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

#define LOCTEXT_NAMESPACE "FP"

namespace
{
	enum EFace : int32 { Title = 0, Body = 1 };
	// Both corner plates share one size so the frame is balanced left / right (user 2026-11-19: "everything symmetrical").
	// HUD A2 (D69): both corner plates share one width (symmetric); values 52 px, labels 28 px.
	const float PlateW = 356.0f;   // 2 corner plates + key flash = about 7.8 % of 1080p (RULES §7 cap 8 %)
	const float ToolW = 96.0f;
	const float CardH = 52.0f;   // holds a 42 px key cap with 28 pt text
	const float PlateH = 196.0f;  // label + value + tool row fit inside (they hung below at 150)   // both corner plates, equal height (symmetric clusters)
	const TCHAR* LabelHex = TEXT("E3CF9A");   // small-caps labels, warm brass-cream on green enamel (A3, D82; was B9B29C)
	const TCHAR* AmberHex = TEXT("F2B33D");   // accent sampled from the golden-hour key light
	const TCHAR* SegOffHex = TEXT("0F2A1E");  // an unlit gauge segment, sunk into the enamel (A3; was 33403A)
	const TCHAR* Danger = TEXT("FF5A2E");
	const TCHAR* Cream = TEXT("F6EED6");
}

FLinearColor UFPHUDWidget::Col(const TCHAR* Hex, float A) const
{
	FLinearColor C = FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
	C.A = A;
	return C;
}

UTexture2D* UFPHUDWidget::Tex(const TCHAR* Name) const
{
	return Cast<UTexture2D>(FSoftObjectPath(FString::Printf(TEXT("%s/%s.%s"), *UIRoot, Name, Name)).TryLoad());
}

UTextBlock* UFPHUDWidget::Txt(const FText& Text, int32 Size, int32 Face, const FLinearColor& Colour, int32 Tracking)
{
	UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	T->SetText(Text);
	const UFactoryKitSettings* S = UFactoryKitSettings::Get();
	FSlateFontInfo F = FactoryKitStyle::Font(Face == Body ? S->BodyTypeface : S->TitleTypeface, Size);
	F.LetterSpacing = Tracking;
	T->SetFont(F);
	T->SetColorAndOpacity(FSlateColor(Colour));
	T->SetShadowOffset(FVector2D(1.0f, 1.5f));
	T->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.4f));
	T->SetVisibility(ESlateVisibility::HitTestInvisible);
	return T;
}

UImage* UFPHUDWidget::Img(UTexture2D* T, const FVector2D& Size, const FLinearColor& Tint)
{
	UImage* I = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	I->SetBrush(FactoryKitStyle::SizedBrush(Size, FLinearColor::White, T));
	I->SetColorAndOpacity(Tint);
	I->SetVisibility(ESlateVisibility::HitTestInvisible);
	return I;
}

UBorder* UFPHUDWidget::Plate(UTexture2D* T, const FMargin& InPadding, float BoxMargin)
{
	UBorder* B = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	if (T)
	{
		B->SetBrush(FactoryKitStyle::BoxBrush(T, BoxMargin));
	}
	else
	{
		B->SetBrushColor(Col(TEXT("1E5B3C"), 0.92f));
	}
	B->SetPadding(InPadding);
	B->SetVisibility(ESlateVisibility::HitTestInvisible);
	return B;
}

UWidget* UFPHUDWidget::KeyCap(const FText& Key, UTextBlock** OutText, UImage** OutCap, float MinWidth, float Height, float SidePad)
{
	// A 3D key cap (OntheRopes KeyCap, adapted): cream cap texture as a 9-slice, dark key text centred on its top face.
	UOverlay* O = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	UImage* Cap = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Cap->SetBrush(FactoryKitStyle::BoxBrush(Tex(TEXT("T_FP_UI_A2Key")), 0.3f));
	Cap->SetVisibility(ESlateVisibility::HitTestInvisible);
	UOverlaySlot* CapSlot = O->AddChildToOverlay(Cap);
	CapSlot->SetHorizontalAlignment(HAlign_Fill);   // the cap stretches under its key text (9-slice)
	CapSlot->SetVerticalAlignment(VAlign_Fill);
	UTextBlock* T = Txt(Key, 28, Title, Col(TEXT("1B2420")), 20);
	T->SetShadowColorAndOpacity(FLinearColor(1, 1, 1, 0.0f));
	USizeBox* Min = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Min->SetMinDesiredWidth(FMath::Max(MinWidth - 2.0f * SidePad, 0.0f));
	Min->SetContent(T);
	UOverlaySlot* TS = O->AddChildToOverlay(Min);
	TS->SetHorizontalAlignment(HAlign_Center);
	TS->SetVerticalAlignment(VAlign_Center);
	// Clear of the cap's rounded corners; the bottom 1/8 is the cap's side band, so the text centres on the top face.
	TS->SetPadding(FMargin(SidePad, 0.0f, SidePad, Height * 0.125f));
	T->SetJustification(ETextJustify::Center);
	if (OutText) { *OutText = T; }
	if (OutCap) { *OutCap = Cap; }
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetHeightOverride(Height);
	Box->SetContent(O);
	return Box;
}

UCanvasPanelSlot* UFPHUDWidget::Place(UWidget* W, const FVector2D& Anchor, const FVector2D& Alignment, const FVector2D& Position)
{
	UCanvasPanelSlot* S = Root->AddChildToCanvas(W);
	S->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
	S->SetAlignment(Alignment);
	S->SetPosition(Position);
	S->SetAutoSize(true);
	return S;
}

TSharedRef<SWidget> UFPHUDWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildTree();
	}
	return Super::RebuildWidget();
}

void UFPHUDWidget::BuildTree()
{
	const UFactoryKitSettings* KS = UFactoryKitSettings::Get();
	const FLinearColor Ink = KS->TextColor;
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
	WidgetTree->RootWidget = Root;

	// Hi-vis edge vignette (a nest fenced, a structure lost): nested slices on all four edges (symmetric).
	for (int32 Edge = 0; Edge < 4; ++Edge)
	{
		for (int32 I = 0; I < 6; ++I)
		{
			UImage* Slice = Img(nullptr, FVector2D(4.0f), Col(Danger, 0.0f));
			UCanvasPanelSlot* S = Root->AddChildToCanvas(Slice);
			const float D = 150.0f * (I + 1) / 6.0f;
			switch (Edge)
			{
			case 0: S->SetAnchors(FAnchors(0, 0, 1, 0)); S->SetOffsets(FMargin(0, 0, 0, D)); break;
			case 1: S->SetAnchors(FAnchors(0, 1, 1, 1)); S->SetOffsets(FMargin(0, -D, 0, D)); break;
			case 2: S->SetAnchors(FAnchors(0, 0, 0, 1)); S->SetOffsets(FMargin(0, 0, D, 0)); break;
			default: S->SetAnchors(FAnchors(1, 0, 1, 1)); S->SetOffsets(FMargin(-D, 0, D, 0)); break;
			}
			Vignette.Add(Slice);
		}
	}

	// ---- HUD A2 "Council Dashboard (compact)" (D69): two equal slate plates, top corners (mockup
	// Docs/frames/hud/HUD_A2_CouncilDashboard_compact.png). Small-caps label row, large value row, gauge / tool row.
	UTexture2D* PlateTex = Tex(TEXT("T_FP_UI_A2Plate"));
	const FLinearColor Label = Col(LabelHex);
	const FLinearColor Amber = Col(AmberHex);
	auto MakePlate = [this, PlateTex](UWidget* Content, float Width) -> UWidget*
	{
		UBorder* P = Plate(PlateTex, FMargin(26.0f, 12.0f, 26.0f, 16.0f), 0.25f);
		P->SetHorizontalAlignment(HAlign_Fill);
		P->SetVerticalAlignment(VAlign_Center);
		P->SetContent(Content);
		USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Box->SetWidthOverride(Width);
		Box->SetHeightOverride(PlateH);
		Box->SetContent(P);
		return Box;
	};
	auto Spread = [this](UWidget* L, UWidget* R) -> UHorizontalBox*
	{
		// Left item hugs the left edge, right item the right edge (labels over their values).
		UHorizontalBox* H = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UHorizontalBoxSlot* A = H->AddChildToHorizontalBox(L);
		A->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		A->SetHorizontalAlignment(HAlign_Left);
		A->SetVerticalAlignment(VAlign_Center);
		UHorizontalBoxSlot* B = H->AddChildToHorizontalBox(R);
		B->SetHorizontalAlignment(HAlign_Right);
		B->SetVerticalAlignment(VAlign_Center);
		return H;
	};
	auto Seg = [this](const FVector2D& Size, const FLinearColor& C) { return Img(Tex(TEXT("T_FP_UI_A2Seg")), Size, C); };
	// Left plate: NESTS SAFE n/3 | BREAD n, then one egg + a 6-segment fence gauge per nest.
	{
		UVerticalBox* V = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		V->AddChildToVerticalBox(Spread(Txt(LOCTEXT("A2Nests", "NESTS SAFE"), 28, Body, Label, 60), Txt(LOCTEXT("A2Bread", "BREAD"), 28, Body, Label, 60)));
		NestCount = Txt(FText::FromString(TEXT("3/3")), 46, Title, Ink);
		BreadText = Txt(FText::AsNumber(6), 46, Title, Amber);
		V->AddChildToVerticalBox(Spread(NestCount, BreadText))->SetPadding(FMargin(0.0f, -10.0f, 0.0f, -4.0f));
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		for (int32 N = 0; N < 3; ++N)
		{
			UImage* Egg = Img(Tex(TEXT("T_FP_UI_Egg")), FVector2D(18.0f, 22.0f), Col(Cream));
			Row->AddChildToHorizontalBox(Egg)->SetPadding(FMargin(N == 0 ? 0.0f : 14.0f, 0.0f, 5.0f, 0.0f));
			Eggs.Add(Egg);
			for (int32 K = 0; K < 6; ++K)
			{
				UImage* S = Seg(FVector2D(8.0f, 20.0f), Col(SegOffHex));
				Row->AddChildToHorizontalBox(S)->SetPadding(FMargin(0.0f, 0.0f, 3.0f, 0.0f));
				NestSegs.Add(S);
			}
		}
		for (UPanelSlot* PS : Row->GetSlots())
		{
			Cast<UHorizontalBoxSlot>(PS)->SetVerticalAlignment(VAlign_Center);
		}
		V->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 0.0f));
		LeftPlate = MakePlate(V, PlateW);
		Place(LeftPlate, FVector2D(0, 0), FVector2D(0, 0), FVector2D(Margin - 10.0f, Margin - 10.0f));
	}
	// Right plate (mirror): agenda bar | MEETING ENDS, the clock, then three key-capped tool cards with their cost.
	{
		UVerticalBox* V = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		UOverlay* Bar = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		Bar->AddChildToOverlay(Seg(FVector2D(104.0f, 6.0f), Col(SegOffHex)));
		AgendaFill = Seg(FVector2D(104.0f, 6.0f), Amber);
		AgendaFill->SetRenderTransformPivot(FVector2D(0.0f, 0.5f));
		AgendaFill->SetRenderScale(FVector2D(0.0f, 1.0f));
		Bar->AddChildToOverlay(AgendaFill);
		V->AddChildToVerticalBox(Spread(Bar, Txt(LOCTEXT("A2Meeting", "MEETING ENDS"), 28, Body, Label, 60)));
		Clock = Txt(FText::FromString(TEXT("2:00")), 46, Title, Ink);
		UVerticalBoxSlot* CS = V->AddChildToVerticalBox(Clock);
		CS->SetHorizontalAlignment(HAlign_Right);
		CS->SetPadding(FMargin(0.0f, -10.0f, 0.0f, -4.0f));
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		const TCHAR* Icons[3] = { TEXT("T_FP_UI_Screen"), TEXT("T_FP_UI_Sign"), TEXT("T_FP_UI_Sprinkler") };
		for (int32 I = 0; I < 3; ++I)
		{
			UOverlay* O = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
			O->AddChildToOverlay(Img(Tex(TEXT("T_FP_UI_A2Card")), FVector2D(ToolW, CardH)));
			UHorizontalBox* H = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			H->AddChildToHorizontalBox(KeyCap(FText::AsNumber(I + 1), nullptr, nullptr, 32.0f, 40.0f, 9.0f))->SetPadding(FMargin(0, 0, 5, 0));
			UImage* Icon = Img(Tex(Icons[I]), FVector2D(22.0f), Col(Cream));
			UTextBlock* Cost = Txt(FText::AsNumber(5), 28, Title, Amber);
			H->AddChildToHorizontalBox(Icon)->SetPadding(FMargin(0, 0, 3, 0));
			H->AddChildToHorizontalBox(Cost);
			for (UPanelSlot* PS : H->GetSlots())
			{
				Cast<UHorizontalBoxSlot>(PS)->SetVerticalAlignment(VAlign_Center);
			}
			UOverlaySlot* HS = O->AddChildToOverlay(H);
			HS->SetHorizontalAlignment(HAlign_Center);
			HS->SetVerticalAlignment(VAlign_Center);
			UImage* Hi = Img(Tex(TEXT("T_FP_UI_A2CardHi")), FVector2D(ToolW, CardH), Amber);
			O->AddChildToOverlay(Hi);
			Row->AddChildToHorizontalBox(O)->SetPadding(FMargin(I == 0 ? 0.0f : 6.0f, 0.0f, 0.0f, 0.0f));
			SlotIcons.Add(Icon);
			SlotCosts.Add(Cost);
			SlotLines.Add(Hi);
		}
		UVerticalBoxSlot* RS = V->AddChildToVerticalBox(Row);
		RS->SetHorizontalAlignment(HAlign_Right);
		RS->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 0.0f));
		RightPlate = MakePlate(V, PlateW);
		Place(RightPlate, FVector2D(1, 0), FVector2D(1, 0), FVector2D(-(Margin - 10.0f), Margin - 10.0f));
	}
	// Key flash (D75, user: "Use key flash"; RULES §7): one key cap + verb at bottom centre, above the prompt, shown for
	// about a second each time an action is used (player or scripted run: the film's visible key input).
	{
		Ctls = {
			{ TEXT("Move"), LOCTEXT("CMoveK", "WASD"), LOCTEXT("CMove", "WADDLE") },
			{ TEXT("Honk"), LOCTEXT("CHonkK", "SPACE"), LOCTEXT("CHonk", "HONK") },
			{ TEXT("Place"), LOCTEXT("CPlaceK", "CLICK"), LOCTEXT("CPlace", "BUILD") },
			{ TEXT("TearUp"), LOCTEXT("CTearK", "R-CLICK"), LOCTEXT("CTear", "TEAR UP") },
			{ TEXT("Pick1"), LOCTEXT("CPick1K", "1"), LOCTEXT("CPick1", "REED SCREEN") },
			{ TEXT("Pick2"), LOCTEXT("CPick2K", "2"), LOCTEXT("CPick2", "QUEUE SIGN") },
			{ TEXT("Pick3"), LOCTEXT("CPick3K", "3"), LOCTEXT("CPick3", "SPRINKLER") },
		};
		UHorizontalBox* H = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UImage* Cap = nullptr;
		UTextBlock* KeyT = nullptr;
		H->AddChildToHorizontalBox(KeyCap(Ctls[0].Key, &KeyT, &Cap, 48.0f, 48.0f))->SetVerticalAlignment(VAlign_Center);
		KeyFlashVerb = Txt(Ctls[0].Verb, 28, Body, Ink, 40);
		UHorizontalBoxSlot* VS = H->AddChildToHorizontalBox(KeyFlashVerb);
		VS->SetVerticalAlignment(VAlign_Center);
		VS->SetPadding(FMargin(14.0f, 0.0f, 4.0f, 0.0f));
		KeyFlashKey = KeyT;
		KeyFlashCap = Cap;
		UBorder* P = Plate(PlateTex, FMargin(28.0f, 16.0f, 30.0f, 18.0f), 0.25f);   // the cap sits inside the brass hairline
		P->SetContent(H);
		KeyFlashPlate = P;
		Place(P, FVector2D(0.5f, 1.0f), FVector2D(0.5f, 1.0f), FVector2D(0.0f, -KS->KeyFlashBottom));
		P->SetRenderOpacity(0.0f);
	}
	// One prompt plate, low centre (one short line).
	{
		UBorder* P = Plate(PlateTex, FMargin(34.0f, 14.0f, 34.0f, 18.0f), 0.25f);
		PromptText = Txt(FText::GetEmpty(), 30, Title, Ink, 40);
		P->SetContent(PromptText);
		PromptBox = P;
		Place(P, FVector2D(0.5f, 1.0f), FVector2D(0.5f, 1.0f), FVector2D(0.0f, -(Margin - 10.0f)));
		P->SetRenderOpacity(0.0f);
	}
	// Centre-top banner: title + one short sub line on the slate plate, <= 40 % of the frame width.
	{
		UBorder* BP = Plate(PlateTex, FMargin(40.0f, 14.0f, 40.0f, 20.0f), 0.25f);
		UVerticalBox* V = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Banner = Txt(FText::GetEmpty(), 42, Title, Ink, 40);
		V->AddChildToVerticalBox(Banner)->SetHorizontalAlignment(HAlign_Center);
		BannerSub = Txt(FText::GetEmpty(), 28, Body, Label, 20);
		UVerticalBoxSlot* SS = V->AddChildToVerticalBox(BannerSub);
		SS->SetHorizontalAlignment(HAlign_Center);
		SS->SetPadding(FMargin(0.0f, -4.0f, 0.0f, 0.0f));
		BP->SetContent(V);
		USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Box->SetMinDesiredWidth(560.0f);
		Box->SetMaxDesiredWidth(740.0f);
		Box->SetContent(BP);
		BannerPlate = Box;
		Place(Box, FVector2D(0.5f, 0.0f), FVector2D(0.5f, 0.0f), FVector2D(0.0f, Margin - 10.0f));
		Box->SetRenderOpacity(0.0f);
	}
	CountdownText = Txt(FText::GetEmpty(), 140, Title, Ink);
	Place(CountdownText, FVector2D(0.5f, 0.38f), FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
	for (int32 I = 0; I < 6; ++I)
	{
		// A bread pop is a small slate chip: bread icon + "+N" (labelled by the icon, never a bare floating number).
		FPop P;
		UBorder* B = Plate(PlateTex, FMargin(20.0f, 8.0f, 22.0f, 12.0f), 0.25f);
		UHorizontalBox* H = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		H->AddChildToHorizontalBox(Img(Tex(TEXT("T_FP_UI_Bread")), FVector2D(26.0f), Amber))->SetVerticalAlignment(VAlign_Center);
		P.Text = Txt(FText::GetEmpty(), 30, Title, Amber);
		H->AddChildToHorizontalBox(P.Text)->SetPadding(FMargin(6.0f, 0.0f, 0.0f, 0.0f));
		B->SetContent(H);
		P.Box = B;
		Place(B, FVector2D(0, 0), FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
		B->SetRenderOpacity(0.0f);
		Pops.Add(P);
	}
	for (int32 I = 0; I < 3; ++I)
	{
		UImage* A = Img(Tex(TEXT("T_FP_UI_Arrow")), FVector2D(46.0f), Col(Danger));
		Place(A, FVector2D(0, 0), FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
		A->SetRenderOpacity(0.0f);
		Arrows.Add(A);
	}
	BuildEndCard();
	LeftPlate->SetRenderOpacity(0.0f);
	RightPlate->SetRenderOpacity(0.0f);
}

void UFPHUDWidget::BuildEndCard()
{
	// The planning notice, centred: stamp headline, one story line, egg rating, four icon + number stats, the keys.
	// A2 (D69): the council dashboard's slate plate, cream text, amber accent (same source as the corner plates).
	const FLinearColor Paper = UFactoryKitSettings::Get()->TextColor;
	const FLinearColor Label = Col(LabelHex);
	UBorder* P = Plate(Tex(TEXT("T_FP_UI_A2Plate")), FMargin(80.0f, 44.0f, 80.0f, 48.0f), 0.25f);
	UVerticalBox* V = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	auto Plain = [](UTextBlock* T) { return T; };
	EndHeadline = Plain(Txt(FText::GetEmpty(), 64, Title, Paper, 60));
	// The outcome is a rubber stamp: set a few degrees off square.
	EndHeadline->SetRenderTransformAngle(-3.0f);
	V->AddChildToVerticalBox(EndHeadline)->SetHorizontalAlignment(HAlign_Center);
	EndStory = Plain(Txt(FText::GetEmpty(), 30, Body, Label, 20));
	UVerticalBoxSlot* SS = V->AddChildToVerticalBox(EndStory);
	SS->SetHorizontalAlignment(HAlign_Center);
	SS->SetPadding(FMargin(0.0f, 6.0f));
	UHorizontalBox* EggRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	for (int32 I = 0; I < 3; ++I)
	{
		UImage* G = Img(Tex(TEXT("T_FP_UI_Egg")), FVector2D(64.0f), Col(TEXT("D9A441")));
		EggRow->AddChildToHorizontalBox(G)->SetPadding(FMargin(8.0f, 0.0f));
		EndEggs.Add(G);
	}
	UVerticalBoxSlot* ES = V->AddChildToVerticalBox(EggRow);
	ES->SetHorizontalAlignment(HAlign_Center);
	ES->SetPadding(FMargin(0.0f, 12.0f));
	UHorizontalBox* Stats = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	const TCHAR* Icons[] = { TEXT("T_FP_UI_Bread"), TEXT("T_FP_UI_Honk"), TEXT("T_FP_UI_Visitor"), TEXT("T_FP_UI_Screen") };
	// Every stat is labelled (recurring miss: unlabelled end stats).
	const FText Labels[] = { LOCTEXT("StatBread", "BREAD"), LOCTEXT("StatHonks", "HONKS"), LOCTEXT("StatShooed", "SHOOED"), LOCTEXT("StatBuilt", "BUILT") };
	for (int32 I = 0; I < 4; ++I)
	{
		UVerticalBox* C1 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		C1->AddChildToVerticalBox(Img(Tex(Icons[I]), FVector2D(36.0f), Col(AmberHex)))->SetHorizontalAlignment(HAlign_Center);
		UTextBlock* N = Plain(Txt(FText::GetEmpty(), 48, Title, Paper));
		C1->AddChildToVerticalBox(N)->SetHorizontalAlignment(HAlign_Center);
		C1->AddChildToVerticalBox(Plain(Txt(Labels[I], 28, Body, Label, 60)))->SetHorizontalAlignment(HAlign_Center);
		Stats->AddChildToHorizontalBox(C1)->SetPadding(FMargin(20.0f, 0.0f));
		EndStats.Add(N);
	}
	V->AddChildToVerticalBox(Stats)->SetHorizontalAlignment(HAlign_Center);
	// Keys as key caps (RULES §7: no bare-text key hints).
	UHorizontalBox* Keys = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	const FText KeyT[2] = { LOCTEXT("EndK1", "R"), LOCTEXT("EndK2", "ESC") };
	const FText KeyV[2] = { LOCTEXT("EndV1", "OBJECT AGAIN"), LOCTEXT("EndV2", "LEAVE") };
	for (int32 I = 0; I < 2; ++I)
	{
		Keys->AddChildToHorizontalBox(KeyCap(KeyT[I], nullptr, nullptr, 44.0f))->SetVerticalAlignment(VAlign_Center);
		Keys->AddChildToHorizontalBox(Txt(KeyV[I], 28, Body, Paper, 50))->SetPadding(FMargin(12.0f, 0.0f, I == 0 ? 48.0f : 0.0f, 0.0f));
		Cast<UHorizontalBoxSlot>(Keys->GetSlots().Last())->SetVerticalAlignment(VAlign_Center);
	}
	UVerticalBoxSlot* KS = V->AddChildToVerticalBox(Keys);
	KS->SetHorizontalAlignment(HAlign_Center);
	KS->SetPadding(FMargin(0.0f, 18.0f, 0.0f, 0.0f));
	// D88 (user 2026-11-25: "remove ... the credits"): no credit line; Quaternius is CC0, so none is required.
	P->SetContent(V);
	EndCard = P;
	// Upper-middle: the end shots keep the goose in the lower third, clear of the notice (recurring miss).
	Place(P, FVector2D(0.5f, 0.40f), FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
	P->SetRenderOpacity(0.0f);
	P->SetVisibility(ESlateVisibility::Collapsed);
}

void UFPHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnMatchState.AddDynamic(this, &UFPHUDWidget::HandleMatchState);
		E->OnCountdown.AddDynamic(this, &UFPHUDWidget::HandleCountdown);
		E->OnPrompt.AddDynamic(this, &UFPHUDWidget::HandlePrompt);
		E->OnBanner.AddDynamic(this, &UFPHUDWidget::HandleBanner);
		E->OnBread.AddDynamic(this, &UFPHUDWidget::HandleBread);
		E->OnCrumbEaten.AddDynamic(this, &UFPHUDWidget::HandleCrumbEaten);
		E->OnNestFenced.AddDynamic(this, &UFPHUDWidget::HandleNestFenced);
		E->OnPlaceDenied.AddDynamic(this, &UFPHUDWidget::HandleDenied);
		E->OnDefenceLost.AddDynamic(this, &UFPHUDWidget::HandleLost);
		E->OnKey.AddDynamic(this, &UFPHUDWidget::HandleKey);
	}
	BreadShown = UFPMatchConfig::Get(this)->StartBreadFor(this);
}

void UFPHUDWidget::ShowPrompt(const FText& Text, bool bDanger, float Seconds)
{
	PromptText->SetText(Text);
	PromptText->SetColorAndOpacity(FSlateColor(bDanger ? Col(Danger) : UFactoryKitSettings::Get()->TextColor));
	PromptLeft = Seconds;
}

void UFPHUDWidget::Pop(const FText& Text, const FVector& World, const FLinearColor& Colour)
{
	FPop* Oldest = &Pops[0];
	for (FPop& P : Pops)
	{
		if (P.Age > Oldest->Age)
		{
			Oldest = &P;
		}
	}
	Oldest->Text->SetText(Text);
	Oldest->Text->SetColorAndOpacity(FSlateColor(Colour));
	// Well above the goose's head (pops never sit on the hero).
	Oldest->World = World + FVector(0, 0, 175.0f);
	Oldest->Age = 0.0f;
}

void UFPHUDWidget::HandleKey(FName KeyId)
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	if (KeyId == TEXT("Move"))
	{
		// Move fires every frame while walking: it counts as a new press only after a short pause, and never
		// replaces a flash for another action that is still showing.
		const bool bNewPress = Now - LastMoveKey > 0.6f;
		LastMoveKey = Now;
		if (!bNewPress || KeyFlashLeft > 0.3f) { return; }
	}
	for (const FCtl& Ct : Ctls)
	{
		if (Ct.Id == KeyId)
		{
			KeyFlashKey->SetText(Ct.Key);
			KeyFlashVerb->SetText(Ct.Verb);
			KeyFlashLeft = 1.1f;
			KeyFlashGlow = 1.0f;
			return;
		}
	}
}

void UFPHUDWidget::Flash(float Strength)
{
	FlashLevel = FMath::Max(FlashLevel, Strength);
}

void UFPHUDWidget::HandleMatchState(EFPMatchState State, EFPDefeatReason Reason)
{
	LastState = State;
	LastReason = Reason;
	if (State == EFPMatchState::Ready)
	{
		EndAge = -1.0f;
	}
	else if (State == EFPMatchState::Victory || State == EFPMatchState::Defeat)
	{
		EndAge = 0.0f;
		PromptLeft = 0.0f;
		FillEndCard();
	}
}

void UFPHUDWidget::FillEndCard()
{
	const IFPMatchInfo* M = Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode());
	if (!M)
	{
		return;
	}
	const bool bWon = LastState == EFPMatchState::Victory;
	const FFPRoundStats& S = M->FP_Stats();
	if (bWon)
	{
		EndHeadline->SetText(LOCTEXT("HWon", "APPLICATION REFUSED"));
		EndHeadline->SetColorAndOpacity(FSlateColor(Col(AmberHex)));
		EndStory->SetText(S.NestsFree >= 3 ? LOCTEXT("SWon3", "The geese remain. All of them.") : LOCTEXT("SWon", "The meeting adjourned. The geese remain."));
	}
	else
	{
		EndHeadline->SetText(LOCTEXT("HLost", "PERMISSION GRANTED"));
		EndHeadline->SetColorAndOpacity(FSlateColor(Col(Danger)));
		// The defeat reason, in the council's voice (the contract asks for the reason).
		EndStory->SetText(LOCTEXT("SLost", "All three nests fenced. The lagoon opens Saturday."));
	}
	// Rating (RULES §7, by progress, never by staged mistakes): refused + a nest kept + three structures built.
	const int32 Stars = bWon ? 1 + (S.NestsFree >= 1 ? 1 : 0) + (S.Placed >= 3 ? 1 : 0) : FMath::Min(S.NestsFree, 1);
	for (int32 I = 0; I < EndEggs.Num(); ++I)
	{
		const bool bFree = I < Stars;
		EndEggs[I]->SetBrushFromTexture(Tex(bFree ? TEXT("T_FP_UI_Egg") : TEXT("T_FP_UI_EggFenced")));
		EndEggs[I]->SetDesiredSizeOverride(FVector2D(64.0f));
		EndEggs[I]->SetColorAndOpacity(bFree ? Col(TEXT("D9A441")) : Col(TEXT("7C7A72"), 0.8f));
	}
	EndStats[0]->SetText(FText::AsNumber(S.BreadEarned));
	EndStats[1]->SetText(FText::AsNumber(S.Honks));
	EndStats[2]->SetText(FText::AsNumber(S.Shooed));
	EndStats[3]->SetText(FText::AsNumber(S.Placed));
}

void UFPHUDWidget::HandleCountdown(int32 SecondsLeft)
{
	bPlaying = true;
	CountdownText->SetText(SecondsLeft > 0 ? FText::AsNumber(SecondsLeft) : LOCTEXT("Go", "HONK"));
	CountdownAge = 0.0f;
}

void UFPHUDWidget::HandlePrompt(FName PromptId, FText Text, FVector WorldLocation, bool bDanger)
{
	ShowPrompt(Text, bDanger, bDanger ? 2.6f : 3.2f);
}

void UFPHUDWidget::HandleBanner(FText Title, FText SubLine)
{
	// A2: the title plus one short sub line (RULES §7 banner: one line plus a short sub-line).
	Banner->SetText(Title);
	BannerSub->SetText(SubLine);
	BannerSub->SetVisibility(SubLine.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	BannerAge = 0.0f;
}

void UFPHUDWidget::HandleBread(int32 Total, int32 Delta)
{
	BreadPulse = 1.0f;
}

void UFPHUDWidget::HandleCrumbEaten(FVector Location, float Value)
{
	Pop(FText::Format(LOCTEXT("PlusN", "+{0}"), FText::AsNumber(FMath::RoundToInt(Value))), Location, Col(TEXT("F2C46D")));
}

void UFPHUDWidget::HandleNestFenced(int32 Nest, float Fence, FVector Location)
{
	Flash(1.0f);
}

void UFPHUDWidget::HandleDenied(EFPDefenceKind Kind, FText Why)
{
	DeniedPulse = 0.6f;
	ShowPrompt(Why, true, 1.4f);
}

void UFPHUDWidget::HandleLost(EFPDefenceKind Kind, EFPLossReason Reason, FVector Location)
{
	if (Reason == EFPLossReason::Swan || Reason == EFPLossReason::Flooded || Reason == EFPLossReason::Dismantled)
	{
		Flash(0.45f);
	}
}

void UFPHUDWidget::TickArrows()
{
	// Edge arrows to nests being fenced off screen (one per nest), so the threat is never invisible.
	APlayerController* PC = GetOwningPlayer();
	const IFPMatchInfo* M = GetWorld() ? Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode()) : nullptr;
	TArray<FVector> Nests;
	AFPPark::NestCentres(this, Nests);
	const FVector2D Size = UWidgetLayoutLibrary::GetViewportSize(this) / FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), 0.01f);
	for (int32 I = 0; I < Arrows.Num(); ++I)
	{
		UImage* A = Arrows[I];
		bool bShow = false;
		if (PC && M && LastState == EFPMatchState::Active && Nests.IsValidIndex(I))
		{
			const float F = M->FP_NestFence(I);
			const bool bRising = F > 1.0f && F < 100.0f;
			FVector2D Screen;
			const bool bOnScreen = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Nests[I], Screen, false)
				&& Screen.X > 0.0f && Screen.Y > 0.0f && Screen.X < Size.X && Screen.Y < Size.Y;
			if (bRising && !bOnScreen && Size.X > 0.0f)
			{
				// Direction from screen centre toward the nest, using the camera-relative ground offset.
				const APawn* P = PC->GetPawn();
				const FVector D = P ? (Nests[I] - P->GetActorLocation()) : FVector::ForwardVector;
				const FRotator CamRot = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation() : FRotator::ZeroRotator;
				const FVector L = FRotator(0.0f, CamRot.Yaw, 0.0f).UnrotateVector(D);
				FVector2D Dir(L.Y, -L.X);
				Dir.Normalize();
				const FVector2D C = Size * 0.5f;
				const FVector2D Half = C - FVector2D(Margin + 40.0f, Margin + 120.0f);
				const float T = FMath::Min(Half.X / FMath::Max(FMath::Abs(Dir.X), 0.001f), Half.Y / FMath::Max(FMath::Abs(Dir.Y), 0.001f));
				if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(A->Slot))
				{
					S->SetPosition(C + Dir * T);
				}
				A->SetRenderTransformAngle(FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)));
				bShow = true;
			}
		}
		const float Pulse = 0.75f + 0.25f * FMath::Sin(GetWorld()->GetTimeSeconds() * 6.0f);
		A->SetRenderOpacity(FactoryKitStyle::EaseTo(A->GetRenderOpacity(), bShow ? Pulse : 0.0f, GetWorld()->GetDeltaSeconds(), 0.2f));
	}
}

void UFPHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	// HUD timers run on the game clock (2.10).
	const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : InDeltaTime;
	const IFPMatchInfo* M = GetWorld() ? Cast<IFPMatchInfo>(GetWorld()->GetAuthGameMode()) : nullptr;
	APlayerController* PC = GetOwningPlayer();
	const IFPGooseInfo* G = PC ? Cast<IFPGooseInfo>(PC->GetPawn()) : nullptr;
	const UFactoryKitSettings* KS = UFactoryKitSettings::Get();
	const bool bShowPlates = bPlaying && (LastState == EFPMatchState::Active || LastState == EFPMatchState::Ready);
	TickWorldLabels(PC, M);
	const float PlateA = FactoryKitStyle::EaseTo(LeftPlate->GetRenderOpacity(), bShowPlates ? 1.0f : 0.0f, Dt, 0.25f);
	LeftPlate->SetRenderOpacity(PlateA);
	RightPlate->SetRenderOpacity(PlateA);
	KeyFlashLeft -= Dt;
	KeyFlashGlow = FMath::Max(0.0f, KeyFlashGlow - Dt * 2.5f);
	KeyFlashPlate->SetRenderOpacity(FactoryKitStyle::EaseTo(KeyFlashPlate->GetRenderOpacity(), KeyFlashLeft > 0.0f && bShowPlates ? 1.0f : 0.0f, Dt, 0.15f));
	KeyFlashCap->SetColorAndOpacity(FMath::Lerp(FLinearColor::White, Col(AmberHex), KeyFlashGlow));
	KeyFlashPlate->SetRenderTranslation(FVector2D(0.0f, 2.0f * KeyFlashGlow));   // the cap presses down a touch
	if (!bAreaLogged && PlateA > 0.99f && KeyFlashPlate->GetRenderOpacity() > 0.99f)   // measured with the key flash showing (the largest case)
	{
		// RULES §7: HUD <= 8 % of the frame, measured once and logged (slate units = 1080p pixels at DPI scale 1).
		bAreaLogged = true;
		const FVector2D L = LeftPlate->GetDesiredSize(), R = RightPlate->GetDesiredSize(), Cp = KeyFlashPlate->GetDesiredSize();
		const float Area = (L.X * L.Y + R.X * R.Y + Cp.X * Cp.Y) / (1920.0f * 1080.0f) * 100.0f;
		UE_LOG(LogFP, Display, TEXT("[FP] HUD area %.1f%% (left %.0fx%.0f right %.0fx%.0f keyflash %.0fx%.0f)"), Area, L.X, L.Y, R.X, R.Y, Cp.X, Cp.Y);
	}
	if (M)
	{
		const UFPMatchConfig* C = M->FP_Config();
		NestCount->SetText(FText::FromString(FString::Printf(TEXT("%d/3"), M->FP_NestsFree())));
		const float T = GetWorld()->GetTimeSeconds();
		for (int32 I = 0; I < Eggs.Num(); ++I)
		{
			const float F = M->FP_NestFence(I);
			const bool bFenced = F >= 100.0f;
			Eggs[I]->SetColorAndOpacity(bFenced ? Col(TEXT("8E8A80"), 0.6f) : Col(Cream));
			// Six fence segments per nest light amber as the fence rises; past half they turn hi-vis and the newest pulses.
			const int32 Lit = FMath::Clamp(FMath::CeilToInt(F / 100.0f * 6.0f - 0.01f), 0, 6);
			for (int32 K = 0; K < 6; ++K)
			{
				UImage* S = NestSegs.IsValidIndex(I * 6 + K) ? NestSegs[I * 6 + K].Get() : nullptr;
				if (!S) { continue; }
				const bool bOn = K < Lit;
				const bool bHot = bFenced || F > 50.0f;
				const float Pulse = (bOn && K == Lit - 1 && !bFenced && F > 50.0f) ? 0.65f + 0.35f * FMath::Sin(T * 7.0f) : 1.0f;
				S->SetColorAndOpacity(bOn ? Col(bHot ? Danger : AmberHex, Pulse) : Col(SegOffHex));
			}
		}
		AgendaFill->SetRenderScale(FVector2D(FMath::Clamp(M->FP_Agenda() / FMath::Max(C->RoundSeconds, 1.0f), 0.0f, 1.0f), 1.0f));
		const int32 Left = FMath::CeilToInt(M->FP_AgendaLeft());
		Clock->SetText(FText::FromString(FString::Printf(TEXT("%d:%02d"), Left / 60, Left % 60)));
		Clock->SetColorAndOpacity(FSlateColor(Left <= 10 && LastState == EFPMatchState::Active ? Col(Danger) : KS->TextColor));
		for (int32 K = 0; K < 3; ++K)
		{
			const EFPDefenceKind Kind = (EFPDefenceKind)K;
			const bool bUnlocked = M->FP_IsUnlocked(Kind);
			const int32 Cost = C->Defence(Kind).Cost;
			const bool bAfford = G && G->FP_Bread() >= Cost;
			SlotCosts[K]->SetText(FText::AsNumber(Cost));
			// Readable in every state: affordable = cream icon + amber cost; short of bread = grey cost; locked = dimmed
			// tile content (never below 0.55, so the tool still reads).
			const float A = !bUnlocked ? 0.55f : 1.0f;
			SlotIcons[K]->SetRenderOpacity(A);
			SlotCosts[K]->SetRenderOpacity(A);
			SlotIcons[K]->SetColorAndOpacity(bUnlocked && bAfford ? Col(Cream) : Col(LabelHex));
			SlotCosts[K]->SetColorAndOpacity(FSlateColor(bUnlocked && bAfford ? Col(AmberHex) : Col(LabelHex)));
			const bool bSel = G && G->FP_Selected() == Kind && bUnlocked;
			SlotLines[K]->SetRenderOpacity(bSel ? (DeniedPulse > 0.0f ? 0.4f + 0.6f * FMath::Abs(FMath::Sin(T * 20.0f)) : 1.0f) : 0.0f);
			SlotLines[K]->SetColorAndOpacity(DeniedPulse > 0.0f && bSel ? Col(Danger) : Col(AmberHex));
		}
		if (G)
		{
			BreadShown = G->FP_Bread();
			BreadText->SetText(FText::AsNumber(BreadShown));
		}
	}
	BreadPulse = FMath::Max(0.0f, BreadPulse - Dt * 4.0f);
	BreadText->SetRenderScale(FVector2D(1.0f + 0.2f * BreadPulse));
	BreadText->SetRenderTransformPivot(FVector2D(1.0f, 0.5f));
	DeniedPulse = FMath::Max(0.0f, DeniedPulse - Dt);
	PromptLeft = FMath::Max(0.0f, PromptLeft - Dt);
	PromptBox->SetRenderOpacity(FactoryKitStyle::EaseTo(PromptBox->GetRenderOpacity(), PromptLeft > 0.0f && bShowPlates ? 1.0f : 0.0f, Dt, 0.2f));
	BannerAge += Dt;
	const float BannerA = BannerAge < 0.25f ? BannerAge / 0.25f : BannerAge < 2.6f ? 1.0f : FMath::Max(0.0f, 1.0f - (BannerAge - 2.6f) / 0.4f);
	BannerPlate->SetRenderOpacity(bShowPlates ? BannerA : 0.0f);
	BannerPlate->SetRenderTranslation(FVector2D(0.0f, -10.0f * (1.0f - FMath::Clamp(BannerAge / 0.25f, 0.0f, 1.0f))));
	CountdownAge += Dt;
	CountdownText->SetRenderOpacity(FMath::Clamp(1.0f - (CountdownAge - 0.55f) / 0.35f, 0.0f, 1.0f));
	CountdownText->SetRenderScale(FVector2D(1.0f + 0.25f * FMath::Max(0.0f, 0.2f - CountdownAge) / 0.2f));
	FlashLevel = FMath::Max(0.0f, FlashLevel - Dt * 2.2f);
	for (UImage* V : Vignette)
	{
		V->SetColorAndOpacity(Col(Danger, 0.09f * FlashLevel));
	}
	for (FPop& P : Pops)
	{
		P.Age += Dt;
		FVector2D Screen;
		if (P.Age < 1.1f && PC && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, P.World + FVector(0, 0, 80.0f * P.Age), Screen, false))
		{
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(P.Box->Slot))
			{
				S->SetPosition(Screen);
			}
			P.Box->SetRenderOpacity(FMath::Clamp((1.1f - P.Age) / 0.3f, 0.0f, 1.0f));
		}
		else
		{
			P.Box->SetRenderOpacity(0.0f);
		}
	}
	TickArrows();
	if (EndAge >= 0.0f)
	{
		EndAge += Dt;
		// The notice lands as the camera pulls back. D91: after 0.8 s (was 1.6) with a 0.3 s fade, so the film holds it >= 4 s.
		const float A = FMath::Clamp((EndAge - 0.8f) / 0.3f, 0.0f, 1.0f);
		EndCard->SetVisibility(A > 0.0f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		EndCard->SetRenderOpacity(A);
		EndCard->SetRenderTranslation(FVector2D(0.0f, 24.0f * (1.0f - A)));
	}
	else
	{
		EndCard->SetRenderOpacity(0.0f);
		EndCard->SetVisibility(ESlateVisibility::Collapsed);
	}
}

#undef LOCTEXT_NAMESPACE

void UFPHUDWidget::TickWorldLabels(APlayerController* PC, const IFPMatchInfo* M)
{
	// World name boards only in play, only when the whole label sits inside the safe frame and clear of the corner plates
	// (no clipped "The Reedbe", nothing running under the HUD).
	if (!PC || !GetWorld())
	{
		return;
	}
	int32 VW = 0, VH = 0;
	PC->GetViewportSize(VW, VH);
	const float Scale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), 0.01f);
	const bool bPlay = M && M->FP_State() == EFPMatchState::Active;
	const float PlateRight = (Margin + PlateW + 24.0f) * Scale;
	const float PlateBottom = (Margin + 150.0f) * Scale;
	// Every world label (nest names and gate boards) follows the same rule.
	// The label list is gathered once (the park and nests are built at start), not every frame.
	if (LabelCache.Num() == 0 && LabelScanLeft <= 0.0f)
	{
		LabelScanLeft = 1.0f;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			TInlineComponentArray<UTextRenderComponent*> Found(*It);
			for (UTextRenderComponent* F : Found)
			{
				LabelCache.Add(F);
			}
		}
	}
	LabelScanLeft -= GetWorld()->GetDeltaSeconds();
	for (const TWeakObjectPtr<UTextRenderComponent>& W : LabelCache)
	{
		UTextRenderComponent* T = W.Get();
		if (!T)
		{
			continue;
		}
		// Nest names only in play; gate boards keep their names in any state, as long as they sit fully in frame.
		const bool bNestLabel = T->GetOwner() && T->GetOwner()->ActorHasTag(TEXT("FP.Nest"));
		bool bShow = (bPlay || !bNestLabel) && VW > 0;
		// A nest name now sits on a physical board (D62): in play it is part of the world, never popped by the frame test.
		if (bShow && !bNestLabel)
		{
			const FBox B = T->Bounds.GetBox();
			FVector2D Lo(1.0e9f, 1.0e9f), Hi(-1.0e9f, -1.0e9f);
			for (int32 C = 0; C < 8 && bShow; ++C)
			{
				const FVector P((C & 1) ? B.Max.X : B.Min.X, (C & 2) ? B.Max.Y : B.Min.Y, (C & 4) ? B.Max.Z : B.Min.Z);
				FVector2D S2;
				if (!PC->ProjectWorldLocationToScreen(P, S2))
				{
					bShow = false;
					break;
				}
				Lo = FVector2D(FMath::Min(Lo.X, S2.X), FMath::Min(Lo.Y, S2.Y));
				Hi = FVector2D(FMath::Max(Hi.X, S2.X), FMath::Max(Hi.Y, S2.Y));
			}
			const float Safe = 0.04f;
			bShow = bShow && Lo.X > VW * Safe && Hi.X < VW * (1.0f - Safe) && Lo.Y > VH * Safe && Hi.Y < VH * (1.0f - Safe);
			const bool bUnderLeft = Lo.X < PlateRight && Lo.Y < PlateBottom;
			const bool bUnderRight = Hi.X > VW - PlateRight && Lo.Y < PlateBottom;
			bShow = bShow && !bUnderLeft && !bUnderRight;
		}
		T->SetHiddenInGame(!bShow, true);
	}
}
