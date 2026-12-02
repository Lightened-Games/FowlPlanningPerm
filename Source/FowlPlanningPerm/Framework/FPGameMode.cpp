// Copyright Fowl Planning Permission. All Rights Reserved.

#include "Framework/FPGameMode.h"
#include "Framework/FPPlayerController.h"
#include "Framework/FPEventSubsystem.h"
#include "Framework/FPAutoplayComponent.h"
#include "Player/FPGoose.h"
#include "World/FPLaneGraph.h"
#include "World/FPNest.h"
#include "FactoryQA/FPFootLogSubsystem.h"
#include "Components/TextRenderComponent.h"
#include "World/FPVisitor.h"
#include "World/FPDefence.h"
#include "Data/FPMatchConfig.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/DataTable.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformMisc.h"
#include "UnrealClient.h"
#include "EngineUtils.h"
#include "FowlPlanningPerm.h"
#include "FactoryKit/FactoryFlowSubsystem.h"
#include "FactoryKit/FactoryKitSettings.h"

#define LOCTEXT_NAMESPACE "FP"

namespace
{
	int32 GMatchesPlayed = 0;
}

AFPGameMode::AFPGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AFPGoose::StaticClass();
	PlayerControllerClass = AFPPlayerController::StaticClass();
	ConfigAsset = TSoftObjectPtr<UFPMatchConfig>(FSoftObjectPath(TEXT("/Game/FP/Data/DA_FP_Match.DA_FP_Match")));
}

const UFPMatchConfig* AFPGameMode::FP_Config() const
{
	return Config ? Config.Get() : GetDefault<UFPMatchConfig>();
}

float AFPGameMode::FP_AgendaLeft() const
{
	return FMath::Max(0.0f, FP_Config()->RoundSeconds - Agenda);
}

AFPNest* AFPGameMode::Nest(int32 Index) const
{
	for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
	{
		if (It->GetIndex() == Index)
		{
			return *It;
		}
	}
	return nullptr;
}

int32 AFPGameMode::FP_NestsFree() const
{
	int32 N = 0;
	int32 Total = 0;
	for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
	{
		++Total;
		N += It->IsFenced() ? 0 : 1;
	}
	return Total > 0 ? N : 3;
}

float AFPGameMode::FP_NestFence(int32 Index) const
{
	const AFPNest* N = Nest(Index);
	return N ? N->GetFence() : 0.0f;
}

bool AFPGameMode::FP_IsUnlocked(EFPDefenceKind Kind) const
{
	return Agenda >= FP_Config()->Defence(Kind).UnlockAt;
}

void AFPGameMode::FP_CountStat(FName Stat, int32 Amount)
{
	if (State != EFPMatchState::Active)
	{
		return;
	}
	if (Stat == TEXT("Bread")) { Stats.BreadEarned += Amount; }
	else if (Stat == TEXT("Honks")) { Stats.Honks += Amount; }
	else if (Stat == TEXT("Shooed")) { Stats.Shooed += Amount; }
	else if (Stat == TEXT("Lost")) { Stats.StructuresLost += Amount; }
	else if (Stat == TEXT("Placed")) { Stats.Placed += Amount; }
}

void AFPGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	// Load the config before any actor's BeginPlay (the park and lane graph read its tables).
	Config = ConfigAsset.LoadSynchronous();
}

