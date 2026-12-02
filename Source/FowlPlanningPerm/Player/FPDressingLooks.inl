// Copyright Fowl Planning Permission. All Rights Reserved.
// Included inside namespace FPDressing (FPDressing.cpp). CC0 Quaternius parts; looks are toon instances (Characters/Looks).

namespace Looks
{
	const TCHAR* MPeasant = TEXT("/Game/FP/Characters/MCO/Male_Peasant/SkeletalMeshes/");
	const TCHAR* FPeasant = TEXT("/Game/FP/Characters/MCOF/Female_Peasant/SkeletalMeshes/");
	const TCHAR* MHead = TEXT("/Game/FP/Characters/HeadM/Superhero_Male_Head/SkeletalMeshes/");
	const TCHAR* FHead = TEXT("/Game/FP/Characters/HeadF/Superhero_Female_Head/SkeletalMeshes/");

	FString Mesh(const TCHAR* Dir, const TCHAR* Name) { return FString::Printf(TEXT("%s%s.%s"), Dir, Name, Name); }
	FString Hair(const TCHAR* Name) { return FString::Printf(TEXT("/Game/FP/Characters/Hair/%s/SkeletalMeshes/%s.%s"), Name, Name, Name); }
	FString Look(const TCHAR* Name) { return FString::Printf(TEXT("/Game/FP/Characters/Looks/MI_FP_%s.MI_FP_%s"), Name, Name); }

	/** Adds a part and paints it by slot name: skin slots ("Regular_", "Superhero") get Skin, the rest get Cloth. */
	USkeletalMeshComponent* Part(ACharacter* C, const FString& MeshPath, const TCHAR* Cloth, const TCHAR* Skin)
	{
		USkeletalMesh* SK = Cast<USkeletalMesh>(FSoftObjectPath(MeshPath).TryLoad());
		if (!SK)
		{
			UE_LOG(LogFP, Verbose, TEXT("[FP] Dressing: missing %s"), *MeshPath);
			return nullptr;
		}
		TArray<FString> Mats;
		for (const FSkeletalMaterial& M : SK->GetMaterials())
		{
			const FString Slot = M.MaterialSlotName.ToString();
			const bool bSkin = Slot.Contains(TEXT("Regular_")) || Slot.Contains(TEXT("Superhero"));
			const bool bKeep = Slot.Contains(TEXT("Eye"));
			Mats.Add(bKeep ? FString() : Look(bSkin ? Skin : Cloth));
		}
		return AddPart(C, *MeshPath, Mats);
	}

	struct FVisitorLook
	{
		bool bFemale;
		const TCHAR* Top;
		const TCHAR* Legs;
		const TCHAR* Skin;
		const TCHAR* HairMesh;
		const TCHAR* HairLook;
	};
	// Surveyors: council hi-vis over navy workwear (the 64 px read: a yellow vest and a white hard hat).
	const FVisitorLook Surveyors[] = {
		{ false, TEXT("Vest"), TEXT("Navy"), TEXT("Skin"), TEXT("Hair_Buzzed"), TEXT("HairDark") },
		{ true, TEXT("Vest"), TEXT("Cream"), TEXT("SkinDeep"), TEXT("Hair_Long"), TEXT("HairDark") },
		{ false, TEXT("Vest"), TEXT("Navy"), TEXT("SkinTan"), TEXT("Hair_SimpleParted"), TEXT("HairAuburn") },
		{ true, TEXT("Vest"), TEXT("Lilac"), TEXT("Skin"), TEXT("Hair_Long"), TEXT("HairAuburn") },
		{ false, TEXT("Vest"), TEXT("Cream"), TEXT("SkinDeep"), TEXT("Hair_SimpleParted"), TEXT("HairDark") },
	};
	// Influencers: blush pink and cream athleisure (the read: pink + a ring light held high).
	const FVisitorLook Influencers[] = {
		{ true, TEXT("Blush"), TEXT("Cream"), TEXT("SkinTan"), TEXT("Hair_Long"), TEXT("HairBlonde") },
		{ false, TEXT("Cream"), TEXT("Blush"), TEXT("SkinDeep"), TEXT("Hair_Buzzed"), TEXT("HairDark") },
		{ true, TEXT("Blush"), TEXT("Lilac"), TEXT("Skin"), TEXT("Hair_Long"), TEXT("HairDark") },
	};
}

