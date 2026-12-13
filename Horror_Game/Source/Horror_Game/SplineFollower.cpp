// Copyright Epic Games, Inc. All Rights Reserved.

#include "SplineFollower.h"
#include "Animation/AnimSequenceBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DialogueSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Horror_Game.h"
#include "Kismet/GameplayStatics.h"
#include "NpcWalkAnimInstance.h"
#include "RideCar.h"

ASplineFollower::ASplineFollower()
{
	PrimaryActorTick.bCanEverTick = true;

	Base = CreateDefaultSubobject<USceneComponent>(TEXT("Base"));
	SetRootComponent(Base);
}

USplineComponent* ASplineFollower::FindSpline() const
{
	return Path ? Path->FindComponentByClass<USplineComponent>() : nullptr;
}

void ASplineFollower::KeepOutOfPlayersView()
{
	// Owner-no-see hides it from whoever is looking through its owner, and from nothing else: the
	// mirror's reflection is not a view of the pawn, so it still shows there. Hiding it from the main
	// pass instead takes it out of the reflections too.
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Player && GetOwner() != Player)
	{
		SetOwner(Player);
	}

	TInlineComponentArray<UPrimitiveComponent*> Prims(this);
	for (UPrimitiveComponent* Prim : Prims)
	{
		Prim->SetOwnerNoSee(true);
		Prim->SetCastShadow(false);
		Prim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void ASplineFollower::SetActorHiddenInGame(bool bNewHidden)
{
	if (bOnlyInReflections && Mirror && ShowOnceWhenSeen > 0.0f)
	{
		// Shown by a scene: wait out of sight for the first look at the glass, which Tick watches for.
		// Hidden by a scene: stop waiting, and cut short a showing.
		bWaitingToBeSeen = !bNewHidden && !bSeenOnce;
		SeenTimeLeft = 0.0f;
		if (bWaitingToBeSeen)
		{
			// Without a path it stopped ticking at begin play, and the watching is done there
			SetActorTickEnabled(true);
		}
		Super::SetActorHiddenInGame(true);
		return;
	}

	// Shown by a scene cue: the pawn might not have been about at begin play, so check again each time
	if (!bNewHidden && bOnlyInReflections)
	{
		KeepOutOfPlayersView();
		if (Mirror)
		{
			KeepInMirror(-1.0f);
			SetActorTickEnabled(true);
		}
	}
	Super::SetActorHiddenInGame(bNewHidden);
}

bool ASplineFollower::IsMirrorLookedAt() const
{
	const UPrimitiveComponent* Glass = Mirror ? Mirror->FindComponentByClass<UStaticMeshComponent>() : nullptr;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Glass || !Camera)
	{
		return false;
	}

	// Near enough, and close to the middle of the view
	const FVector Middle = Glass->Bounds.Origin;
	const FVector Eye = Camera->GetCameraLocation();
	const FVector ToGlass = Middle - Eye;
	const float Distance = ToGlass.Size();
	if (Distance < 1.0f || Distance > 700.0f
		|| FVector::DotProduct(Camera->GetCameraRotation().Vector(), ToGlass / Distance) < FMath::Cos(FMath::DegreesToRadians(20.0f)))
	{
		return false;
	}

	// With nothing between; not the player, nor whatever they are holding up, nor the frame round the glass
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MirrorLookedAt), false, this);
	Params.AddIgnoredActor(Mirror);
	if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		Params.AddIgnoredActor(Player);
		TArray<AActor*> Held;
		Player->GetAttachedActors(Held, true, true);
		Params.AddIgnoredActors(Held);
	}
	FHitResult Hit;
	return !GetWorld()->LineTraceSingleByChannel(Hit, Eye, Middle - ToGlass / Distance * 15.0f, ECC_Visibility, Params);
}

