// Copyright Epic Games, Inc. All Rights Reserved.

#include "HouseDoor.h"
#include "Horror_Game.h"
#include "Horror_GameCharacter.h"
#include "SkipPromptWidget.h"
#include "SplineFollower.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/BodySetup.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** Every door in play, so the one the player is facing can be told from the rest */
	TArray<TWeakObjectPtr<AHouseDoor>> GAllDoors;

	/** Opening: slow to unstick, swinging, then settling against its stop */
	float OpenCurve(float X)
	{
		X = FMath::Clamp(X, 0.0f, 1.0f);
		return X * X * (3.0f - 2.0f * X);
	}

	/** Shutting: slow to start, gathering pace, and into the frame */
	float CloseCurve(float X)
	{
		X = FMath::Clamp(X, 0.0f, 1.0f);
		return X * (2.0f - X);
	}

	/** Where along a curve it reaches a given swing, so turning round part way does not jump */
	float InvertCurve(float (*Curve)(float), float Target)
	{
		float Low = 0.0f;
		float High = 1.0f;
		for (int32 Step = 0; Step < 24; ++Step)
		{
			const float Mid = 0.5f * (Low + High);
			(Curve(Mid) < Target ? Low : High) = Mid;
		}
		return 0.5f * (Low + High);
	}

	FVector Flat(const FVector& V)
	{
		return FVector(V.X, V.Y, 0.0);
	}
}

AHouseDoor::AHouseDoor()
{
	PrimaryActorTick.bCanEverTick = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	UseKeys = { EKeys::F, EKeys::Gamepad_FaceButton_Left };
	OpenPrompt = FText::FromString(TEXT("[F] 문 열기"));
	ClosePrompt = FText::FromString(TEXT("[F] 문 닫기"));

	static ConstructorHelpers::FObjectFinder<USoundBase> Creak(
		TEXT("/Game/Sound/EFX_INT_HOUSE_Clean_Wood_Creek_01.EFX_INT_HOUSE_Clean_Wood_Creek_01"));
	if (Creak.Succeeded())
	{
		OpenSound = Creak.Object;
		CloseSound = Creak.Object;
	}
}

void AHouseDoor::BeginPlay()
{
	Super::BeginPlay();

	GAllDoors.RemoveAll([](const TWeakObjectPtr<AHouseDoor>& Door) { return !Door.IsValid(); });
	GAllDoors.AddUnique(this);

	SetUpLeaves();

	if (UnlockAfter)
	{
		bLocked = true;
		UnlockAfter->OnDialogueFinished.AddDynamic(this, &AHouseDoor::OnUnlockSceneFinished);
		UnlockAfter->OnLineShown.AddDynamic(this, &AHouseDoor::OnUnlockSceneLine);
	}

	if (bStartOpen && bSetUp)
	{
		Side = SwingSign >= 0.0f ? 1.0f : -1.0f;
		bWantOpen = true;
		Openness = 1.0f;
		PoseLeaves();
	}
}