void DressVisitor(ACharacter* Character, EFPVisitorKind Kind, int32 LookIndex)
{
	using namespace Looks;
	const bool bInfluencer = Kind == EFPVisitorKind::Influencer;
	// D83 (user 2026-11-24: "can we use any other npc"): MIT Microsoft Rocketbox avatars with native mocap. Surveyors are
	// the construction workers (hard hat + hi-vis built in), influencers casual adults. The Quaternius kit below stays
	// only as a fallback when the Rocketbox content is not imported.
	// D84 (user 2026-11-24: "these characters look very reused find something else please"): CC0 Quaternius Ultimate
	// Modular humans, unused in any other game; Rocketbox (D83) and the older kit below stay only as fallbacks.
	if (DressQuaternius(Character, bInfluencer, LookIndex) || DressRocketbox(Character, bInfluencer, LookIndex))
	{
		return;
	}
	const FVisitorLook& L = bInfluencer ? Influencers[LookIndex % UE_ARRAY_COUNT(Influencers)] : Surveyors[LookIndex % UE_ARRAY_COUNT(Surveyors)];
	USkeletalMeshComponent* Body = Character->GetMesh();
	if (L.bFemale)
	{
		// Female proportions: the Female Peasant body itself drives the pose (Undermined recipe), so nothing is hidden.
		USkeletalMesh* Driver = Cast<USkeletalMesh>(FSoftObjectPath(Mesh(FPeasant, TEXT("Female_Peasant_Body"))).TryLoad());
		if (!Driver)
		{
			return;
		}
		Body->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
		Body->SetSkeletalMesh(Driver);
		Body->SetAnimInstanceClass(UFPAnimInstance::StaticClass());
		if (UFPAnimInstance* A = Cast<UFPAnimInstance>(Body->GetAnimInstance()))
		{
			A->IdleAnim = Clip(TEXT("Idle_Loop"));
			A->RunAnim = Clip(TEXT("Jog_Fwd_Loop"));
			A->WalkAnim = Clip(TEXT("Walk_Loop"));
		}
		for (int32 S = 0; S < Body->GetNumMaterials(); ++S)
		{
			const FString Slot = Driver->GetMaterials().IsValidIndex(S) ? Driver->GetMaterials()[S].MaterialSlotName.ToString() : FString();
			if (UMaterialInterface* M = Cast<UMaterialInterface>(FSoftObjectPath(Look(Slot.Contains(TEXT("Regular_")) ? L.Skin : L.Top)).TryLoad()))
			{
				Body->SetMaterial(S, M);
			}
		}
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Part(Character, Mesh(FHead, TEXT("Superhero_Female")), L.Skin, L.Skin);
		Part(Character, Mesh(FHead, TEXT("Eyes")), L.Skin, L.Skin);
		Part(Character, Mesh(FHead, TEXT("Eyebrows")), L.HairLook, L.HairLook);
		// The female arms are one slot whose hands are leather gloves in the atlas: paint that UV block as leather,
		// not the top colour (hi-vis hands, reviewer note 2026-11-20).
		if (USkeletalMeshComponent* Arms = Part(Character, Mesh(FPeasant, TEXT("Female_Peasant_Arms")), L.Top, L.Skin))
		{
			if (UMaterialInstanceDynamic* MID = Arms->CreateDynamicMaterialInstance(0))
			{
				MID->SetScalarParameterValue(TEXT("AccentMask"), 1.0f);
				MID->SetVectorParameterValue(TEXT("Accent"), FLinearColor::FromSRGBColor(FColor(0x8A, 0x5A, 0x36)));
			}
		}
		Part(Character, Mesh(FPeasant, TEXT("Female_Peasant_Legs")), L.Legs, L.Skin);
		Part(Character, Mesh(FPeasant, TEXT("Female_Peasant_Feet")), TEXT("Boots"), L.Skin);
	}
	else
	{
		if (!SetupDriver(Character))
		{
			return;
		}
		Part(Character, Mesh(MHead, TEXT("SuperHero_Male")), L.Skin, L.Skin);
		Part(Character, Mesh(MHead, TEXT("Eyes")), L.Skin, L.Skin);
		Part(Character, Mesh(MHead, TEXT("Eyebrows")), L.HairLook, L.HairLook);
		Part(Character, Mesh(MPeasant, TEXT("Male_Peasant_Body")), L.Top, L.Skin);
		Part(Character, Mesh(MPeasant, TEXT("Male_Peasant_Arms")), L.Top, L.Skin);
		Part(Character, Mesh(MPeasant, TEXT("Male_Peasant_Legs")), L.Legs, L.Skin);
		Part(Character, Mesh(MPeasant, TEXT("Male_Peasant_Feet")), TEXT("Boots"), L.Skin);
	}
	// A surveyor's hard hat replaces the hair; an influencer keeps hair and holds a ring light.
	if (!bInfluencer)
	{
		if (UStaticMesh* Hat = FPFeedback::FindMesh(Character, TEXT("HardHat")))
		{
			UStaticMeshComponent* H = NewObject<UStaticMeshComponent>(Character, TEXT("HardHatMesh"));
			H->SetStaticMesh(Hat);
			H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			H->SetupAttachment(Body, TEXT("head"));
			H->SetRelativeLocationAndRotation(FVector(0.0f, 2.0f, 12.0f), FRotator(0.0f, 90.0f, 0.0f));
			H->RegisterComponent();
			Character->AddInstanceComponent(H);
		}
		else
		{
			Part(Character, Hair(L.HairMesh), L.HairLook, L.HairLook);
		}
	}
	else
	{
		Part(Character, Hair(L.HairMesh), L.HairLook, L.HairLook);
		if (UStaticMesh* Stick = FPFeedback::FindMesh(Character, TEXT("RingLight")))
		{
			UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(Character, TEXT("RingLightMesh"));
			S->SetStaticMesh(Stick);
			S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			S->SetupAttachment(Body, TEXT("hand_r"));
			S->RegisterComponent();
			Character->AddInstanceComponent(S);
		}
	}
}
