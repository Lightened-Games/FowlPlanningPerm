// FactoryQA UI layout check. See header.

#include "FactoryUILayoutMonitor.h"
#include "FactoryQAPaths.h"
#include "Components/TextBlock.h"
#include "Components/PanelWidget.h"
#include "Blueprint/UserWidget.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SViewport.h"

bool UFactoryUILayoutMonitor::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && (W->WorldType == EWorldType::Game || W->WorldType == EWorldType::PIE)
		&& (FParse::Param(FCommandLine::Get(), TEXT("FactoryQA")) || FParse::Param(FCommandLine::Get(), TEXT("UILayoutLog")));
}

TStatId UFactoryUILayoutMonitor::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFactoryUILayoutMonitor, STATGROUP_Tickables);
}

void UFactoryUILayoutMonitor::Deinitialize()
{
	if (Samples > 0) { WriteReport(); }
	Super::Deinitialize();
}

void UFactoryUILayoutMonitor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Elapsed += DeltaTime;
	SinceSample += DeltaTime;
	SinceWrite += DeltaTime;
	if (Elapsed >= WarmupSeconds && SinceSample >= SampleSeconds)
	{
		const float Step = SinceSample;
		SinceSample = 0.0f;
		SeenThisSample.Reset();
		Sample();
		// Anything not seen this sample resets its hold timer.
		for (TPair<FString, FEvent>& P : Events)
		{
			if (!SeenThisSample.Contains(P.Key)) { P.Value.Held = 0.0f; }
			else { P.Value.Held += Step; }
		}
	}
	if (SinceWrite >= 15.0f) { SinceWrite = 0.0f; WriteReport(); }
}

void UFactoryUILayoutMonitor::Track(const FString& Kind, const FString& What, float Hold, bool bNow)
{
	if (!bNow) { return; }
	const FString Key = Kind + TEXT("|") + What;
	FEvent& E = Events.FindOrAdd(Key);
	if (E.Samples++ == 0) { E.Kind = Kind; E.What = What; E.First = Elapsed; }
	SeenThisSample.Add(Key);
	if (!E.bReported && E.Held >= Hold)
	{
		E.bReported = true;
		UE_LOG(LogTemp, Display, TEXT("[FactoryQA] UI-LAYOUT %s: %s (t=%.1fs)"), *Kind, *What, Elapsed);
	}
}

bool UFactoryUILayoutMonitor::HeroBox(FBox2D& Out, float Scale) const
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const ACharacter* C = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	if (!C || !PC->PlayerCameraManager) { return false; }
	const float HH = C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float R = C->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FVector Right = PC->PlayerCameraManager->GetCameraRotation().RotateVector(FVector::RightVector);
	const FVector Base = C->GetActorLocation();
	FBox2D B(ForceInit);
	for (const FVector& P : { Base + FVector(0, 0, HH) + Right * R, Base + FVector(0, 0, HH) - Right * R, Base - FVector(0, 0, HH) + Right * R, Base - FVector(0, 0, HH) - Right * R })
	{
		FVector2D S;
		if (!PC->ProjectWorldLocationToScreen(P, S, true)) { return false; }
		B += S / Scale;
	}
	const float Shrink = (B.Max.X - B.Min.X) * HeroBoxShrink * 0.5f;
	B.Min.X += Shrink; B.Max.X -= Shrink;
	Out = B;
	return B.GetArea() > 1.0f;
}