void AFPGameMode::BeginPlay()
{
	Super::BeginPlay();
	if (!Config)
	{
		Config = ConfigAsset.LoadSynchronous();
	}
	if (!Config)
	{
		UE_LOG(LogFP, Error, TEXT("[FP] Match config %s missing; using defaults"), *ConfigAsset.ToString());
	}
	const UFPMatchConfig* C = FP_Config();
	if (AWorldSettings* WS = GetWorldSettings())
	{
		WS->KillZ = C->KillZ;
	}
	int32 Seed = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("FPSeed="), Seed))
	{
		FMath::RandInit(Seed + GMatchesPlayed);
	}
	bShowcase = FParse::Param(FCommandLine::Get(), TEXT("FPShowcase"));
	FString Shots;
	if (FParse::Value(FCommandLine::Get(), TEXT("FPShots="), Shots, false))
	{
		TArray<FString> Parts;
		Shots.Replace(TEXT("\""), TEXT("")).ParseIntoArray(Parts, TEXT(","));
		for (const FString& P : Parts)
		{
			ShotTimes.Add(FCString::Atof(*P));
		}
		ShotTimes.Sort();
	}
	bExitAfter = FParse::Param(FCommandLine::Get(), TEXT("FPExit")) || FParse::Param(FCommandLine::Get(), TEXT("autoplayexit"));
	// The agenda's wave table (the showcase has its own, same rules on a 48 s meeting; D10).
	const UDataTable* Table = bShowcase && C->ShowcaseWaves ? C->ShowcaseWaves.Get() : C->Waves.Get();
	if (Table)
	{
		Table->ForeachRow<FFPWaveRow>(TEXT("FPWaves"), [this](const FName&, const FFPWaveRow& R) { WaveRows.Add(R); });
		WaveRows.Sort([](const FFPWaveRow& A, const FFPWaveRow& B) { return A.AtSeconds < B.AtSeconds; });
	}
	UnlockAnnounced.Init(false, 3);
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnNestFenced.AddDynamic(this, &AFPGameMode::HandleNestFenced);
		E->OnCrumbsDropped.AddDynamic(this, &AFPGameMode::HandleCrumbs);
		E->OnDefencePlaced.AddDynamic(this, &AFPGameMode::HandlePlaced);
		E->OnDefenceLost.AddDynamic(this, &AFPGameMode::HandleLost);
		E->OnHonk.AddDynamic(this, &AFPGameMode::HandleHonk);
		E->OnQueueDing.AddDynamic(this, &AFPGameMode::HandleQueue);
		E->OnSprinkler.AddDynamic(this, &AFPGameMode::HandleSprinkler);
		E->OnNestGuarded.AddDynamic(this, &AFPGameMode::HandleGuarded);
		E->OnSwanStunned.AddDynamic(this, &AFPGameMode::HandleSwanStunned);
	}
	if (GEngine)
	{
		GEngine->Exec(GetWorld(), TEXT("DisableAllScreenMessages"));
	}
	CheckCommandLineAutoplay();
	SetState(EFPMatchState::Ready);
	UE_LOG(LogFP, Log, TEXT("[FP] Match %d ready: %.0f s agenda, %d wave rows, autoplay=%d showcase=%d"), GMatchesPlayed + 1, C->RoundSeconds, WaveRows.Num(), bAutoplayActive ? 1 : 0, bShowcase ? 1 : 0);
}

void AFPGameMode::CheckCommandLineAutoplay()
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("autoplay")))
	{
		return;
	}
	UE_LOG(LogFP, Warning, TEXT("Autoplay mode requested via command line."));
	bAutoplayActive = true;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		UFPAutoplayComponent* Bot = PC->FindComponentByClass<UFPAutoplayComponent>();
		if (!Bot)
		{
			Bot = NewObject<UFPAutoplayComponent>(PC, TEXT("Autoplay"));
			Bot->RegisterComponent();
		}
		Bot->Activate(true);
	}
}

void AFPGameMode::SetState(EFPMatchState NewState, EFPDefeatReason NewReason)
{
	State = NewState;
	Reason = NewReason;
	StateTime = 0.0f;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	IFPPlayerInput* Avatar = PC ? Cast<IFPPlayerInput>(PC->GetPawn()) : nullptr;
	if (Avatar)
	{
		Avatar->FP_SetLocked(NewState != EFPMatchState::Active);
		if (NewState == EFPMatchState::Victory || NewState == EFPMatchState::Defeat)
		{
			if (UFPFootLogSubsystem* FL = GetWorld()->GetSubsystem<UFPFootLogSubsystem>())
			{
				FL->Report();
			}
			// The meeting is adjourned: visitors disperse home (no crowd parked beside the ending), no bread dropped.
			for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			{
				if (IFPScareable* Sc = Cast<IFPScareable>(*It))
				{
					Sc->FP_LeaveMeeting();
				}
			}
			// The ending frames the goose: no world labels drawn over it (recurring miss: text over the hero).
			for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
			{
				if (It->NameBoard)
				{
					It->NameBoard->SetHiddenInGame(true);
				}
			}
			Avatar->FP_Celebrate(NewState == EFPMatchState::Victory);
		}
	}
	for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
	{
		It->SetLive(NewState == EFPMatchState::Active);
	}
	Timeline.Add(FString::Printf(TEXT("{\"t\":%.2f,\"state\":%d}"), Elapsed, (int32)NewState));
	if (NewState == EFPMatchState::Victory || NewState == EFPMatchState::Defeat)
	{
		// Final numbers first: the end notice reads them when the state is broadcast.
		Stats.NestsFree = FP_NestsFree();
		Stats.FinishTime = Elapsed;
	}
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnMatchState.Broadcast(State, Reason);
		if (NewState == EFPMatchState::Active)
		{
			E->OnBanner.Broadcast(LOCTEXT("BannerStart", "SAVE THE NESTS"), LOCTEXT("BannerStartSub", "Keep one island unfenced until the meeting ends."));
		}
	}
	if (NewState == EFPMatchState::Victory || NewState == EFPMatchState::Defeat)
	{
		Stats.NestsFree = FP_NestsFree();
		Stats.FinishTime = Elapsed;
		UE_LOG(LogFP, Log, TEXT("[FP] Match ended: %s (%s) t=%.1f agenda=%.1f nestsFree=%d fences=%.0f/%.0f/%.0f bread=%d honks=%d shooed=%d placed=%d lost=%d"),
			NewState == EFPMatchState::Victory ? TEXT("VICTORY") : TEXT("DEFEAT"), NewReason == EFPDefeatReason::AllFenced ? TEXT("all fenced") : TEXT("adjourned"),
			Elapsed, Agenda, Stats.NestsFree, FP_NestFence(0), FP_NestFence(1), FP_NestFence(2), Stats.BreadEarned, Stats.Honks, Stats.Shooed, Stats.Placed, Stats.StructuresLost);
		++GMatchesPlayed;
		WriteTelemetry();
		EndClock = 0.0f;
		if (UFactoryFlowSubsystem* Flow = UFactoryFlowSubsystem::Get(this))
		{
			Flow->PlayEnding(NewState == EFPMatchState::Victory, PC ? PC->GetPawn() : nullptr);
		}
	}
}