void AHouseDoor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GAllDoors.Remove(this);

	if (UnlockAfter)
	{
		UnlockAfter->OnDialogueFinished.RemoveDynamic(this, &AHouseDoor::OnUnlockSceneFinished);
		UnlockAfter->OnLineShown.RemoveDynamic(this, &AHouseDoor::OnUnlockSceneLine);
	}

	if (UseNote)
	{
		UseNote->RemoveFromParent();
		UseNote = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void AHouseDoor::SetUpLeaves()
{
	if (bSetUp)
	{
		return;
	}

	struct FFound
	{
		AActor* Actor = nullptr;
		UStaticMeshComponent* Mesh = nullptr;
		FVector Edge[2];
		FVector Middle = FVector::ZeroVector;
		FVector Pivot = FVector::ZeroVector;
		FVector Across = FVector::RightVector;
		FVector Through = FVector::ForwardVector;
		FBox WorldBox = FBox(ForceInit);
	};
	TArray<FFound> Found;

	for (AActor* Leaf : Leaves)
	{
		if (!Leaf || !Leaf->GetRootComponent())
		{
			continue;
		}

		// It has to move now; a door left static in the level would refuse
		if (Leaf->GetRootComponent()->Mobility != EComponentMobility::Movable)
		{
			UE_LOG(LogHorror_Game, Warning, TEXT("'%s': leaf '%s' was not movable; making it so. Set it Movable in the level."), *GetNameSafe(this), *Leaf->GetActorNameOrLabel());
			Leaf->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		}

		UStaticMeshComponent* Mesh = Leaf->FindComponentByClass<UStaticMeshComponent>();
		if (!Mesh || !Mesh->GetStaticMesh())
		{
			UE_LOG(LogHorror_Game, Warning, TEXT("'%s': leaf '%s' has no static mesh to swing; left out."), *GetNameSafe(this), *Leaf->GetActorNameOrLabel());
			continue;
		}

		FFound& F = Found.AddDefaulted_GetRef();
		F.Actor = Leaf;
		F.Mesh = Mesh;

		// The leaf's own box: tall one way, wide another, thin the third
		const FBox Local = Mesh->GetStaticMesh()->GetBoundingBox();
		const FTransform& T = Mesh->GetComponentTransform();
		const FVector Extent = Local.GetExtent();
		const FVector Scale = T.GetScale3D().GetAbs();

		int32 Up = 0;
		float BestUp = -1.0f;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const float Upness = FMath::Abs(T.GetUnitAxis(EAxis::Type(Axis + 1)).Z);
			if (Upness > BestUp)
			{
				BestUp = Upness;
				Up = Axis;
			}
		}
		const int32 A = (Up + 1) % 3;
		const int32 B = (Up + 2) % 3;
		const int32 Wide = Extent[A] * Scale[A] >= Extent[B] * Scale[B] ? A : B;
		const int32 Thin = Wide == A ? B : A;

		FVector WideDir = FVector::ZeroVector;
		WideDir[Wide] = Extent[Wide];
		F.Edge[0] = T.TransformPosition(Local.GetCenter() + WideDir);
		F.Edge[1] = T.TransformPosition(Local.GetCenter() - WideDir);
		F.Middle = T.TransformPosition(Local.GetCenter());
		F.Pivot = T.GetLocation();
		F.Across = Flat(T.GetUnitAxis(EAxis::Type(Wide + 1))).GetSafeNormal();
		F.Through = Flat(T.GetUnitAxis(EAxis::Type(Thin + 1))).GetSafeNormal();
		F.WorldBox = Mesh->Bounds.GetBox();
	}

	if (Found.Num() == 0)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s': no door leaves to swing."), *GetNameSafe(this));
		return;
	}

	FVector Center = FVector::ZeroVector;
	FBox Whole(ForceInit);
	for (const FFound& F : Found)
	{
		Center += F.Middle;
		Whole += F.WorldBox;
	}
	Center /= Found.Num();

	DoorwayCenter = Center;
	DoorwayNormal = Found[0].Through.IsNearlyZero() ? FVector::ForwardVector : Found[0].Through;
	DoorwayAcross = FVector::CrossProduct(FVector::UpVector, DoorwayNormal).GetSafeNormal();
	DoorwayBottom = Whole.Min.Z;
	DoorwayTop = Whole.Max.Z;
	DoorwayHalfWidth = 0.0f;

	LeafStates.Reset();
	for (const FFound& F : Found)
	{
		int32 HingeEdge = 0;
		if (Found.Num() >= 2)
		{
			// A pair hangs from its outer edges and meets in the middle
			HingeEdge = FVector::DistSquared2D(F.Edge[0], Center) >= FVector::DistSquared2D(F.Edge[1], Center) ? 0 : 1;
		}
		else
		{
			// A single leaf from the edge its pivot sits on, which is how door meshes are usually made
			const float D0 = FVector::Dist2D(F.Edge[0], F.Pivot);
			const float D1 = FVector::Dist2D(F.Edge[1], F.Pivot);
			HingeEdge = D0 <= D1 ? 0 : 1;
			if (FMath::Abs(D0 - D1) < 5.0f)
			{
				UE_LOG(LogHorror_Game, Warning, TEXT("'%s': leaf '%s' pivots in its middle, so its hinge side is a guess; set bFlipHinge if it swings from the knob."), *GetNameSafe(this), *F.Actor->GetActorNameOrLabel());
			}
		}
		if (bFlipHinge)
		{
			HingeEdge = 1 - HingeEdge;
		}

		FLeaf& Leaf = LeafStates.AddDefaulted_GetRef();
		Leaf.Actor = F.Actor;
		Leaf.ShutLocation = F.Actor->GetActorLocation();
		Leaf.ShutRotation = F.Actor->GetActorQuat();
		Leaf.Hinge = FVector(F.Edge[HingeEdge].X, F.Edge[HingeEdge].Y, F.Middle.Z);
		Leaf.Middle = F.Middle;
		Leaf.Width = 2.0f * FVector::Dist2D(Leaf.Hinge, F.Middle);

		const FVector Turn = FVector::CrossProduct(FVector::UpVector, Flat(F.Middle - Leaf.Hinge));
		Leaf.Sign = FVector::DotProduct(Turn, DoorwayNormal) >= 0.0f ? 1.0f : -1.0f;

		for (int32 Edge = 0; Edge < 2; ++Edge)
		{
			DoorwayHalfWidth = FMath::Max(DoorwayHalfWidth, FMath::Abs(FVector::DotProduct(F.Edge[Edge] - Center, DoorwayAcross)));
		}

		// Shut, it stands in the way of the player, whatever collision the mesh came with
		UBodySetup* Body = F.Mesh->GetBodySetup();
		const bool bHasShape = Body && (Body->AggGeom.GetElementCount() > 0 || Body->CollisionTraceFlag == CTF_UseComplexAsSimple);
		const bool bBlocks = bHasShape && F.Mesh->IsCollisionEnabled() && F.Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block;
		if (bBlockWhenShut && !bBlocks)
		{
			UBoxComponent* Blocker = NewObject<UBoxComponent>(F.Actor, NAME_None, RF_Transient);
			Blocker->SetMobility(EComponentMobility::Movable);
			Blocker->SetupAttachment(F.Mesh);
			Blocker->SetRelativeLocation(F.Mesh->GetStaticMesh()->GetBoundingBox().GetCenter());
			Blocker->SetBoxExtent(F.Mesh->GetStaticMesh()->GetBoundingBox().GetExtent(), false);
			Blocker->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Blocker->SetCollisionObjectType(ECC_WorldDynamic);
			Blocker->SetCollisionResponseToAllChannels(ECR_Ignore);
			Blocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
			Blocker->SetCanEverAffectNavigation(false);
			Blocker->SetHiddenInGame(true);
			Blocker->RegisterComponent();
			AddedBlockers.Add(Blocker);
		}
	}

	// Knobs and the like ride on whichever leaf they sit on
	for (AActor* Fitting : Fittings)
	{
		if (!Fitting || !Fitting->GetRootComponent())
		{
			continue;
		}

		const FVector At = Fitting->GetActorLocation();
		AActor* Carrier = nullptr;
		float Nearest = TNumericLimits<float>::Max();
		for (const FFound& F : Found)
		{
			const float Distance = FMath::Sqrt(F.WorldBox.ComputeSquaredDistanceToPoint(At));
			if (Distance < Nearest)
			{
				Nearest = Distance;
				Carrier = F.Actor;
			}
		}

		if (Carrier)
		{
			Fitting->GetRootComponent()->SetMobility(EComponentMobility::Movable);
			Fitting->AttachToActor(Carrier, FAttachmentTransformRules::KeepWorldTransform);
		}
	}

	bSetUp = LeafStates.Num() > 0;
}