bool ASplineFollower::KeepInMirror(float DeltaSeconds)
{
	const UStaticMeshComponent* Glass = Mirror ? Mirror->FindComponentByClass<UStaticMeshComponent>() : nullptr;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Glass || !Glass->GetStaticMesh() || !Camera)
	{
		return false;
	}

	// The glass is the mesh's thinnest way through; of the other two, the one lying flattest is its width
	const FBox Local = Glass->GetStaticMesh()->GetBoundingBox();
	const FVector Size = Local.GetSize();
	const int32 Thin = (Size.X <= Size.Y && Size.X <= Size.Z) ? 0 : (Size.Y <= Size.Z ? 1 : 2);
	const FTransform& ToWorld = Glass->GetComponentTransform();
	const FVector Middle = ToWorld.TransformPosition(Local.GetCenter());
	FVector ThinAxis = FVector::ZeroVector;
	ThinAxis[Thin] = 1.0f;
	FVector Normal = ToWorld.TransformVectorNoScale(ThinAxis).GetSafeNormal2D();
	float HalfWidth = 0.0f;
	float Flattest = 2.0f;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		if (Axis == Thin)
		{
			continue;
		}
		FVector Half = FVector::ZeroVector;
		Half[Axis] = Size[Axis] * 0.5f;
		const FVector World = ToWorld.TransformVector(Half);
		const float Tilt = FMath::Abs(World.GetSafeNormal().Z);
		if (Tilt < Flattest)
		{
			Flattest = Tilt;
			HalfWidth = World.Size();
		}
	}

	const FVector Eye = Camera->GetCameraLocation();
	if (Normal.IsNearlyZero() || FVector::DistSquared2D(Eye, Middle) > FMath::Square(1500.0f))
	{
		return false;
	}
	if (FVector::DotProduct(Eye - Middle, Normal) < 0.0f)
	{
		Normal = -Normal;
	}
	const FVector Across = FVector::CrossProduct(FVector::UpVector, Normal);

	// Best a spot on the glass beside the player's own reflection, which would otherwise stand in front of
	// anything straight behind them; where their reflection is off the glass, the middle. Failing that,
	// any other spot across the glass, nearest that one first.
	const float Own = FVector::DotProduct(Eye - Middle, Across);
	const float Room = FMath::Max(HalfWidth - 12.0f, 0.0f);
	float Preferred = 0.0f;
	if (FMath::Abs(Own) <= HalfWidth + 10.0f)
	{
		Preferred = FMath::Clamp(Own >= 0.0f ? Own - 16.0f : Own + 16.0f, -Room, Room);
	}
	TArray<float, TInlineAllocator<24>> Spots;
	for (float Along = -Room; Along <= Room + KINDA_SMALL_NUMBER; Along += 4.0f)
	{
		Spots.Add(Along);
	}
	Spots.Sort([Preferred](float A, float B) { return FMath::Abs(A - Preferred) < FMath::Abs(B - Preferred); });
	Spots.Insert(Preferred, 0);

	// Whoever could stand in the way: the rest of the group, and the player, who shows in the glass too
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	TArray<TPair<FVector, float>, TInlineAllocator<8>> Blockers;
	for (TActorIterator<ASplineFollower> It(GetWorld()); It; ++It)
	{
		if (*It != this && !It->IsHidden())
		{
			Blockers.Emplace(It->GetActorLocation(), 45.0f);
		}
	}
	if (Player)
	{
		Blockers.Emplace(Player->GetActorLocation(), 35.0f);
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(KeepInMirror), false, this);
	Params.AddIgnoredActor(Mirror);
	if (Player)
	{
		Params.AddIgnoredActor(Player);
	}

	// The glass draws what is on screen from the screen itself before it looks anywhere else, and the
	// apparition is never on screen; so it has to stand out of view of someone looking at the glass, or the
	// glass shows whatever is behind it instead
	const FVector ToGlass = (Middle - Eye).GetSafeNormal2D();
	const float OutOfView = FMath::Cos(FMath::DegreesToRadians(FMath::Min(Camera->GetFOVAngle() * 0.5f + 10.0f, 89.0f)));

	FVector Aim = FVector::ZeroVector;
	FVector Target = FVector::ZeroVector;
	bool bPlaced = false;
	for (int32 Index = 0; Index < Spots.Num(); ++Index)
	{
		const float Along = Spots[Index];
		// Bounce the look off the glass at this spot: anywhere along the bounce reads there in the mirror
		const FVector Spot = Middle + Across * Along;
		const FVector Look = (Spot - Eye).GetSafeNormal2D();
		const FVector Bounce = (Look - 2.0f * FVector::DotProduct(Look, Normal) * Normal).GetSafeNormal2D();
		FVector Flat = Eye - Spot;
		Flat.Z = 0.0f;
		float Reach = FMath::Max(FVector::DotProduct(Flat, Bounce) + 50.0f, 110.0f);

		// No further than whatever the bounce runs into, or the glass would show that instead...
		float Limit = Reach + 300.0f;
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Spot + Normal * 20.0f, Spot + Bounce * (Limit + 40.0f), ECC_Visibility, Params))
		{
			Limit = FVector::DotProduct(Hit.ImpactPoint - Spot, Bounce) - 35.0f;
		}

		// ...and in front of anyone standing on it, not behind or inside them
		for (const TPair<FVector, float>& Blocker : Blockers)
		{
			FVector Off = Blocker.Key - Spot;
			Off.Z = 0.0f;
			const float Ahead = FVector::DotProduct(Off, Bounce);
			if (Ahead > 0.0f && (Off - Bounce * Ahead).Size() < Blocker.Value)
			{
				Limit = FMath::Min(Limit, Ahead - 50.0f);
			}
		}

		if (Index == 0)
		{
			// Somewhere to be if no spot does better
			Aim = Spot;
			Target = Spot + Bounce * FMath::Max(FMath::Min(Reach, Limit), 60.0f);
		}

		// Then as near the player as that leaves, out of their view of the glass
		for (float Out = FMath::Max(FMath::Min(Reach, Limit), 60.0f); Out <= Limit; Out += 20.0f)
		{
			const FVector At = Spot + Bounce * Out;
			if (FVector::DotProduct((At - Eye).GetSafeNormal2D(), ToGlass) < OutOfView)
			{
				Aim = Spot;
				Target = At;
				bPlaced = true;
				break;
			}
		}
		if (bPlaced)
		{
			break;
		}
	}

	Target.Z = GetActorLocation().Z;
	const FRotator Facing = (Aim - Target).GetSafeNormal2D().Rotation();

	if (DeltaSeconds < 0.0f)
	{
		SetActorLocationAndRotation(Target, Facing);
	}
	else
	{
		SetActorLocationAndRotation(FMath::VInterpTo(GetActorLocation(), Target, DeltaSeconds, 4.0f),
			FMath::RInterpTo(GetActorRotation(), Facing, DeltaSeconds, 6.0f));
	}
	return bPlaced;
}