void AFPGameMode::FP_RequestRestart()
{
	if (State == EFPMatchState::Victory || State == EFPMatchState::Defeat)
	{
		UE_LOG(LogFP, Log, TEXT("[FP] Restart"));
		ReloadForRestart();
	}
}

void AFPGameMode::ReloadForRestart()
{
	if (UFactoryFlowSubsystem* Flow = UFactoryFlowSubsystem::Get(this))
	{
		Flow->MarkRestart();
	}
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this, true)), true);
}

void AFPGameMode::HandleFlowStart()
{
	UE_LOG(LogFP, Log, TEXT("[FP] Flow start: countdown"));
	bWaitingForFlow = false;
	StateTime = 0.0f;
	CountdownShown = -1;
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnMatchState.Broadcast(State, Reason);
	}
}

void AFPGameMode::Beat(const TCHAR* Name)
{
	if (!BeatsLogged.Contains(FName(Name)))
	{
		BeatsLogged.Add(FName(Name));
		// Film session: these give the showcase coverage timestamps (2.5.4) without screenshot sweeps.
		UE_LOG(LogFP, Log, TEXT("[FP] Beat %s play=%.1f agenda=%.1f"), Name, Elapsed, Agenda);
	}
}

FVector AFPGameMode::GateLocation(FName Gate) const
{
	const AFPLaneGraph* G = AFPLaneGraph::Get(this);
	const int32 N = G ? G->FindNode(Gate) : INDEX_NONE;
	return N != INDEX_NONE ? G->Nodes()[N].Location : FVector::ZeroVector;
}

void AFPGameMode::HandleNestFenced(int32 Index, float Fence, FVector Location)
{
	Beat(TEXT("NestFenced"));
	Timeline.Add(FString::Printf(TEXT("{\"t\":%.2f,\"fenced\":%d}"), Elapsed, Index));
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		const AFPNest* N = Nest(Index);
		E->OnBanner.Broadcast(LOCTEXT("Fenced", "NEST FENCED"), N ? N->GetNestName() : FText::GetEmpty());
	}
}

void AFPGameMode::HandleCrumbs(FVector Location, float Count)
{
	Beat(TEXT("Bread"));
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->PromptOnce(TEXT("Collect"), LOCTEXT("PromptCollect", "WADDLE OVER THE BREAD"), Location);
	}
}

void AFPGameMode::HandlePlaced(EFPDefenceKind Kind, FVector Location)
{
	Beat(Kind == EFPDefenceKind::Screen ? TEXT("PlaceScreen") : Kind == EFPDefenceKind::Sign ? TEXT("PlaceSign") : TEXT("PlaceSprinkler"));
}

void AFPGameMode::HandleLost(EFPDefenceKind Kind, EFPLossReason Why, FVector Location)
{
	switch (Why)
	{
	case EFPLossReason::Torn: Beat(TEXT("TearUp")); break;
	case EFPLossReason::Flooded: Beat(TEXT("SignFlooded")); break;
	case EFPLossReason::Swan: Beat(TEXT("SwanRemoved")); break;
	case EFPLossReason::Dismantled: Beat(TEXT("ScreenDismantled")); break;
	default: break;
	}
}

void AFPGameMode::HandleHonk(FVector Location, FVector Forward, int32 Scared)
{
	Beat(TEXT("Honk"));
	if (Scared >= 3)
	{
		Beat(TEXT("BigHonk"));
	}
}

void AFPGameMode::HandleQueue(FVector Location, float Done)
{
	Beat(TEXT("Queue"));
	int32 Queued = 0;
	for (TActorIterator<AFPVisitor> It(GetWorld()); It; ++It)
	{
		Queued += (It->GetState() == EFPVisitorState::Approval && FVector::Dist2D(It->GetActorLocation(), Location) < 700.0f) ? 1 : 0;
	}
	if (Queued >= 2)
	{
		if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
		{
			E->PromptOnce(TEXT("HonkQueue"), LOCTEXT("PromptQueue", "HONK THE QUEUE"), Location);
		}
	}
}

void AFPGameMode::HandleSprinkler(FVector Location, float Flooded)
{
	Beat(TEXT("Sprinkler"));
}