void AHouseDoor::PoseLeaves()
{
	const float Swing = bWantOpen ? OpenCurve(Openness) : CloseCurve(Openness);

	// A locked door gives a little in its frame and no more
	float Rattle = 0.0f;
	if (RattleLeft > 0.0f)
	{
		const float Age = 0.45f - RattleLeft;
		Rattle = 1.6f * FMath::Abs(FMath::Sin(Age * 38.0f)) * (RattleLeft / 0.45f);
	}

	const float Angle = Side * (OpenAngle * Swing + Rattle);

	for (const FLeaf& Leaf : LeafStates)
	{
		AActor* Actor = Leaf.Actor.Get();
		if (!Actor)
		{
			continue;
		}

		const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(Leaf.Sign * Angle));
		const FVector Location = Leaf.Hinge + Turn.RotateVector(Leaf.ShutLocation - Leaf.Hinge);
		Actor->SetActorLocationAndRotation(Location, Turn * Leaf.ShutRotation, false, nullptr, ETeleportType::None);
	}
}

void AHouseDoor::ChooseSide(const AActor* Opener)
{
	if (bSwingAwayFromOpener && Opener)
	{
		const float From = FVector::DotProduct(Flat(Opener->GetActorLocation() - DoorwayCenter), DoorwayNormal);
		Side = From > 0.0f ? -1.0f : 1.0f;
	}
	else
	{
		Side = SwingSign >= 0.0f ? 1.0f : -1.0f;
	}
}