void ASplineFollower::BeginPlay()
{
	Super::BeginPlay();

	if (bOnlyInReflections)
	{
		KeepOutOfPlayersView();
	}

	Spline = FindSpline();

	// Standing still is the pose to be in whether or not there is anywhere to go yet: most of these
	// start the level in a car with no leg assigned until the first scene ends. Fitted legs start out
	// standing on their own.
	SetUpFittedLegs();
	if (FittedMeshes.Num() == 0)
	{
		PushAnimation(false);
	}

	// Seated before getting here: a car's begin play can come first and put its passengers in
	if (bSeated)
	{
		ApplySeated();
	}

	if (!Spline)
	{
		UE_LOG(LogHorror_Game, Verbose, TEXT("'%s' has no path yet; waiting to be handed one."), *GetNameSafe(this));
		SetActorTickEnabled(false);
		return;
	}

	DistanceAlongPath = 0.0f;

	// Start from the top of the path rather than wherever the actor was dropped in the editor,
	// unless it is somewhere it belongs until its turn comes
	if (bSnapAtBeginPlay)
	{
		PlaceAt(0.0f);
	}

	TimeUntilStart = StartDelay;
	bMoving = bAutoStart;
}

void ASplineFollower::PushAnimation(bool bWalking)
{
	const bool bSitting = bSeated && SeatedPose;
	const int32 Wanted = bSitting ? 2 : (bWalking ? 1 : 0);
	if (Wanted == LastAnimState)
	{
		return;
	}
	LastAnimState = Wanted;

	// Standing with no idle to stand in: hold a frame of the walk rather than drop to the T-pose. On all
	// fours the idle is a standing one, so the crawl is held instead.
	UAnimSequenceBase* Gait = GaitClip();
	const bool bHeldPose = !bSitting && !bWalking && (!IdleAnimation || bCrawling) && Gait != nullptr;
	UAnimSequenceBase* Clip = bSitting ? SeatedPose.Get() : ((bWalking || bHeldPose) ? Gait : IdleAnimation.Get());

	TArray<USkeletalMeshComponent*> Meshes;
	GetComponents(Meshes);

	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (!Mesh)
		{
			continue;
		}

		// A person is built from more than one mesh and they do not share a skeleton: handing a
		// body walk to a face rig animates nothing and complains about it every frame.
		const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset();
		if (!Clip || !Asset || Asset->GetSkeleton() != Clip->GetSkeleton())
		{
			continue;
		}

		if (bHeldPose)
		{
			Mesh->PlayAnimation(Clip, false);
			Mesh->Stop();
			Mesh->SetPosition(Clip->GetPlayLength() * IdlePoseFraction, false);
		}
		else
		{
			Mesh->PlayAnimation(Clip, true);
			Mesh->SetPlayRate(bWalking ? WalkPlayRate : 1.0f);
		}
	}
}

bool ASplineFollower::AskCarToLetOut()
{
	ARideCar* Car = RiddenCar.Get();
	if (!bSeated || !Car)
	{
		return false;
	}

	// Already on the way out: the walk asked for now is taken up once standing outside
	if (!bClimbingOut)
	{
		bClimbingOut = Car->LetOut(this);
	}
	return bClimbingOut;
}