void UFactoryUILayoutMonitor::Sample()
{
	UGameViewportClient* GVC = GetWorld()->GetGameViewport();
	if (!GVC || !GVC->GetGameViewportWidget().IsValid()) { return; }
	FVector2D ViewPx;
	GVC->GetViewportSize(ViewPx);
	if (ViewPx.Y < 10.0f) { return; }
	const float Scale = ViewPx.Y / 1080.0f; // viewport px per 1080p px
	const FGeometry ViewGeo = GVC->GetGameViewportWidget()->GetCachedGeometry();
	const FVector2D Local = ViewGeo.GetLocalSize();
	if (Local.X < 1.0f) { return; }
	const FVector2D PxPerLocal = ViewPx / Local;
	++Samples;

	TArray<FTextBox> Boxes;
	for (TObjectIterator<UTextBlock> It; It; ++It)
	{
		UTextBlock* T = *It;
		if (!IsValid(T) || T->GetWorld() != GetWorld() || !T->GetCachedWidget().IsValid() || !T->IsVisible() || T->GetText().IsEmptyOrWhitespace())
		{
			continue;
		}
		// Effective opacity: this widget and every parent.
		float Opacity = T->GetRenderOpacity();
		for (const UWidget* P = T->GetParent(); P; P = P->GetParent())
		{
			Opacity *= P->GetRenderOpacity();
			if (!P->IsVisible()) { Opacity = 0.0f; break; }
		}
		// A widget is only on screen if every user widget that owns it is visible too (a collapsed HUD keeps stale geometry).
		for (const UUserWidget* U = T->GetTypedOuter<UUserWidget>(); U && Opacity > 0.0f; U = U->GetTypedOuter<UUserWidget>())
		{
			if (!U->IsVisible() || !U->GetCachedWidget().IsValid()) { Opacity = 0.0f; }
			else { Opacity *= U->GetRenderOpacity(); }
		}
		if (Opacity < 0.15f) { continue; }
		const FGeometry G = T->GetCachedGeometry();
		const FVector2D A = ViewGeo.AbsoluteToLocal(G.GetAbsolutePosition()) * PxPerLocal / Scale;
		const FVector2D Sz = G.GetAbsoluteSize() / ViewGeo.GetAccumulatedLayoutTransform().GetScale() * PxPerLocal / Scale;
		if (Sz.X < 2.0f || Sz.Y < 2.0f) { continue; }
		FTextBox Box;
		Box.Name = T->GetName();
		Box.Text = T->GetText().ToString().Left(24).Replace(TEXT("\n"), TEXT(" "));
		Box.Box = FBox2D(A, A + Sz);
		// Slate font sizes are points at 96 DPI: px = size * 96/72, then the same layout scale as the box.
		Box.FontPx = T->GetFont().Size * (96.0f / 72.0f) * (G.GetAccumulatedLayoutTransform().GetScale() / ViewGeo.GetAccumulatedLayoutTransform().GetScale()) * PxPerLocal.Y / Scale;
		Boxes.Add(Box);
	}

	FBox2D Hero(ForceInit);
	const bool bHero = HeroBox(Hero, Scale);
	const float W = 1080.0f * ViewPx.X / ViewPx.Y;
	for (int32 i = 0; i < Boxes.Num(); ++i)
	{
		const FTextBox& B = Boxes[i];
		const FString Who = FString::Printf(TEXT("%s \"%s\""), *B.Name, *B.Text);
		Track(TEXT("small-text"), FString::Printf(TEXT("%s %.0f px"), *Who, B.FontPx), HoldSeconds, B.FontPx < MinTextPx);
		const bool bOut = B.Box.Min.X < SafeMarginPx || B.Box.Min.Y < SafeMarginPx || B.Box.Max.X > W - SafeMarginPx || B.Box.Max.Y > 1080.0f - SafeMarginPx;
		Track(TEXT("margin"), Who, HoldSeconds, bOut);
		Track(TEXT("on-hero"), Who, HeroHoldSeconds, bHero && B.Box.ShiftBy(FVector2D::ZeroVector).Intersect(Hero));
		for (int32 j = i + 1; j < Boxes.Num(); ++j)
		{
			FBox2D A = B.Box; A.Min += FVector2D(2.0f); A.Max -= FVector2D(2.0f);
			FBox2D C = Boxes[j].Box; C.Min += FVector2D(2.0f); C.Max -= FVector2D(2.0f);
			Track(TEXT("overlap"), FString::Printf(TEXT("%s x %s \"%s\""), *Who, *Boxes[j].Name, *Boxes[j].Text), HoldSeconds, A.Intersect(C));
		}
	}
}

void UFactoryUILayoutMonitor::WriteReport()
{
	TMap<FString, int32> Count;
	FString Lines, J;
	for (const TPair<FString, FEvent>& P : Events)
	{
		if (!P.Value.bReported) { continue; }
		Count.FindOrAdd(P.Value.Kind)++;
		Lines += FString::Printf(TEXT("  [%s] t=%.1fs %s\n"), *P.Value.Kind, P.Value.First, *P.Value.What);
		J += FString::Printf(TEXT("%s{\"kind\":\"%s\",\"what\":\"%s\",\"first\":%.1f}"), J.IsEmpty() ? TEXT("") : TEXT(","), *P.Value.Kind, *P.Value.What.Replace(TEXT("\""), TEXT("'")), P.Value.First);
	}
	const int32 Fails = Count.FindRef(TEXT("overlap")) + Count.FindRef(TEXT("on-hero"));
	const FString Head = FString::Printf(TEXT("UI-LAYOUT: %s  overlap=%d on-hero=%d | warnings: small-text=%d margin=%d (min %.0f px, safe %.0f px, provisional) | %d samples\n"),
		Fails == 0 ? TEXT("PASS") : TEXT("FAIL"), Count.FindRef(TEXT("overlap")), Count.FindRef(TEXT("on-hero")), Count.FindRef(TEXT("small-text")), Count.FindRef(TEXT("margin")), MinTextPx, SafeMarginPx, Samples);
	const FString Dir = FactoryQAPaths::OutDir();
	IFileManager::Get().MakeDirectory(*Dir, true);
	FFileHelper::SaveStringToFile(Head + Lines, *FPaths::Combine(Dir, TEXT("ui_layout.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"pass\":%s,\"events\":[%s]}"), Fails == 0 ? TEXT("true") : TEXT("false"), *J), *FPaths::Combine(Dir, TEXT("ui_layout.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