void AHouseDoor::Open(AActor* Opener)
{
	SetUpLeaves();
	if (!bSetUp || bWantOpen)
	{
		return;
	}

	// Which way is chosen as it leaves the frame; turned back part way, it carries on the way it went
	if (Openness <= 0.02f)
	{
		ChooseSide(Opener);
	}
	else
	{
		Openness = InvertCurve(&OpenCurve, CloseCurve(Openness));
	}

	bWantOpen = true;
	RattleLeft = 0.0f;

	if (OpenSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, OpenSound, DoorwayCenter, OpenVolume, OpenPitch);
	}

	UE_LOG(LogHorror_Game, Log, TEXT("'%s': opens%s%s."), *GetNameSafe(this), Opener ? TEXT(" for ") : TEXT(""), Opener ? *Opener->GetActorNameOrLabel() : TEXT(""));
	OnOpened.Broadcast();

	if (!bLocked)
	{
		StartStory();
	}
}

void AHouseDoor::Close()
{
	if (!bSetUp || !bWantOpen)
	{
		return;
	}

	Openness = InvertCurve(&CloseCurve, OpenCurve(Openness));
	bWantOpen = false;

	UE_LOG(LogHorror_Game, Log, TEXT("'%s': shuts."), *GetNameSafe(this));
}

void AHouseDoor::Unlock()
{
	if (bLocked)
	{
		bLocked = false;
		UE_LOG(LogHorror_Game, Log, TEXT("'%s': unlocked."), *GetNameSafe(this));
	}
}

void AHouseDoor::OnUnlockSceneFinished()
{
	Unlock();
}

void AHouseDoor::OnUnlockSceneLine(const FDialogueLine& Line, int32 Index)
{
	if (bUnlockOnLastLine && UnlockAfter && UnlockAfter->GetTimeUntilLine(-1) == 0.0f)
	{
		Unlock();
	}
}

void AHouseDoor::StartStory()
{
	if (!PlayWhenOpened || bStoryPlayed)
	{
		return;
	}
	bStoryPlayed = true;

	// The scene that led up to the door is over the moment it opens, even if its last line is still up
	if (UnlockAfter && UnlockAfter->IsPlaying())
	{
		UnlockAfter->Finish();
	}

	UE_LOG(LogHorror_Game, Log, TEXT("'%s': opened, so '%s' plays."), *GetNameSafe(this), *PlayWhenOpened->GetActorNameOrLabel());
	PlayWhenOpened->Play();
}