void ASplineFollower::FinishClimbingOut(const FTransform& StandAt)
{
	bClimbingOut = false;
	RiddenCar.Reset();

	LeaveSeat();
	if (GetAttachParentActor())
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}
	SetActorLocationAndRotation(StandAt.GetLocation(), FRotator(0.0f, StandAt.Rotator().Yaw, 0.0f), false, nullptr, ETeleportType::TeleportPhysics);

	// The leg starts at the door rather than wherever it was drawn to, so the walk carries on from
	// where the climb left off instead of jumping to the path's first point
	if (Spline && Spline->GetNumberOfSplinePoints() > 0)
	{
		Spline->SetLocationAtSplinePoint(0, StandAt.GetLocation(), ESplineCoordinateSpace::World, true);
		DistanceAlongPath = 0.0f;
		bFinished = false;
	}

	if (bStartAfterClimb)
	{
		bStartAfterClimb = false;
		TimeUntilStart = 0.0f;
		bMoving = Spline != nullptr;
		SetActorTickEnabled(true);
	}
}

USkeletalMeshComponent* ASplineFollower::GetBodyMesh() const
{
	for (const TWeakObjectPtr<USkeletalMeshComponent>& Weak : FittedMeshes)
	{
		if (USkeletalMeshComponent* Mesh = Weak.Get())
		{
			return Mesh;
		}
	}
	return nullptr;
}

UNpcWalkAnimInstance* ASplineFollower::GetBodyAnim() const
{
	USkeletalMeshComponent* Mesh = GetBodyMesh();
	return Mesh ? Cast<UNpcWalkAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
}

void ASplineFollower::GetBodyAnims(TArray<UNpcWalkAnimInstance*>& Out) const
{
	for (const TWeakObjectPtr<USkeletalMeshComponent>& Weak : FittedMeshes)
	{
		USkeletalMeshComponent* Mesh = Weak.Get();
		if (UNpcWalkAnimInstance* Anim = Mesh ? Cast<UNpcWalkAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
		{
			Out.Add(Anim);
		}
	}
}

void ASplineFollower::StartMoving()
{
	// Sitting in a car: it opens the door and lets this one out, and the walk starts from the door
	if (AskCarToLetOut())
	{
		bStartAfterClimb = true;
		return;
	}

	// Nothing can follow a path while it is bolted to something else, so riding ends here
	LeaveSeat();
	if (GetAttachParentActor())
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}

	bFinished = false;
	bMoving = true;
}

void ASplineFollower::SitIn(USceneComponent* Seat, UAnimSequenceBase* Pose, float ArmsDown)
{
	if (!Seat)
	{
		return;
	}

	// The seat says where the actor stands and which way it faces; the body hangs off the actor as always
	AttachToComponent(Seat, FAttachmentTransformRules(EAttachmentRule::SnapToTarget, EAttachmentRule::SnapToTarget, EAttachmentRule::KeepWorld, false));
	bMoving = false;

	bSeated = true;
	SeatedPose = Pose;
	SeatedArmsDown = ArmsDown;
	ApplySeated();
}

void ASplineFollower::LeaveSeat()
{
	if (!bSeated)
	{
		return;
	}

	bSeated = false;
	if (GetAttachParentActor())
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}
	ReleaseSeatedGrip();
	ApplySeated();
}

void ASplineFollower::SetSeatedGrip(const FNpcHandGrip& Left, const FNpcHandGrip& Right, const FHandGripShape& Shape)
{
	if (!bSeated)
	{
		return;
	}

	for (const TWeakObjectPtr<USkeletalMeshComponent>& Weak : FittedMeshes)
	{
		USkeletalMeshComponent* Mesh = Weak.Get();
		UNpcWalkAnimInstance* Legs = Mesh ? Cast<UNpcWalkAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
		if (!Legs || !Legs->bSeated)
		{
			continue;
		}

		const FTransform Frame = Mesh->GetComponentTransform();
		auto ToMesh = [&Frame](const FNpcHandGrip& World)
		{
			FNpcHandGrip Out;
			Out.Point = Frame.InverseTransformPosition(World.Point);
			Out.Along = Frame.InverseTransformVectorNoScale(World.Along);
			Out.Elbow = Frame.InverseTransformPosition(World.Elbow);
			return Out;
		};
		Legs->LeftGrip = ToMesh(Left);
		Legs->RightGrip = ToMesh(Right);
		Legs->GripShape = Shape;
		Legs->bGripBothHands = true;
	}
}