void AFPGameMode::HandleSwanStunned(FVector Location, float Seconds)
{
	Beat(TEXT("SwanHonked"));
}

void AFPGameMode::HandleGuarded(int32 Index, float Fence, FVector Location)
{
	if (Fence >= 70.0f)
	{
		Beat(TEXT("NearLossGuard"));
	}
}

void AFPGameMode::Step(int32 Index)
{
	const UFPMatchConfig* C = FP_Config();
	UFPEventSubsystem* E = UFPEventSubsystem::Get(this);
	AFPLaneGraph* G = AFPLaneGraph::Get(this);
	Timeline.Add(FString::Printf(TEXT("{\"t\":%.2f,\"step\":%d}"), Elapsed, Index));
	UE_LOG(LogFP, Log, TEXT("[FP] Step %d at play=%.1f agenda=%.1f nestsFree=%d"), Index, Elapsed, Agenda, FP_NestsFree());
	if (E)
	{
		E->OnStep.Broadcast(Index, Agenda);
	}
	switch (Index)
	{
	case 1:
		if (E) { E->OnBanner.Broadcast(LOCTEXT("Step1", "CONSULTATION OPEN"), LOCTEXT("Step1Sub", "Signs make them queue.")); }
		break;
	case 2:
	{
		Phase = 1;
		if (G) { G->SetPhase(Phase); }
		Beat(TEXT("RouteChange"));
		if (E)
		{
			E->OnBanner.Broadcast(LOCTEXT("Step2", "ROUTE CHANGED"), LOCTEXT("Step2Sub", "The North Gate is shut. Rebuild."));
			E->OnRouteChanged.Broadcast(Phase, GateLocation(TEXT("GateMarquee")));
			int32 Signs = 0;
			for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
			{
				Signs += (!It->IsRemoved() && It->GetKind() == EFPDefenceKind::Sign) ? 1 : 0;
			}
			if (Signs > 0)
			{
				E->PromptOnce(TEXT("TearUp"), LOCTEXT("PromptTear", "BESIDE A SIGN: RIGHT CLICK  +2"), FVector::ZeroVector);
			}
		}
		break;
	}
	case 3:
		SpawnSwan();
		break;
	case 4:
	{
		Phase = 2;
		if (G) { G->SetPhase(Phase); }
		if (E)
		{
			E->OnBanner.Broadcast(LOCTEXT("Step4", "ANY OTHER BUSINESS"), LOCTEXT("Step4Sub", "Hold one island."));
			E->OnRouteChanged.Broadcast(Phase, GateLocation(TEXT("GateNorth")));
			E->PromptOnce(TEXT("Guard"), LOCTEXT("PromptGuard", "STAND ON A NEST"), FVector::ZeroVector);
		}
		break;
	}
	default:
		break;
	}
	(void)C;
}

void AFPGameMode::SpawnSwan()
{
	if (bSwanSpawned)
	{
		return;
	}
	// The swan comes in by the open gate nearest the goose's structures (it has come to inspect them).
	FName Gate = TEXT("GateMarquee");
	{
		FVector Sum = FVector::ZeroVector;
		int32 N = 0;
		for (TActorIterator<AFPDefence> It(GetWorld()); It; ++It)
		{
			if (!It->IsRemoved())
			{
				Sum += It->GetActorLocation();
				++N;
			}
		}
		const AFPLaneGraph* G = AFPLaneGraph::Get(this);
		if (N > 0 && G)
		{
			const FVector Centre = Sum / N;
			float Best = TNumericLimits<float>::Max();
			for (const FName Candidate : { FName(TEXT("GateMarquee")), FName(TEXT("GateCarPark")), FName(TEXT("GateNorth")) })
			{
				const int32 GN = G->FindNode(Candidate);
				if (GN != INDEX_NONE && G->IsGateOpen(GN))
				{
					const float D = FVector::Dist2D(G->Nodes()[GN].Location, Centre);
					if (D < Best)
					{
						Best = D;
						Gate = Candidate;
					}
				}
			}
		}
	}
	const FVector GateLoc = GateLocation(Gate);
	const FVector At = GateLoc - GateLoc.GetSafeNormal2D() * 160.0f + FVector(0.0f, 0.0f, 50.0f);
	const FTransform X(FRotator(0.0f, 180.0f, 0.0f), At);
	AFPVisitor* V = GetWorld()->SpawnActorDeferred<AFPVisitor>(AFPVisitor::StaticClass(), X, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding);
	if (!V)
	{
		return;
	}
	V->Init(EFPVisitorKind::Swan, INDEX_NONE, 0, 0);
	V->FinishSpawning(X);
	if (!IsValid(V))
	{
		return;
	}
	bSwanSpawned = true;
	Beat(TEXT("Swan"));
	if (UFPEventSubsystem* E = UFPEventSubsystem::Get(this))
	{
		E->OnSwanArrived.Broadcast(V->GetActorLocation(), 1.0f);
		E->OnBanner.Broadcast(LOCTEXT("Swan", "THE SWAN HAS ARRIVED"), LOCTEXT("SwanSub", "It removes unauthorised structures."));
		E->PromptOnce(TEXT("Swan"), LOCTEXT("PromptSwan", "HONK THE SWAN AWAY"), V->GetActorLocation(), true);
	}
}