void AHouseDoor::HoldForScene(bool bHold)
{
	SceneHolds = FMath::Max(SceneHolds + (bHold ? 1 : -1), 0);
}

bool AHouseDoor::PlayerUse()
{
	if (!IsPlayersChoice())
	{
		return false;
	}

	// A scene is playing on the other side of it: hands off until it is done
	if (SceneHolds > 0)
	{
		if (!bWantOpen)
		{
			if (Openness <= 0.0f)
			{
				ChooseSide(UGameplayStatics::GetPlayerPawn(this, 0));
			}
			RattleLeft = 0.45f;
		}
		UE_LOG(LogHorror_Game, Log, TEXT("'%s': held as it is while a scene plays."), *GetNameSafe(this));
		return true;
	}

	if (bLocked)
	{
		// Pushed, it gives a little and stops
		if (!bWantOpen)
		{
			APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
			if (Openness <= 0.0f)
			{
				ChooseSide(Player);
			}
			RattleLeft = 0.45f;
		}
		UE_LOG(LogHorror_Game, Log, TEXT("'%s': the player tries it, but it will not give yet."), *GetNameSafe(this));
		return true;
	}

	if (bWantOpen)
	{
		Close();
	}
	else
	{
		Open(UGameplayStatics::GetPlayerPawn(this, 0));
	}
	return true;
}

float AHouseDoor::PlayerFocusScore() const
{
	if (!bSetUp)
	{
		return -1.0f;
	}

	const APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
	const AHorror_GameCharacter* Player = Controller ? Cast<AHorror_GameCharacter>(Controller->GetPawn()) : nullptr;
	if (!Player || Player->IsSeated() || !Controller->PlayerCameraManager)
	{
		return -1.0f;
	}

	const FVector Eye = Controller->PlayerCameraManager->GetCameraLocation();
	const FVector Look = Controller->PlayerCameraManager->GetCameraRotation().Vector();

	// Cheaply out of reach before anything else
	if (FVector::Dist(Eye, DoorwayCenter) > UseRange + DoorwayHalfWidth + (DoorwayTop - DoorwayBottom))
	{
		return -1.0f;
	}

	// Where the view meets the doorway, kept to the doorway; the nearest of it when the view misses
	FVector Aim = Eye;
	const float Facing = FVector::DotProduct(Look, DoorwayNormal);
	if (FMath::Abs(Facing) > 0.05f)
	{
		const float Ahead = FVector::DotProduct(DoorwayCenter - Eye, DoorwayNormal) / Facing;
		if (Ahead > 0.0f)
		{
			Aim = Eye + Look * Ahead;
		}
	}
	const float Across = FMath::Clamp(FVector::DotProduct(Aim - DoorwayCenter, DoorwayAcross), -DoorwayHalfWidth, DoorwayHalfWidth);
	const float Height = FMath::Clamp(Aim.Z, DoorwayBottom + 10.0f, DoorwayTop - 10.0f);
	Aim = DoorwayCenter + DoorwayAcross * Across;
	Aim.Z = Height;

	const FVector ToAim = Aim - Eye;
	const float Distance = ToAim.Size();
	if (Distance > UseRange)
	{
		return -1.0f;
	}

	const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Look, ToAim.GetSafeNormal()), -1.0f, 1.0f)));
	if (Off > UseAngle)
	{
		return -1.0f;
	}

	// Not through a wall
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HouseDoorUse), false, Player);
	for (const FLeaf& Leaf : LeafStates)
	{
		Params.AddIgnoredActor(Leaf.Actor.Get());
	}
	for (const AActor* Fitting : Fittings)
	{
		Params.AddIgnoredActor(Fitting);
	}
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Aim, ECC_Visibility, Params) && Hit.Distance < Distance - 15.0f)
	{
		return -1.0f;
	}

	return Off + Distance * 0.01f;
}