void ASplineFollower::ReleaseSeatedGrip()
{
	for (const TWeakObjectPtr<USkeletalMeshComponent>& Weak : FittedMeshes)
	{
		USkeletalMeshComponent* Mesh = Weak.Get();
		if (UNpcWalkAnimInstance* Legs = Mesh ? Cast<UNpcWalkAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
		{
			Legs->bGripBothHands = false;
		}
	}
}

void ASplineFollower::ApplySeated()
{
	for (const TWeakObjectPtr<USkeletalMeshComponent>& Weak : FittedMeshes)
	{
		USkeletalMeshComponent* Mesh = Weak.Get();
		UNpcWalkAnimInstance* Legs = Mesh ? Cast<UNpcWalkAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
		if (!Legs)
		{
			continue;
		}

		const bool bFits = SeatedPose && Mesh->GetSkeletalMeshAsset() && Mesh->GetSkeletalMeshAsset()->GetSkeleton() == SeatedPose->GetSkeleton();
		Legs->bSeated = bSeated && bFits;
		Legs->SeatedAnimation = bFits ? SeatedPose.Get() : nullptr;
		Legs->SeatedArmsDown = SeatedArmsDown;
		Legs->bWalking = false;
	}

	// Meshes playing clips directly are told on the next push
	if (FittedMeshes.Num() == 0)
	{
		LastAnimState = -1;
		PushAnimation(false);
	}
}

void ASplineFollower::SetPath(AActor* NewPath, bool bStartNow)
{
	// A path to walk ends any coming at the player
	bApproaching = false;
	bApproachMoving = false;

	// Mid-walk: queue it. Starting it here would place the walker on the new leg's first point,
	// which is where this leg ends — the length of a corridor away from where it actually is.
	if (Spline && bMoving && !bFinished && NewPath != Path)
	{
		PathQueue.Add(NewPath);
		return;
	}

	Path = NewPath;
	Spline = FindSpline();

	if (!Spline)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s' was handed '%s', which carries no spline to walk."),
			*GetNameSafe(this), *GetNameSafe(NewPath));
		return;
	}

	// Still in a car: the leg is taken up from the door once out
	if (bSeated && RiddenCar.IsValid())
	{
		DistanceAlongPath = 0.0f;
		bFinished = false;
		SetActorTickEnabled(true);
		if (AskCarToLetOut())
		{
			bStartAfterClimb = bStartNow;
			return;
		}
	}

	// A new leg starts at its own first point. Standing the walker there rather than leaving it
	// where the last leg ended keeps the two from drifting apart over an evening of them.
	DistanceAlongPath = 0.0f;
	bFinished = false;
	TimeUntilStart = StartDelay;
	SetActorTickEnabled(true);

	LeaveSeat();
	if (GetAttachParentActor())
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}

	PlaceAt(0.0f);
	bMoving = bStartNow;
}

void ASplineFollower::SetWalkPlayRate(float Rate)
{
	TArray<USkeletalMeshComponent*> Meshes;
	GetComponents(Meshes);

	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (Mesh && WalkAnimation && Mesh->GetSkeletalMeshAsset()
			&& Mesh->GetSkeletalMeshAsset()->GetSkeleton() == WalkAnimation->GetSkeleton())
		{
			Mesh->SetPlayRate(Rate);
		}
	}
}

void ASplineFollower::TakeQueuedPath()
{
	if (PathQueue.Num() == 0)
	{
		return;
	}

	AActor* Next = PathQueue[0];
	PathQueue.RemoveAt(0);
	SetPath(Next, true);
}

void ASplineFollower::StopMoving()
{
	bMoving = false;
}

float ASplineFollower::GetProgress() const
{
	if (!Spline)
	{
		return 0.0f;
	}

	const float Length = Spline->GetSplineLength();
	return Length > 0.0f ? FMath::Clamp(DistanceAlongPath / Length, 0.0f, 1.0f) : 0.0f;
}

void ASplineFollower::JumpTo(float Distance)
{
	if (!Spline)
	{
		return;
	}

	DistanceAlongPath = FMath::Clamp(Distance, 0.0f, Spline->GetSplineLength());
	TimeUntilStart = 0.0f;
	PlaceAt(DistanceAlongPath);
}

void ASplineFollower::SnapToPath()
{
	if (USplineComponent* Found = FindSpline())
	{
		Spline = Found;
		PlaceAt(DistanceAlongPath);
	}
}

void ASplineFollower::PlaceAt(float Distance, float DeltaSeconds)
{
	if (!Spline)
	{
		return;
	}

	const FVector Location = Spline->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);

	if (!bOrientToPath)
	{
		SetActorLocation(Location);
		return;
	}

	// Look up the path rather than at the ground underfoot, so corners are turned into and not
	// discovered. Near the end there is nothing ahead to look at, so the tangent has the last word.
	//
	// Not the tangent at the very end, though: the last point has no way out of it, and the spline
	// reports no direction there at all. Read as a heading that is due east, so everyone arriving
	// anywhere used to swing round to face the same wall. A centimetre short of the end still
	// knows which way the path came in.
	const float Length = Spline->GetSplineLength();
	const float Sample = FMath::Clamp(Distance, 0.0f, FMath::Max(Length - 1.0f, 0.0f));
	FVector Facing = Spline->GetDirectionAtDistanceAlongSpline(Sample, ESplineCoordinateSpace::World);

	if (LookAhead > 0.0f)
	{
		const float Ahead = FMath::Min(Distance + LookAhead, Length);
		const FVector Eye = Spline->GetLocationAtDistanceAlongSpline(Ahead, ESplineCoordinateSpace::World);
		const FVector ToEye = Eye - Location;

		if (ToEye.SizeSquared2D() > 1.0f)
		{
			Facing = ToEye;
		}
	}

	// A path with no length, or a point it cannot say anything about: stand as we are
	if (Facing.SizeSquared2D() < KINDA_SMALL_NUMBER)
	{
		SetActorLocation(Location);
		return;
	}

	const float Target = Facing.Rotation().Yaw;

	// Dropped onto a leg rather than walking it: face the way it goes and be done
	if (DeltaSeconds < 0.0f || TurnRate <= 0.0f)
	{
		FacingError = 0.0f;
		SetActorLocationAndRotation(Location, FRotator(0.0f, Target, 0.0f));
		return;
	}

	const float Yaw = FMath::FixedTurn(GetActorRotation().Yaw, Target, TurnRate * DeltaSeconds);
	FacingError = FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, Target));
	SetActorLocationAndRotation(Location, FRotator(0.0f, Yaw, 0.0f));
}