void AFPGameMode::TickWaves()
{
	const AFPLaneGraph* G = AFPLaneGraph::Get(this);
	while (WaveRows.IsValidIndex(NextWave) && Agenda >= WaveRows[NextWave].AtSeconds)
	{
		const FFPWaveRow& R = WaveRows[NextWave++];
		FName Gate = R.Gate;
		const int32 GN = G ? G->FindNode(Gate) : INDEX_NONE;
		if (G && GN != INDEX_NONE && !G->IsGateOpen(GN))
		{
			Gate = TEXT("GateCarPark");
		}
		int32 Target = R.Nest;
		if (Target < 0 || (Nest(Target) && Nest(Target)->IsFenced()))
		{
			// The least-fenced free nest.
			float Best = 101.0f;
			for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
			{
				if (!It->IsFenced() && It->GetFence() < Best)
				{
					Best = It->GetFence();
					Target = It->GetIndex();
				}
			}
		}
		for (int32 I = 0; I < R.Count; ++I)
		{
			FPendingSpawn P;
			P.Gate = Gate;
			P.Nest = Target;
			P.Kind = R.Kind;
			P.Look = LookCounter++;
			Pending.Add(P);
		}
		Timeline.Add(FString::Printf(TEXT("{\"t\":%.2f,\"wave\":\"%s\",\"n\":%d,\"nest\":%d}"), Elapsed, *Gate.ToString(), R.Count, Target));
		if (R.Kind == EFPVisitorKind::Influencer)
		{
			Beat(TEXT("Influencers"));
		}
	}
	SpawnPending();
}

bool AFPGameMode::IsInShot(const FVector& P) const
{
	// Geometric test on the player camera (16:9, 15 % margin) so it gives the same answer with or without a renderer.
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager.Get() : nullptr;
	if (!Cam)
	{
		return false;
	}
	const FVector Local = Cam->GetCameraRotation().UnrotateVector(P - Cam->GetCameraLocation());
	if (Local.X <= 10.0f)
	{
		return false;
	}
	const float TanH = FMath::Tan(FMath::DegreesToRadians(Cam->GetFOVAngle() * 0.5f)) * 1.15f;
	return FMath::Abs(Local.Y / Local.X) < TanH && FMath::Abs(Local.Z / Local.X) < TanH * (9.0f / 16.0f);
}