bool AHouseDoor::IsPlayersChoice() const
{
	const float Mine = PlayerFocusScore();
	if (Mine < 0.0f)
	{
		return false;
	}

	for (const TWeakObjectPtr<AHouseDoor>& Weak : GAllDoors)
	{
		const AHouseDoor* Other = Weak.Get();
		if (!Other || Other == this || Other->GetWorld() != GetWorld())
		{
			continue;
		}
		const float Theirs = Other->PlayerFocusScore();
		if (Theirs >= 0.0f && Theirs < Mine)
		{
			return false;
		}
	}
	return true;
}

bool AHouseDoor::IsPlayerFacing() const
{
	return IsPlayersChoice();
}

bool AHouseDoor::IsPlayerInDoorway() const
{
	const ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || !Player->GetCapsuleComponent())
	{
		return false;
	}

	const FVector At = Player->GetActorLocation();
	if (At.Z < DoorwayBottom - 50.0f || At.Z > DoorwayTop + 100.0f)
	{
		return false;
	}

	const float Radius = Player->GetCapsuleComponent()->GetScaledCapsuleRadius() + 4.0f;
	const float Swing = OpenAngle * (bWantOpen ? OpenCurve(Openness) : CloseCurve(Openness));

	// Inside the arc a leaf still has to sweep on its way shut
	for (const FLeaf& Leaf : LeafStates)
	{
		const FVector Shut = Flat(Leaf.Middle - Leaf.Hinge).GetSafeNormal();
		const FVector ToPlayer = Flat(At - Leaf.Hinge);
		const float Reach = ToPlayer.Size();
		if (Reach > Leaf.Width + Radius || Reach < KINDA_SMALL_NUMBER)
		{
			continue;
		}

		const FVector Dir = ToPlayer / Reach;
		const float Turned = FMath::RadiansToDegrees(FMath::Atan2(FVector::CrossProduct(Shut, Dir).Z, FVector::DotProduct(Shut, Dir)));
		const float Margin = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Radius / FMath::Max(Reach, Radius), 0.0f, 1.0f)));
		const float Now = Leaf.Sign * Side * Swing;
		const float Low = FMath::Min(0.0f, Now) - Margin;
		const float High = FMath::Max(0.0f, Now) + Margin;
		if (Turned >= Low && Turned <= High)
		{
			return true;
		}
	}
	return false;
}

void AHouseDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bSetUp)
	{
		return;
	}

	bool bPose = false;

	if (bWantOpen && Openness < 1.0f)
	{
		Openness = FMath::Min(Openness + DeltaSeconds / FMath::Max(OpenTime, 0.05f), 1.0f);
		bPose = true;
	}
	else if (!bWantOpen && Openness > 0.0f && !IsPlayerInDoorway())
	{
		Openness = FMath::Max(Openness - DeltaSeconds / FMath::Max(CloseTime, 0.05f), 0.0f);
		bPose = true;

		if (Openness <= 0.0f && CloseSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, CloseSound, DoorwayCenter, CloseVolume, ClosePitch);
		}
	}

	if (RattleLeft > 0.0f)
	{
		RattleLeft = FMath::Max(RattleLeft - DeltaSeconds, 0.0f);
		bPose = true;
	}

	if (bPose)
	{
		PoseLeaves();
	}

	UpdateWalkers();
	UpdatePlayer(DeltaSeconds);
}