UAnimSequenceBase* ASplineFollower::GaitClip() const
{
	return (bCrawling && CrawlAnimation) ? CrawlAnimation.Get() : WalkAnimation.Get();
}

bool ASplineFollower::MeasureClip(const UAnimSequenceBase* Clip, float& OutSpeed, FVector& OutAxis)
{
	// The clip's own pace, read off its root. An in-place clip keeps its travel there and locks the
	// root on playback; one that walks off on its pelvis instead has nothing here to measure, and its
	// stride cannot be stretched without dragging the body along with it.
	if (!Clip)
	{
		return false;
	}

	const double Length = Clip->GetPlayLength();
	const FVector Travelled =
		Clip->ExtractRootTrackTransform(FAnimExtractContext(Length), nullptr).GetTranslation()
		- Clip->ExtractRootTrackTransform(FAnimExtractContext(0.0), nullptr).GetTranslation();

	if (Length <= 0.0 || Travelled.Size2D() < 10.0)
	{
		return false;
	}

	OutSpeed = static_cast<float>(Travelled.Size2D() / Length);
	OutAxis = Travelled.GetSafeNormal2D();
	return true;
}

void ASplineFollower::SetUpFittedLegs()
{
	FittedMeshes.Reset();
	ClipSpeed = 0.0f;

	if (!bFitStrideToPace || !WalkAnimation)
	{
		return;
	}

	float Measured = 0.0f;
	FVector Axis = FVector::YAxisVector;
	if (!MeasureClip(WalkAnimation, Measured, Axis))
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s': walk '%s' carries no travel on its root, so its stride cannot be fitted to the pace. Use an in-place _RM clip; playing it at WalkPlayRate instead."),
			*GetNameSafe(this), *GetNameSafe(WalkAnimation));
		return;
	}

	TArray<USkeletalMeshComponent*> Meshes;
	GetComponents(Meshes);

	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		// Only the meshes the walk was made for; a face rig has a skeleton of its own
		const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		if (!Asset || Asset->GetSkeleton() != WalkAnimation->GetSkeleton())
		{
			continue;
		}

		Mesh->SetAnimInstanceClass(UNpcWalkAnimInstance::StaticClass());
		UNpcWalkAnimInstance* Legs = Cast<UNpcWalkAnimInstance>(Mesh->GetAnimInstance());
		if (!Legs)
		{
			continue;
		}

		Legs->BlendTime = WalkBlendTime;
		FittedMeshes.Add(Mesh);
	}

	ApplyGait(false);
}

void ASplineFollower::ApplyGait(bool bBlend)
{
	UAnimSequenceBase* Clip = GaitClip();
	float Measured = 0.0f;
	FVector Axis = FVector::YAxisVector;
	if (FittedMeshes.Num() == 0 || !MeasureClip(Clip, Measured, Axis))
	{
		if (Clip && FittedMeshes.Num() > 0)
		{
			UE_LOG(LogHorror_Game, Warning, TEXT("'%s': '%s' carries no travel on its root; keeping the gait it had."), *GetNameSafe(this), *GetNameSafe(Clip));
		}
		return;
	}

	// A mesh drawn bigger than it was built covers more ground for the same clip: the ghost is a
	// MetaHuman-sized rig scaled up to its own height
	const USkeletalMeshComponent* First = FittedMeshes[0].Get();
	const float MeshScale = First ? FMath::Max(static_cast<float>(First->GetComponentScale().Z), 0.01f) : 1.0f;
	ClipSpeed = Measured * MeshScale;

	for (const TWeakObjectPtr<USkeletalMeshComponent>& Weak : FittedMeshes)
	{
		USkeletalMeshComponent* Mesh = Weak.Get();
		UNpcWalkAnimInstance* Legs = Mesh ? Cast<UNpcWalkAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
		if (!Legs)
		{
			continue;
		}

		// On all fours the stand is the crawl held still; the idle clip is a standing one
		const bool bIdleFits = !bCrawling && IdleAnimation && IdleAnimation->GetSkeleton() == Clip->GetSkeleton();
		Legs->WalkAnimation = Clip;
		Legs->StandAnimation = bIdleFits ? IdleAnimation.Get() : nullptr;
		Legs->StandPoseTime = Clip->GetPlayLength() * IdlePoseFraction;
		Legs->StrideAxis = Axis;

		// The hips come down for a long stride by bending the legs under them, which on all fours
		// would fold the knees through the floor
		Legs->MaxPelvisDrop = bCrawling ? 0.0f : GetDefault<UNpcWalkAnimInstance>()->MaxPelvisDrop;

		if (bBlend)
		{
			Legs->CarryPose(FTransform::Identity, CrawlBlendTime);
		}
	}
}