void AFPGameMode::SpawnPending()
{
	AFPLaneGraph* G = AFPLaneGraph::Get(this);
	if (!G || Pending.Num() == 0)
	{
		return;
	}
	// One spawn per gate per tick, only where the gate mouth is clear (safe spawns, C2 / 2.9 item 3b).
	TSet<FName> UsedGates;
	for (int32 I = 0; I < Pending.Num();)
	{
		FPendingSpawn& P = Pending[I];
		const double Now = GetWorld()->GetTimeSeconds();
		const double* Last = LastGateSpawn.Find(P.Gate);
		if (UsedGates.Contains(P.Gate) || (Last && Now - *Last < SpawnGap))
		{
			++I;
			continue;
		}
		UsedGates.Add(P.Gate);
		LastGateSpawn.Add(P.Gate, Now);
		const int32 GN = G->FindNode(P.Gate);
		if (GN == INDEX_NONE)
		{
			Pending.RemoveAt(I);
			continue;
		}
		const FVector GateLoc = G->Nodes()[GN].Location;
		FVector Out = FVector::ForwardVector;
		if (G->Nodes()[GN].Edges.Num() > 0)
		{
			const FFPLaneEdge& E = G->Edges()[G->Nodes()[GN].Edges[0]];
			Out = (G->Nodes()[E.Other(GN)].Location - GateLoc).GetSafeNormal2D();
		}
		// A wave that starts at a junction inside the park (the showcase does this) walks in from out of shot: back along the
		// lane toward the nearest gate to the first point the camera can't see. It never pops into view (user 2026-11-20).
		int32 StartNode = GN;
		FVector Base = GateLoc;
		if (G->Nodes()[GN].Kind != EFPLaneNodeKind::Gate)
		{
			TArray<int32> Back;
			bool bFound = false;
			if (G->FindPathToGate(GN, Back))
			{
				for (int32 K = 0; K + 1 < Back.Num() && !bFound; ++K)
				{
					const FVector A = G->Nodes()[Back[K]].Location;
					const FVector B = G->Nodes()[Back[K + 1]].Location;
					const int32 Steps = FMath::Max(1, FMath::CeilToInt(FVector::Dist2D(A, B) / 80.0f));
					for (int32 Sx = 1; Sx <= Steps; ++Sx)
					{
						const FVector Pt = FMath::Lerp(A, B, float(Sx) / Steps);
						if (!IsInShot(Pt) && !IsInShot(Pt + FVector(0, 0, 180.0f)))
						{
							StartNode = Back[K];
							Base = Pt;
							Out = (A - Pt).GetSafeNormal2D();
							bFound = true;
							break;
						}
					}
				}
			}
			if (!bFound && Back.Num() > 0)
			{
				// Everything back to the gate is in view: walk in through the gate itself.
				StartNode = Back.Last();
				Base = G->Nodes()[StartNode].Location;
				if (Back.Num() > 1)
				{
					Out = (G->Nodes()[Back[Back.Num() - 2]].Location - Base).GetSafeNormal2D();
				}
			}
		}
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Out);
		const FVector At = Base + Right * 62.0f + FVector(0, 0, 106.0f);
		// Is the mouth clear? (no body within 1.2 spacings)
		bool bClear = true;
		for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
		{
			if (FVector::Dist2D(It->GetActorLocation(), At) < 120.0f)
			{
				bClear = false;
				break;
			}
		}
		if (!bClear)
		{
			if (FParse::Param(FCommandLine::Get(), TEXT("FPDebug")))
			{
				UE_LOG(LogFP, Log, TEXT("[FP] Debug gate mouth busy at %s"), *P.Gate.ToString());
			}
			++I;
			continue;
		}
		const FTransform X(Out.Rotation(), At);
		AFPVisitor* V = GetWorld()->SpawnActorDeferred<AFPVisitor>(AFPVisitor::StaticClass(), X, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding);
		if (V)
		{
			V->Init(P.Kind, StartNode, P.Nest, P.Look);
			V->FinishSpawning(X);
		}
		if (V && IsValid(V))
		{
			UE_LOG(LogFP, Verbose, TEXT("[FP] Spawned %s at %s for nest %d"), *V->GetName(), *P.Gate.ToString(), P.Nest);
			if (FParse::Param(FCommandLine::Get(), TEXT("FPFootLog")))
			{
				UE_LOG(LogFP, Log, TEXT("[FP] Spawn %s wave=%s start=%s at %s t=%.1f"), *V->GetName(), *P.Gate.ToString(), *G->Nodes()[StartNode].Id.ToString(), *At.ToCompactString(), Elapsed);
			}
			Pending.RemoveAt(I);
		}
		else
		{
			if (FParse::Param(FCommandLine::Get(), TEXT("FPDebug")))
			{
				UE_LOG(LogFP, Log, TEXT("[FP] Debug spawn blocked at %s (%s)"), *P.Gate.ToString(), *At.ToCompactString());
			}
			++I;
		}
	}
}

void AFPGameMode::TickGuidance()
{
	UFPEventSubsystem* E = UFPEventSubsystem::Get(this);
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Goose = PC ? PC->GetPawn() : nullptr;
	const IFPGooseInfo* GI = Cast<IFPGooseInfo>(Goose);
	if (!E || !Goose || !GI)
	{
		return;
	}
	const UFPMatchConfig* C = FP_Config();
	const FVector Me = Goose->GetActorLocation();
	// First visitors near: teach the honk.
	if (!E->WasPrompted(TEXT("Honk")))
	{
		for (TActorIterator<AFPVisitor> It(GetWorld()); It; ++It)
		{
			if (!It->FP_IsPanicking() && FVector::Dist2D(It->GetActorLocation(), Me) < 1400.0f)
			{
				E->PromptOnce(TEXT("Honk"), LOCTEXT("PromptHonk", "SPACE  HONK THEM OFF"), It->GetActorLocation());
				break;
			}
		}
	}
	// Unlocks, one rule at a time (PLAN 6).
	static const FText UnlockBanner[3] = {
		LOCTEXT("UnlockScreen", "REED SCREENS"), LOCTEXT("UnlockSign", "CONSULTATION OPEN"), LOCTEXT("UnlockSprinkler", "SPRINKLERS APPROVED") };
	static const FText UnlockSub[3] = {
		LOCTEXT("UnlockScreenSub", "They block a path."), LOCTEXT("UnlockSignSub", "Signs make them queue."), LOCTEXT("UnlockSprinklerSub", "They soak crowds. And signs.") };
	static const FText UnlockPrompt[3] = {
		LOCTEXT("PromptScreen", "1  CLICK A PATH  REED SCREEN"), LOCTEXT("PromptSign", "2  CLICK A PATH  SIGN"), LOCTEXT("PromptSprinkler", "3  SPRINKLER  AWAY FROM SIGNS") };
	for (int32 K = 0; K < 3; ++K)
	{
		if (!UnlockAnnounced[K] && FP_IsUnlocked((EFPDefenceKind)K))
		{
			UnlockAnnounced[K] = true;
			// Step 1 carries the sign banner itself; the others announce here.
			if (K != 1)
			{
				E->OnBanner.Broadcast(UnlockBanner[K], UnlockSub[K]);
			}
			E->PromptOnce(*FString::Printf(TEXT("Unlock%d"), K), UnlockPrompt[K], Me);
		}
	}
	// A nest being fenced while the goose is far away: say which (danger), not more than every 8 s.
	for (TActorIterator<AFPNest> It(GetWorld()); It; ++It)
	{
		if (!It->IsFenced() && It->GetFence() > 35.0f && It->WorkersNow() > 0 && FVector::Dist2D(It->GetActorLocation(), Me) > C->IslandRadius * 2.5f)
		{
			E->Prompt(*FString::Printf(TEXT("Fencing%d"), It->GetIndex()), FText::Format(LOCTEXT("PromptFencing", "{0} IS BEING FENCED"), It->GetNestName().ToUpper()), It->GetActorLocation(), true, 9.0f);
			break;
		}
	}
	// Camera nest check: when two or more nests have visitors on their way (PLAN 5).
	NestCheckClock += GetWorld()->GetDeltaSeconds();
	if (NestCheckClock >= NestCheckGap)
	{
		TSet<int32> Threatened;
		for (TActorIterator<AFPVisitor> It(GetWorld()); It; ++It)
		{
			if (!It->FP_IsPanicking() && It->FP_Kind() != EFPVisitorKind::Swan)
			{
				Threatened.Add(It->GetTargetNest());
			}
		}
		if (Threatened.Num() >= 2)
		{
			NestCheckClock = 0.0f;
			Beat(TEXT("NestCheck"));
			E->OnNestCheck.Broadcast(Me, NestCheckHold);
		}
	}
}

