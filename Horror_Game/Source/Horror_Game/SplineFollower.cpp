// Copyright Epic Games, Inc. All Rights Reserved.

#include "SplineFollower.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineComponent.h"
#include "DialogueSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Horror_Game.h"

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

void ASplineFollower::BeginPlay()
{
	Super::BeginPlay();

	Spline = FindSpline();

	// Standing still is the pose to be in whether or not there is anywhere to go yet: most of these
	// start the level in a car with no leg assigned until the first scene ends.
	PushAnimation(false);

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
	const int32 Wanted = bWalking ? 1 : 0;
	if (Wanted == LastAnimState)
	{
		return;
	}
	LastAnimState = Wanted;

	// Standing with no idle to stand in: hold a frame of the walk rather than drop to the T-pose
	const bool bHeldPose = !bWalking && !IdleAnimation && WalkAnimation != nullptr;
	UAnimSequenceBase* Clip = bWalking ? WalkAnimation : (bHeldPose ? WalkAnimation : IdleAnimation);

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

void ASplineFollower::StartMoving()
{
	// Nothing can follow a path while it is bolted to something else, so riding ends here
	if (GetAttachParentActor())
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}

	bFinished = false;
	bMoving = true;
}

void ASplineFollower::SetPath(AActor* NewPath, bool bStartNow)
{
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

	// A new leg starts at its own first point. Standing the walker there rather than leaving it
	// where the last leg ended keeps the two from drifting apart over an evening of them.
	DistanceAlongPath = 0.0f;
	bFinished = false;
	TimeUntilStart = StartDelay;
	SetActorTickEnabled(true);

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

void ASplineFollower::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// The legs follow whatever the actor is actually doing, which includes standing through the
	// wait before it sets off and standing again the moment it arrives
	PushAnimation(IsMoving());
	if (IsMoving())
	{
		// Hurrying is the same walk taken quicker, so the feet keep up with the ground
		SetWalkPlayRate(PathQueue.Num() > 0 ? WalkPlayRate * CatchUpSpeed : WalkPlayRate);
	}

	if (!Spline || !bMoving)
	{
		return;
	}

	if (TimeUntilStart > 0.0f)
	{
		TimeUntilStart -= DeltaSeconds;
		return;
	}

	float Pace = PathQueue.Num() > 0 ? Speed * CatchUpSpeed : Speed;

	// Ease off while still swinging round to the new heading, so the walk never carries anyone
	// sideways down a corridor they are not yet facing
	Pace *= FMath::GetMappedRangeValueClamped(FVector2f(15.0f, 75.0f), FVector2f(1.0f, CorneringSpeed), FacingError);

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
			return;
		}
	}

	PlaceAt(DistanceAlongPath, DeltaSeconds);
}