void AHouseDoor::UpdateWalkers()
{
	if (!bWalkersFound)
	{
		bWalkersFound = true;
		for (TActorIterator<ASplineFollower> It(GetWorld()); It; ++It)
		{
			Walkers.Add(*It);
			WalkerLast.Add(It->GetActorLocation());
		}
	}

	// Not a door that is already open, kept shut, or waiting for the player to open it on a scene
	const bool bWillOpen = WalkerOpenRadius > 0.0f && !bWantOpen && !bLocked && (!PlayWhenOpened || bStoryPlayed);

	for (int32 Index = 0; Index < Walkers.Num(); ++Index)
	{
		ASplineFollower* Walker = Walkers[Index].Get();
		if (!Walker)
		{
			continue;
		}

		const FVector At = Walker->GetActorLocation();
		const FVector Moved = Flat(At - WalkerLast[Index]);
		WalkerLast[Index] = At;

		if (!bWillOpen || !Walker->bOpensDoors || Walker->IsHidden() || !(Walker->IsMoving() || Walker->IsApproaching()))
		{
			continue;
		}

		const FVector FromDoor = Flat(At - DoorwayCenter);
		if (FromDoor.Size() > WalkerOpenRadius + DoorwayHalfWidth || FMath::Abs(At.Z - DoorwayCenter.Z) > 200.0f)
		{
			continue;
		}

		// Already in the doorway
		const float Before = FVector::DotProduct(FromDoor, DoorwayNormal);
		const float Aside = FVector::DotProduct(FromDoor, DoorwayAcross);
		bool bThrough = FMath::Abs(Before) < 35.0f && FMath::Abs(Aside) < DoorwayHalfWidth;

		// Or going the way that takes them through it soon: where their heading crosses the doorway,
		// not merely how near it they are, so stopping beside a door or walking past it leaves it be
		if (!bThrough && !Moved.IsNearlyZero())
		{
			const FVector Heading = Moved.GetSafeNormal();
			const float Closing = -FVector::DotProduct(Heading, DoorwayNormal) * FMath::Sign(Before);
			if (Closing > 0.2f)
			{
				const float Ahead = FMath::Abs(Before) / Closing;
				const float Crossing = Aside + FVector::DotProduct(Heading, DoorwayAcross) * Ahead;
				bThrough = Ahead <= WalkerOpenRadius && FMath::Abs(Crossing) <= DoorwayHalfWidth + 25.0f;
			}
		}

		if (bThrough)
		{
			Open(Walker);
			return;
		}
	}
}

void AHouseDoor::UpdatePlayer(float DeltaSeconds)
{
	APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);

	const bool bFacing = Controller && IsPlayersChoice();

	// A fresh press, however short: caught as the key goes down, or as the input says it went down
	bool bDown = false;
	bool bPressed = false;
	if (Controller)
	{
		for (const FKey& Key : UseKeys)
		{
			bDown |= Controller->IsInputKeyDown(Key);
			bPressed |= Controller->WasInputKeyJustPressed(Key);
		}
	}
	bPressed |= bDown && !bUseKeyWasDown;
	bUseKeyWasDown = bDown;

	if (bPressed && bFacing)
	{
		PlayerUse();
	}

	// The note just under the middle of the view, once there is something the key would do
	const bool bShow = bFacing && !bLocked && SceneHolds == 0;
	UseNoteAlpha = FMath::FInterpConstantTo(UseNoteAlpha, bShow ? 1.0f : 0.0f, DeltaSeconds, 6.0f);

	if (UseNoteAlpha > 0.0f && !UseNote && Controller)
	{
		UseNote = CreateWidget<USkipPromptWidget>(Controller, USkipPromptWidget::StaticClass());
		if (UseNote)
		{
			UseNote->ScreenSpot = FVector2D(0.5, 0.62);
			UseNote->bShowBar = false;
			UseNote->FontSize = 24;
			UseNote->AddToViewport(9);
		}
	}
	if (UseNote)
	{
		if (bShow)
		{
			UseNote->SetPrompt(bWantOpen ? ClosePrompt : OpenPrompt);
		}
		UseNote->SetShown(UseNoteAlpha);
	}
}