void AFPGameMode::TickActive(float Dt)
{
	const UFPMatchConfig* C = FP_Config();
	UFPEventSubsystem* E = UFPEventSubsystem::Get(this);
	Elapsed += Dt;
	Agenda += Dt * (bShowcase ? C->ShowcaseAgendaScale : 1.0f);
	const float Steps[4] = { C->Step1At, C->Step2At, C->Step3At, C->ClimaxAt };
	while (StepsFired < 4 && Agenda >= Steps[StepsFired])
	{
		Step(++StepsFired);
	}
	TickWaves();
	TickGuidance();
	// -FPDebug: every 5 s, where is everyone and what are they doing.
	if (FParse::Param(FCommandLine::Get(), TEXT("FPDebug")) && FMath::FloorToInt(Elapsed / 5.0f) != FMath::FloorToInt((Elapsed - Dt) / 5.0f))
	{
		const APlayerController* DPC = GetWorld()->GetFirstPlayerController();
		UE_LOG(LogFP, Log, TEXT("[FP] Debug t=%.0f goose=%s"), Elapsed, DPC && DPC->GetPawn() ? *DPC->GetPawn()->GetActorLocation().ToCompactString() : TEXT("-"));
		for (TActorIterator<AFPVisitor> It(GetWorld()); It; ++It)
		{
			UE_LOG(LogFP, Log, TEXT("[FP] Debug   %s kind=%d state=%d nest=%d at %s v=%.0f"), *It->GetName(), (int32)It->FP_Kind(), (int32)It->GetState(), It->GetTargetNest(), *It->GetActorLocation().ToCompactString(), It->GetVelocity().Size2D());
		}
	}
	for (int32 I = 0; I < 3; ++I)
	{
		MaxNestFence = FMath::Max(MaxNestFence, FP_NestFence(I));
	}
	// KillZ / out of bounds: back on the Reedbed shore.
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (APawn* Pawn = PC ? PC->GetPawn() : nullptr)
	{
		if (Pawn->GetActorLocation().Z < -600.0f)
		{
			FVector Start = FVector(-1400.0f, -1120.0f, 60.0f);
			for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
			{
				Start = It->GetActorLocation();
				break;
			}
			if (IFPPlayerInput* In = Cast<IFPPlayerInput>(Pawn))
			{
				In->FP_RespawnAt(Start);
			}
			UE_LOG(LogFP, Warning, TEXT("[FP] Fell out: respawn"));
			if (E)
			{
				E->OnRespawn.Broadcast(Start, 1.0f);
			}
		}
	}
	// The last 10 s: the chairman's bell every second.
	const int32 Left = FMath::CeilToInt(FP_AgendaLeft());
	if (Left <= 10 && Left != BellShown && Left > 0)
	{
		BellShown = Left;
		if (E)
		{
			E->OnBell.Broadcast(FVector::ZeroVector, (float)Left);
		}
	}
	// Losses first (logic table: the third nest locking on the final tick is a defeat).
	if (FP_NestsFree() <= 0)
	{
		SetState(EFPMatchState::Defeat, EFPDefeatReason::AllFenced);
		return;
	}
	if (Agenda >= C->RoundSeconds)
	{
		SetState(EFPMatchState::Victory);
	}
}