void ASplineFollower::SetCrawling(bool bCrawl)
{
	if (bCrawl == bCrawling)
	{
		return;
	}

	if (bCrawl && !CrawlAnimation)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s' was asked to crawl but has no CrawlAnimation."), *GetNameSafe(this));
	}

	bCrawling = bCrawl;
	ApplyGait(true);

	// Clips played directly are swapped on the next push
	LastAnimState = -1;
}

void ASplineFollower::ApproachPlayer(bool bCrawl)
{
	LeaveSeat();
	if (GetAttachParentActor())
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}

	SetCrawling(bCrawl);

	PathQueue.Reset();
	bMoving = false;
	TimeUntilStart = 0.0f;
	bApproaching = true;
	bApproachArrived = false;
	SetActorTickEnabled(true);
}

void ASplineFollower::StopApproach()
{
	bApproaching = false;
	bApproachMoving = false;
}

float ASplineFollower::Approach(float DeltaSeconds)
{
	bApproachMoving = false;

	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player || DeltaSeconds <= 0.0f)
	{
		return 0.0f;
	}

	const FVector Here = GetActorLocation();
	const FVector ToPlayer = FVector(Player->GetActorLocation() - Here) * FVector(1.0, 1.0, 0.0);
	const float Distance = static_cast<float>(ToPlayer.Size());

	// Always turned towards them, at the pace a body turns
	const float Target = Distance > 1.0f ? static_cast<float>(ToPlayer.Rotation().Yaw) : GetActorRotation().Yaw;
	const float Yaw = TurnRate > 0.0f ? FMath::FixedTurn(GetActorRotation().Yaw, Target, TurnRate * DeltaSeconds) : Target;
	FacingError = FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, Target));

	if (Distance <= ApproachStopDistance)
	{
		SetActorRotation(FRotator(0.0f, Yaw, 0.0f));
		if (!bApproachArrived)
		{
			bApproachArrived = true;
			OnApproachReached.Broadcast();
		}
		return 0.0f;
	}
	bApproachArrived = false;

	// Slow while still coming round, so it never slides sideways at them
	float Pace = GaitSpeed() * FMath::GetMappedRangeValueClamped(FVector2f(15.0f, 75.0f), FVector2f(1.0f, CorneringSpeed), FacingError);
	const float Step = FMath::Min(Pace * DeltaSeconds, Distance - ApproachStopDistance);
	FVector Next = Here + FRotator(0.0f, Yaw, 0.0f).Vector() * Step;

	// Keep to the floor underfoot: the way to the player is not a path anyone drew at the right height
	if (UWorld* World = GetWorld())
	{
		FCollisionQueryParams Query(SCENE_QUERY_STAT(ApproachFloor), false, this);
		Query.AddIgnoredActor(Player);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Next + FVector(0.0, 0.0, 50.0), Next - FVector(0.0, 0.0, 150.0), ECC_Visibility, Query))
		{
			Next.Z = Hit.ImpactPoint.Z;
		}
	}

	SetActorLocationAndRotation(Next, FRotator(0.0f, Yaw, 0.0f));
	bApproachMoving = Step > 0.0f;
	return Step / DeltaSeconds;
}

void ASplineFollower::DriveFittedLegs(float Pace)
{
	if (FittedMeshes.Num() == 0 || ClipSpeed <= 0.0f)
	{
		return;
	}

	// Share the difference between the path's pace and the clip's between a longer stride and a quicker
	// one, the way a person speeds up, so neither stretches far. Whatever the stride cannot take up
	// within its limits goes on the play rate, so the planted foot still keeps pace with the ground.
	// A crawl only ever quickens: its stride would be stretched on the legs alone.
	const bool bWalking = Pace > UE_KINDA_SMALL_NUMBER;
	const float Ratio = Pace / ClipSpeed;
	const float Stride = (bWalking && !bCrawling) ? FMath::Clamp(FMath::Sqrt(Ratio), MinStrideScale, MaxStrideScale) : 1.0f;
	const float Rate = bWalking ? Ratio / Stride : 1.0f;

	for (const TWeakObjectPtr<USkeletalMeshComponent>& Weak : FittedMeshes)
	{
		USkeletalMeshComponent* Mesh = Weak.Get();
		UNpcWalkAnimInstance* Legs = Mesh ? Cast<UNpcWalkAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
		if (!Legs)
		{
			continue;
		}

		Legs->bWalking = bWalking;

		// On stopping, leave the last stride in place: the walk is still being blended out on it
		if (bWalking)
		{
			Legs->PlayRate = Rate;
			Legs->StrideScale = Stride;
		}
	}
}