void AFPGameMode::WriteTelemetry()
{
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Telemetry") / FString::Printf(TEXT("match_%d.json"), GMatchesPlayed);
	const FString Json = FString::Printf(TEXT("{\"result\":\"%s\",\"reason\":%d,\"elapsed\":%.2f,\"agenda\":%.2f,\"nestsFree\":%d,\"bread\":%d,\"honks\":%d,\"shooed\":%d,\"placed\":%d,\"lost\":%d,\"autoplay\":%s,\"showcase\":%s,\"timeline\":[%s]}"),
		State == EFPMatchState::Victory ? TEXT("victory") : TEXT("defeat"), (int32)Reason, Elapsed, Agenda, Stats.NestsFree, Stats.BreadEarned, Stats.Honks, Stats.Shooed, Stats.Placed, Stats.StructuresLost,
		bAutoplayActive ? TEXT("true") : TEXT("false"), bShowcase ? TEXT("true") : TEXT("false"), *FString::Join(Timeline, TEXT(",")));
	FFileHelper::SaveStringToFile(Json, *Path);
}

void AFPGameMode::TakeShot(const FString& Tag)
{
	const FString Name = FString::Printf(TEXT("FP_%02d_%s"), GMatchesPlayed + 1, *Tag);
	FScreenshotRequest::RequestScreenshot(Name, true, false);
	FVector2D Screen(-1.0f, -1.0f);
	FVector GooseAt = FVector::ZeroVector;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (APawn* P = PC->GetPawn())
		{
			GooseAt = P->GetActorLocation();
			PC->ProjectWorldLocationToScreen(GooseAt, Screen);
		}
	}
	UE_LOG(LogFP, Log, TEXT("[FP] Screenshot %s at t=%.1f goose=%s screen=%s"), *Name, Elapsed, *GooseAt.ToCompactString(), *Screen.ToString());
}

void AFPGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	StateTime += DeltaSeconds;
	const UFPMatchConfig* C = FP_Config();
	UFPEventSubsystem* E = UFPEventSubsystem::Get(this);
	while (NextShot < ShotTimes.Num() && (State != EFPMatchState::Ready ? Elapsed + C->CountdownFor(this) : StateTime) >= ShotTimes[NextShot])
	{
		TakeShot(FString::Printf(TEXT("Shot_%03dds"), FMath::RoundToInt(ShotTimes[NextShot] * 10.0f)));
		++NextShot;
	}
	switch (State)
	{
	case EFPMatchState::Ready:
	{
		if (bWaitingForFlow)
		{
			if (!bFlowBegun)
			{
				bFlowBegun = true;
				{
					// Start screen: one centred column (title, line, buttons, controls). No side panels (user: less text, symmetric).
					UFactoryKitSettings* KS = GetMutableDefault<UFactoryKitSettings>();
					KS->CodexRows.Reset();
				}
				if (UFactoryFlowSubsystem* Flow = UFactoryFlowSubsystem::Get(this))
				{
					Flow->OnStartGame.AddUniqueDynamic(this, &AFPGameMode::HandleFlowStart);
					Flow->Begin(bAutoplayActive);
				}
				else
				{
					HandleFlowStart();
				}
			}
			StateTime = 0.0f;
			break;
		}
		const int32 Left = FMath::CeilToInt(C->CountdownFor(this) - StateTime);
		if (Left != CountdownShown)
		{
			CountdownShown = Left;
			if (E)
			{
				E->OnCountdown.Broadcast(FMath::Max(Left, 0));
			}
		}
		if (StateTime >= C->CountdownFor(this))
		{
			SetState(EFPMatchState::Active);
		}
		break;
	}
	case EFPMatchState::Active:
		TickActive(DeltaSeconds);
		break;
	case EFPMatchState::Victory:
	case EFPMatchState::Defeat:
	{
		EndClock += DeltaSeconds;
		const float Delay = C->AutoplayRestartDelay;
		// QA frame of the end screen once the notice has settled (only when shots were asked for).
		if (ShotTimes.Num() > 0 && EndClock >= Delay * 0.8f && EndClock - DeltaSeconds < Delay * 0.8f)
		{
			TakeShot(State == EFPMatchState::Victory ? TEXT("End_Victory") : TEXT("End_Defeat"));
		}
		if (EndClock >= Delay && (bAutoplayActive || bExitAfter) && EndClock - DeltaSeconds < Delay)
		{
			int32 Runs = 1;
			FParse::Value(FCommandLine::Get(), TEXT("FPRuns="), Runs);
			if (bExitAfter && GMatchesPlayed >= FMath::Max(Runs, 1))
			{
				UE_LOG(LogFP, Log, TEXT("[FP] Exit after %d match(es)"), GMatchesPlayed);
				FPlatformMisc::RequestExit(false);
			}
			else
			{
				ReloadForRestart();
			}
		}
		break;
	}
	}
}

#undef LOCTEXT_NAMESPACE