void ASplineFollower::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Coming at the player takes over from the path altogether
	const float Pace = bApproaching ? Approach(DeltaSeconds) : Travel(DeltaSeconds);

	if (FittedMeshes.Num() == 0)
	{
		// The legs follow whatever the actor is actually doing, which includes standing through the
		// wait before it sets off and standing again the moment it arrives
		const bool bGoing = bApproaching ? bApproachMoving : IsMoving();
		PushAnimation(bGoing);
		if (bGoing)
		{
			// Hurrying is the same walk taken quicker, so the feet keep up with the ground
			SetWalkPlayRate(PathQueue.Num() > 0 ? WalkPlayRate * CatchUpSpeed : WalkPlayRate);
		}
	}

	DriveFittedLegs(Pace);

	if (bWaitingToBeSeen)
	{
		// The first look at the glass from somewhere it can be seen in it brings it there
		if (IsMirrorLookedAt() && KeepInMirror(-1.0f))
		{
			bWaitingToBeSeen = false;
			bSeenOnce = true;
			SeenTimeLeft = ShowOnceWhenSeen;
			KeepOutOfPlayersView();
			Super::SetActorHiddenInGame(false);
		}
	}
	else if (SeenTimeLeft > 0.0f)
	{
		SeenTimeLeft -= DeltaSeconds;
		if (SeenTimeLeft <= 0.0f)
		{
			Super::SetActorHiddenInGame(true);
		}
	}

	if (bOnlyInReflections && Mirror && !IsHidden())
	{
		KeepInMirror(DeltaSeconds);
	}
}

float ASplineFollower::Travel(float DeltaSeconds)
{
	if (!Spline || !bMoving)
	{
		return 0.0f;
	}

	if (TimeUntilStart > 0.0f)
	{
		TimeUntilStart -= DeltaSeconds;
		return 0.0f;
	}

	float Pace = PathQueue.Num() > 0 ? GaitSpeed() * CatchUpSpeed : GaitSpeed();

	// Ease off while still swinging round to the new heading, so the walk never carries anyone
	// sideways down a corridor they are not yet facing
	Pace *= FMath::GetMappedRangeValueClamped(FVector2f(15.0f, 75.0f), FVector2f(1.0f, CorneringSpeed), FacingError);

	// Slower on a stair: the path rises or falls steeply there. Looked at a little ahead, so the
	// slowing starts on the first step rather than half way up.
	{
		const float Ahead = FMath::Min(DistanceAlongPath + 30.0f, Spline->GetSplineLength());
		const FVector Here = Spline->GetDirectionAtDistanceAlongSpline(DistanceAlongPath, ESplineCoordinateSpace::World);
		const FVector There = Spline->GetDirectionAtDistanceAlongSpline(Ahead, ESplineCoordinateSpace::World);
		const bool bStair = FMath::Max(FMath::Abs(Here.Z), FMath::Abs(There.Z)) > 0.3f;
		StairEase = FMath::FInterpConstantTo(StairEase, bStair ? 1.0f : 0.0f, DeltaSeconds, 3.0f);
		Pace *= FMath::Lerp(1.0f, StairSpeedScale, StairEase);
	}

	if (PaceCap >= 0.0f)
	{
		Pace = FMath::Min(Pace, PaceCap);
	}

	DistanceAlongPath += Pace * DeltaSeconds;

	const float Length = Spline->GetSplineLength();

	if (DistanceAlongPath >= Length)
	{
		if (bLoop)
		{
			DistanceAlongPath = Length > 0.0f ? FMath::Fmod(DistanceAlongPath, Length) : 0.0f;
		}
		else
		{
			// Come to rest exactly on the last point rather than somewhere past it
			DistanceAlongPath = Length;
			bMoving = false;
			PlaceAt(DistanceAlongPath, DeltaSeconds);

			if (!bFinished)
			{
				bFinished = true;
				OnPathFinished.Broadcast();

				// Arrival is the cue for whatever gets said on arriving
				if (StartDialogue)
				{
					StartDialogue->Play();
				}
			}

			TakeQueuedPath();
			return Pace;
		}
	}

	PlaceAt(DistanceAlongPath, DeltaSeconds);
	return Pace;
}
