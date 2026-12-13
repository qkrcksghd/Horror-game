// Copyright Epic Games, Inc. All Rights Reserved.

#include "RideCar.h"
#include "Algo/Reverse.h"
#include "AnimationRuntime.h"
#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DialogueSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Horror_Game.h"
#include "Horror_GameCharacter.h"
#include "HorrorSaveGame.h"
#include "InstancedFoliageActor.h"
#include "Kismet/GameplayStatics.h"
#include "LevelTransitionZone.h"
#include "NpcWalkAnimInstance.h"
#include "SkipPromptWidget.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

namespace
{
	const FName PelvisBone(TEXT("pelvis"));

	/** The hand that reaches for the door in the clip, which climbs in on the left */
	const FName DoorHandBone(TEXT("hand_l"));

	/**
	 *  Eases out onto 1 having first gone Overshoot past it, the way a door swung open rides past its
	 *  stop on the check strap and comes back. This is the back easing 1 + (S + 1)(U - 1)^3 + S(U - 1)^2,
	 *  whose swing past 1 is 4S^3 / 27(S + 1)^2, with S found for the overshoot asked for.
	 */
	float EaseOutPast(float U, float Overshoot)
	{
		float Lo = 0.0f;
		float Hi = 6.0f;
		for (int32 Step = 0; Step < 24; ++Step)
		{
			const float Mid = (Lo + Hi) * 0.5f;
			const float Past = 4.0f * Mid * Mid * Mid / (27.0f * FMath::Square(Mid + 1.0f));
			(Past < Overshoot ? Lo : Hi) = Mid;
		}
		const float V = FMath::Clamp(U, 0.0f, 1.0f) - 1.0f;
		return 1.0f + (Lo + 1.0f) * V * V * V + Lo * V * V;
	}

	/** Turns the clip's car, which faces +X, onto the seated pose's, which faces +Y like the people's skeleton */
	const FQuat ClipTurn(FVector::ZAxisVector, UE_HALF_PI);

	/** Where a bone is in a clip's component space at a moment: its own transform under every parent's */
	bool BoneInClip(const UAnimSequenceBase* Clip, FName Bone, float Time, FVector& Out)
	{
		const UAnimSequence* Sequence = Cast<UAnimSequence>(Clip);
		const USkeleton* Skeleton = Sequence ? Sequence->GetSkeleton() : nullptr;
		if (!Skeleton)
		{
			return false;
		}
		const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
		int32 Index = Ref.FindBoneIndex(Bone);
		if (Index == INDEX_NONE)
		{
			return false;
		}

		FTransform Total = FTransform::Identity;
		const FAnimExtractContext Context(static_cast<double>(Time));
		for (; Index != INDEX_NONE; Index = Ref.GetParentIndex(Index))
		{
			// A bone the clip has no track for is left where the reference pose has it
			FTransform Local = Ref.GetRefBonePose()[Index];
			Sequence->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Index), Context, false);
			Total = Total * Local;
		}
		Out = Total.GetLocation();
		return true;
	}

	bool IsRightSide(int32 Seat) { return Seat == 1 || Seat == 3; }
}

ARideCar::ARideCar()
{
	// The pack's SUV: its driver sat with his feet here and his hands on a wheel just ahead and up
	CarBody = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("CarBody"));
	CarBody->SetupAttachment(Base);

	// Nothing should land on the car or be stopped by it: the riders are bolted in, and the ground
	// under the wheels is found by tracing straight through it
	CarBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Where the pack's SUV puts its own wheel (BP_SUV_Child, read off a spawned one: the base car's 84 is the
	// hatchback's, low enough to sink the wheel under this dash), in front of the gauges, its rim's middle
	// at about (38, -44, 118)
	SteeringWheel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SteeringWheel"));
	SteeringWheel->SetupAttachment(CarBody);
	SteeringWheel->SetRelativeLocationAndRotation(FVector(60.2f, -44.17f, 110.13f), FRotator(-20.0f, 0.0f, 0.0f));
	SteeringWheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	auto MakeSeat = [this](const TCHAR* Name, const FVector& At)
	{
		USceneComponent* Seat = CreateDefaultSubobject<USceneComponent>(Name);
		Seat->SetupAttachment(CarBody);
		Seat->SetRelativeLocation(At);
		return Seat;
	};
	// The front ones where the pack's SUV sits its driver (BP_SUV_Child), mirrored for the passenger: the
	// middle of each front seat, half way between its bolsters at y 22 and 71. The pack has nobody in the
	// back, so those are the middles of the outer places on the bench, between its bolsters at y 18 and 67
	// and its headrests.
	SeatDriver = MakeSeat(TEXT("SeatDriver"), FVector(7.15f, -45.89f, -8.88f));
	SeatPassenger = MakeSeat(TEXT("SeatPassenger"), FVector(7.15f, 45.89f, -8.88f));
	SeatRearLeft = MakeSeat(TEXT("SeatRearLeft"), FVector(-72.0f, -43.5f, -22.0f));
	SeatRearRight = MakeSeat(TEXT("SeatRearRight"), FVector(-72.0f, 43.5f, -22.0f));

	// Measured off this SUV's mesh. Front cushions are flat at z 73 with the backrest's face at x -21 by the
	// hips; the back ones at z 72 and x -120. The floor is at 47 everywhere but the drivers' footwells, 35
	// past x 75 behind a bump at 70. The roof is 164-168 over the front seats, 172 over the back. The
	// people's hips sit 11-14 cm above the bottom of their seat and 12-19 in front of their back.
	// Hips and floors below are from each seat's point.
	auto MakeFit = [](const FVector& Hip, float Recline, float Floor, float FeetReach)
	{
		FRideSeatFit Fit;
		Fit.Hip = Hip;
		Fit.Recline = Recline;
		Fit.Floor = Floor;
		Fit.FeetReach = FeetReach;
		return Fit;
	};
	// Hips at about (-7.2, 77.3): 14 cm in front of the backrest, in line with the wheel, leant back a little,
	// so the elbows bend (shoulder to hand 46 of 53), the thighs keep 26 cm under the rim and a tall driver's
	// head 3.5 cm under the roof; feet on the pedals in the footwell (35)
	DriverSeatFit = MakeFit(FVector(-14.35f, 0.0f, 86.18f), 10.0f, 43.88f, 0.0f);
	// Hips at (-9.5, 81): back against the backrest; ankles no further than x 52, short of the bump
	PassengerSeatFit = MakeFit(FVector(-16.65f, 0.0f, 89.88f), 10.0f, 55.88f, 61.5f);
	// Hips at (-110, 81.5) against the backrest, leant back to it; ankles no further than x -45, the toes
	// short of the front seat's back
	RearSeatFit = MakeFit(FVector(-38.0f, 0.0f, 103.5f), 16.0f, 69.0f, 65.0f);

	// Night driving, from where the pack's SUV has its lamps. The scene's exposure is locked for moonlight,
	// so these are a long way under a real car's; tune them in play, not in the editor viewport, which
	// exposes for itself.
	auto MakeHeadlight = [this](const TCHAR* Name, float Side)
	{
		USpotLightComponent* Light = CreateDefaultSubobject<USpotLightComponent>(Name);
		Light->SetupAttachment(CarBody);
		Light->SetRelativeLocationAndRotation(FVector(196.98f, Side * 70.04f, 69.25f), FRotator(-4.0f, 0.0f, 0.0f));
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(400.0f);
		Light->SetOuterConeAngle(32.0f);
		Light->SetInnerConeAngle(16.0f);
		Light->SetAttenuationRadius(4000.0f);
		Light->SetCastShadows(false);
		return Light;
	};
	HeadlightLeft = MakeHeadlight(TEXT("HeadlightLeft"), -1.0f);
	HeadlightRight = MakeHeadlight(TEXT("HeadlightRight"), 1.0f);

	// Heard down the road, not across the valley: full within a few metres, gone at thirty
	Engine = CreateDefaultSubobject<UAudioComponent>(TEXT("Engine"));
	Engine->SetupAttachment(CarBody);
	Engine->SetRelativeLocation(FVector(127.14f, 0.0f, 113.26f));
	Engine->bAutoActivate = false;
	Engine->bOverrideAttenuation = true;
	Engine->AttenuationOverrides.bAttenuate = true;
	Engine->AttenuationOverrides.bSpatialize = true;
	Engine->AttenuationOverrides.AttenuationShape = EAttenuationShape::Sphere;
	Engine->AttenuationOverrides.AttenuationShapeExtents = FVector(400.0f, 0.0f, 0.0f);
	Engine->AttenuationOverrides.FalloffDistance = 3000.0f;

	// A car leads into its bends and does not stop to square up to them the way a person does
	TurnRate = 120.0f;
	LookAhead = 400.0f;
	CorneringSpeed = 0.6f;

	// Seated, none of these does anything else: the legs are off, so even Space is no jump
	SkipKeys = { EKeys::SpaceBar, EKeys::Enter, EKeys::Gamepad_FaceButton_Bottom };
	SkipPrompt = FText::FromString(TEXT("Space 길게 눌러 건너뛰기"));

	UseKeys = { EKeys::F, EKeys::Gamepad_FaceButton_Left };
	GetInPrompt = FText::FromString(TEXT("[F] 타기"));
	GetOutPrompt = FText::FromString(TEXT("[F] 내리기"));
}

void ARideCar::BeginPlay()
{
	Super::BeginPlay();

	ReadRig();
	ReadClip();
	SteeringWheelRest = SteeringWheel->GetRelativeRotation();
	ClearFoliageUnderDrive();
	SkipPromptFor = SkipPromptAtStart;

	OnPathFinished.AddDynamic(this, &ARideCar::HandleArrived);

	// Nothing in the road until the car comes round to it
	if (CrashGhost)
	{
		CrashGhost->SetActorHiddenInGame(true);
	}

	if (ExitAfterDialogue)
	{
		ExitAfterDialogue->OnDialogueFinished.AddDynamic(this, &ARideCar::HandleExitDialogueFinished);
	}

	// Everyone, or just those who got here first while the rest walk up
	if (bSeatRidersAtStart || AlreadySeated.Num() > 0)
	{
		SeatPeople();
	}
	TrySeatPlayer();
	UpdateSeatFits();

	LastLocation = GetActorLocation();
	LastYaw = GetActorRotation().Yaw;
	bHasLast = true;
	UpdateGround(-1.0f);
	UpdateDriverHands();

	// Already running when the scene opens: everyone is in and the car is about to pull away
	if (bEngineRunningAtStart && EngineLoop)
	{
		Engine->SetSound(EngineLoop);
		Engine->SetVolumeMultiplier(EngineVolume);
		Engine->SetPitchMultiplier(EngineIdlePitch);
		Engine->Play();
		bEngineRunning = true;
	}
}

void ARideCar::ReadRig()
{
	Wheels.Reset();
	for (FDoor& Door : Doors)
	{
		Door = FDoor();
	}

	const USkeletalMesh* Mesh = Cast<USkeletalMesh>(CarBody->GetSkinnedAsset());
	if (!Mesh)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s' has no car mesh on its CarBody."), *GetNameSafe(this));
		return;
	}
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();

	// Sorted by where they are rather than trusted by name: front is +X, left is -Y
	TArray<FWheel> Found;
	for (int32 Index = 0; Index < Ref.GetNum(); ++Index)
	{
		const FName Name = Ref.GetBoneName(Index);
		const FString Text = Name.ToString();
		const FTransform Rest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Index);
		if (Text.Contains(TEXT("Wheel")))
		{
			Found.Add({ Name, Rest });
		}
		else if (Text.Contains(TEXT("Door")))
		{
			// Hinged at the front edge: a front door's hinge is ahead of the middle of the car, a rear one's behind it
			const bool bLeft = Rest.GetLocation().Y < 0.0;
			const bool bFront = Rest.GetLocation().X > -20.0;
			FDoor& Door = Doors[(bFront ? 0 : 2) + (bLeft ? 0 : 1)];
			Door.Bone = Name;
			Door.Rest = Rest;
			Door.bValid = true;
		}
	}

	if (Found.Num() != 4)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s': expected four wheel bones on '%s', found %d; the wheels will not turn."),
			*GetNameSafe(this), *GetNameSafe(Mesh), Found.Num());
		return;
	}

	Found.Sort([](const FWheel& A, const FWheel& B)
	{
		const bool AFront = A.Rest.GetLocation().X > 0.0;
		const bool BFront = B.Rest.GetLocation().X > 0.0;
		if (AFront != BFront)
		{
			return AFront;
		}
		return A.Rest.GetLocation().Y < B.Rest.GetLocation().Y;
	});
	Wheels = Found;

	Wheelbase = FMath::Max(1.0, (Wheels[0].Rest.GetLocation().X + Wheels[1].Rest.GetLocation().X - Wheels[2].Rest.GetLocation().X - Wheels[3].Rest.GetLocation().X) * 0.5);
	Track = FMath::Max(1.0, FMath::Abs(Wheels[1].Rest.GetLocation().Y - Wheels[0].Rest.GetLocation().Y));
}

bool ARideCar::ReadClip()
{
	if (bClipRead)
	{
		return true;
	}
	if (!EnterAnimation || !SeatedAnimation)
	{
		return false;
	}

	ClipLength = EnterAnimation->GetPlayLength();
	if (ClipLength <= 0.0f
		|| !BoneInClip(EnterAnimation, PelvisBone, 0.0f, ClipPelvisStart)
		|| !BoneInClip(EnterAnimation, PelvisBone, ClipLength, ClipPelvisEnd)
		|| !BoneInClip(EnterAnimation, PelvisBone, FMath::Min(ClimbOutUntil, ClipLength), ClipPelvisOut)
		|| !BoneInClip(SeatedAnimation, PelvisBone, 0.0f, SeatPelvis))
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s': could not read the hips off '%s' or '%s'; people will pop in and out of the seats."),
			*GetNameSafe(this), *GetNameSafe(EnterAnimation), *GetNameSafe(SeatedAnimation));
		return false;
	}

	// The hand's way through the pull, measured along its path: the door is put as far open as the
	// hand has come, so it moves when the hand does and stops when it stops. Mirroring for the right
	// doors changes no distances.
	DoorPull.Reset();
	{
		const int32 Steps = 12;
		TArray<FVector, TInlineAllocator<13>> Points;
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			FVector Point;
			const float Time = FMath::Min(DoorOpensAt + DoorPullTime * Step / Steps, ClipLength);
			if (!BoneInClip(EnterAnimation, DoorHandBone, Time, Point))
			{
				Points.Reset();
				break;
			}
			Points.Add(Point);
		}
		float Along = 0.0f;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			Along += Index > 0 ? FVector::Dist(Points[Index], Points[Index - 1]) : 0.0f;
			DoorPull.Add(Along);
		}
		if (Along < 1.0f)
		{
			DoorPull.Reset();
		}
		for (float& Share : DoorPull)
		{
			Share /= Along;
		}
	}

	bClipRead = true;
	return true;
}

FVector ARideCar::SeatedHipIn(int32 Seat, const FTransform& MeshWorld) const
{
	const FRideSeatFit& Fit = SeatFitFor(Seat);
	const USceneComponent* SeatComp = SeatComponent(Seat);
	if (!Fit.bFit || !SeatComp)
	{
		return SeatPelvis;
	}
	const FVector Hip(Fit.Hip.X, Fit.Hip.Y * (IsRightSide(Seat) ? 1.0 : -1.0), Fit.Hip.Z);
	return MeshWorld.InverseTransformPosition(SeatComp->GetComponentTransform().TransformPosition(Hip));
}

void ARideCar::UpdateSeatFits()
{
	for (int32 Seat = 0; Seat < 4; ++Seat)
	{
		const USceneComponent* SeatComp = SeatComponent(Seat);
		if (!SeatComp)
		{
			continue;
		}

		// Whoever is bolted into the seat, getting in and getting out included
		TArray<UNpcWalkAnimInstance*> Anims;
		if (Seat == 1)
		{
			UNpcWalkAnimInstance* Anim = Rider.IsValid() ? RiderAnim(1) : nullptr;
			if (Anim)
			{
				Anims.Add(Anim);
			}
		}
		else if (ASplineFollower* Npc = SeatNpc(Seat))
		{
			if (Npc->IsSeated())
			{
				Npc->GetBodyAnims(Anims);
			}
		}

		const FRideSeatFit& Fit = SeatFitFor(Seat);
		const FTransform SeatWorld = SeatComp->GetComponentTransform();
		for (UNpcWalkAnimInstance* Anim : Anims)
		{
			const USkeletalMeshComponent* Mesh = Anim ? Anim->GetSkelMeshComponent() : nullptr;
			if (!Mesh)
			{
				continue;
			}
			Anim->bFitSeat = Fit.bFit;
			if (!Fit.bFit)
			{
				continue;
			}

			const FTransform MeshWorld = Mesh->GetComponentTransform();
			FNpcSeatFit& Out = Anim->SeatFit;
			Out.Hip = SeatedHipIn(Seat, MeshWorld);
			Out.Forward = MeshWorld.InverseTransformVectorNoScale(SeatWorld.GetUnitAxis(EAxis::X));
			Out.Up = MeshWorld.InverseTransformVectorNoScale(SeatWorld.GetUnitAxis(EAxis::Z));
			Out.Recline = Fit.Recline;
			Out.Floor = FVector::DotProduct(MeshWorld.InverseTransformPosition(SeatWorld.TransformPosition(FVector(0.0, 0.0, Fit.Floor))), Out.Up);
			Out.FeetReach = Fit.FeetReach;
		}
	}
}

USceneComponent* ARideCar::SeatComponent(int32 Seat) const
{
	switch (Seat)
	{
	case 0: return SeatDriver;
	case 1: return SeatPassenger;
	case 2: return SeatRearLeft;
	case 3: return SeatRearRight;
	default: return nullptr;
	}
}

ASplineFollower* ARideCar::SeatNpc(int32 Seat) const
{
	switch (Seat)
	{
	case 0: return Driver;
	case 2: return RearLeftPassenger;
	case 3: return RearRightPassenger;
	default: return nullptr;
	}
}

USkeletalMeshComponent* ARideCar::RiderMesh(int32 Seat) const
{
	if (Seat == 1)
	{
		const AHorror_GameCharacter* Player = Rider.Get();
		return Player ? Player->GetBodyMesh() : nullptr;
	}
	const ASplineFollower* Npc = SeatNpc(Seat);
	return Npc ? Npc->GetBodyMesh() : nullptr;
}

UNpcWalkAnimInstance* ARideCar::RiderAnim(int32 Seat) const
{
	const USkeletalMeshComponent* Mesh = RiderMesh(Seat);
	return Mesh ? Cast<UNpcWalkAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
}

FVector ARideCar::ClipPelvis(const FVector& Unmirrored, int32 Seat) const
{
	return IsRightSide(Seat) ? FVector(Unmirrored.X, -Unmirrored.Y, Unmirrored.Z) : Unmirrored;
}

float ARideCar::GroundUnder(const FVector& World, const USkeletalMeshComponent* Mesh, float Fallback) const
{
	if (!Mesh || !GetWorld())
	{
		return Fallback;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RideCarClimbGround), false);
	TArray<AActor*> Riders;
	CollectRiders(Riders);
	Params.AddIgnoredActors(Riders);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, World + FVector(0.0, 0.0, 60.0), World - FVector(0.0, 0.0, 400.0), ECC_Visibility, Params))
	{
		return Fallback;
	}
	return Mesh->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint).Z;
}

FTransform ARideCar::ClimbRoot(int32 Seat, float Time, float Elapsed) const
{
	const FClimb& Climb = Climbs[Seat];

	// Standing on the ground outside until the feet go up onto the floor, sitting on the seat after
	const float Lift = FMath::SmoothStep(StepInFrom, FMath::Max(StepInTo, StepInFrom + 0.01f), Time);
	FVector Move = Climb.Offset;
	Move.Z = FMath::Lerp(Climb.GroundZ, Climb.Offset.Z, Lift);

	if (Climb.bIn && StartCorrectionTime > 0.0f)
	{
		Move += Climb.Correction * (1.0f - FMath::SmoothStep(0.0f, StartCorrectionTime, Elapsed));
	}
	if (!Climb.bIn && !Climb.StepAside.IsZero())
	{
		Move += Climb.StepAside * (1.0f - FMath::SmoothStep(ClimbOutUntil, ClimbOutUntil + FMath::Max(StepAsideOver, 0.01f), Time));
	}
	return FTransform(ClipTurn, Move);
}

void ARideCar::SeatPeople()
{
	for (int32 Seat : { 0, 2, 3 })
	{
		ASplineFollower* Npc = SeatNpc(Seat);
		if (!Npc || (!bSeatRidersAtStart && !AlreadySeated.Contains(Npc)))
		{
			continue;
		}
		Npc->SitIn(SeatComponent(Seat), SeatedAnimation, ArmsDownFor(Seat));
		Npc->SetRiddenCar(this);
	}

	if (Driver && Driver->IsSeated())
	{
		// The hands are put on the wheel from here every frame, so the driver has to be posed after the
		// wheel has been turned, not before; otherwise they hold it where it was a frame ago
		TInlineComponentArray<USkeletalMeshComponent*> Meshes(Driver);
		for (USkeletalMeshComponent* Mesh : Meshes)
		{
			Mesh->AddTickPrerequisiteActor(this);
		}
	}
}

void ARideCar::TrySeatPlayer()
{
	if (!bSeatPlayer || Rider.IsValid() || bPlayerOut)
	{
		return;
	}

	// Its body and the analyzer in its hand are set up in its own begin play; seating it before then
	// would leave the body standing up through the roof
	AHorror_GameCharacter* Player = Cast<AHorror_GameCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || !Player->HasActorBegunPlay())
	{
		return;
	}

	Player->SitIn(SeatPassenger, SeatedAnimation, PassengerArmsDown);
	Rider = Player;
}

void ARideCar::Tick(float DeltaSeconds)
{
	// Before the move, so the pace worked out here is the one this frame is driven at
	UpdateArrivalPace(DeltaSeconds);

	Super::Tick(DeltaSeconds);

	TrySeatPlayer();
	UpdateWheels(DeltaSeconds);
	UpdateSlamRock(DeltaSeconds);
	UpdateGround(DeltaSeconds);
	UpdateBoarding(DeltaSeconds);
	UpdatePlayerUse(DeltaSeconds);
	UpdateClimbs(DeltaSeconds);
	UpdateDoors(DeltaSeconds);
	UpdateArrival(DeltaSeconds);
	UpdateSeatFits();

	// After the wheel has turned and the body has settled, so the hands land on the rim where it is now
	UpdateDriverHands();
	UpdateEngine(DeltaSeconds);
	UpdateSkip(DeltaSeconds);
	UpdateCrash(DeltaSeconds);
}

void ARideCar::UpdateArrivalPace(float DeltaSeconds)
{
	if (!Spline || bArrived || bLeaving || ArriveOnLine == 0 || !ExitAfterDialogue || !IsMoving() || DeltaSeconds <= 0.0f)
	{
		return;
	}

	// Nothing to time it against until the talk of arriving has begun; once it has, keep easing in even
	// if it ends early
	const bool bTalking = ExitAfterDialogue->IsPlaying();
	if (!bTalking && ArrivalPace < 0.0f)
	{
		return;
	}

	const float Left = FMath::Max(Spline->GetSplineLength() - DistanceAlongPath, 0.0f);
	const float Braking = FMath::Max(ArrivalBraking, 10.0f);
	const float Until = bTalking ? ExitAfterDialogue->GetTimeUntilLine(ArriveOnLine) : 0.0f;

	float Want = 0.0f;
	if (Until > 0.0f)
	{
		// Roll on at an even pace, then brake to a stop just as the line goes up: the even pace that
		// covers what is left of the road in the time left with the braking at the end of it. Too little
		// time for that, and it slows the whole way down instead, a little harder.
		const float Room = Until * Until - 2.0f * Left / Braking;
		Want = Room >= 0.0f ? Braking * (Until - FMath::Sqrt(Room)) : 2.0f * Left / Until;
	}
	else
	{
		// The line is up already, or the talk is over: pull up as soon as the braking allows
		Want = FMath::Sqrt(2.0f * Braking * Left);
	}

	// Never quite to a standstill short of the end, or the last centimetres would take for ever
	Want = FMath::Clamp(Want, 25.0f, Speed);

	// Ease off from full speed rather than drop to the new pace in a frame. Worked out afresh every frame
	// from where the car really is, so the time this takes is made up on the rest of the way.
	ArrivalPace = FMath::FInterpConstantTo(ArrivalPace < 0.0f ? Speed : ArrivalPace, Want, DeltaSeconds, FMath::Max(ArrivalEaseOff, 10.0f));
	PaceCap = ArrivalPace;
}

bool ARideCar::CanSkipDrive() const
{
	// Only the ride the player starts the level in: a car they climb into is about to end the game
	if (!bPlayerCanSkip || !bSeatPlayer || !Spline || !Rider.IsValid() || bLeaving || SkipPhase != ESkipPhase::Waiting || bPlayerHasBeenOut)
	{
		return false;
	}

	// Straight on to the next level: worth it right up to getting out
	if (SkipTo)
	{
		return !bPlayerOut && !Climbs[1].bActive && !SkipTo->HasGone();
	}

	if (bArrived)
	{
		return false;
	}

	// Not worth a fade for the last few seconds of it
	return DistanceAlongPath < GetSkipLanding() - 1500.0f;
}

float ARideCar::GetSkipLanding() const
{
	if (!Spline)
	{
		return 0.0f;
	}

	// Driving time for what is kept of the talk under way: from the picture coming back to the end of
	// it, or just what is left if it is into those lines already (or has no more than that)
	float Kept = 0.0f;
	if (SkipKeepsLastLines > 0)
	{
		for (TActorIterator<ADialogueSequence> It(GetWorld()); It; ++It)
		{
			if (It->IsPlaying())
			{
				const bool bCuts = It->GetTimeUntilLine(-SkipKeepsLastLines) > 0.0f;
				Kept = FMath::Max(Kept, bCuts ? SkipBlackHold + SkipFadeIn + It->GetTimeFromLine(-SkipKeepsLastLines) : It->GetTimeUntilEnd());
			}
		}
	}

	return Spline->GetSplineLength() - SkipLandsBeforeEnd - Speed * Kept;
}

void ARideCar::SkipDrive()
{
	if (!Spline)
	{
		return;
	}

	// Where to come back in, worked out while the talk still knows how much of it is left
	const float Landing = GetSkipLanding();

	// The chatter on the way is over; its last few lines, the ones that matter later, still get said,
	// starting as the picture comes back. Whatever the lines left out would have cued still happens.
	// The talk of arriving has not started yet: that waits on a zone further on than the car is put down.
	for (TActorIterator<ADialogueSequence> It(GetWorld()); It; ++It)
	{
		if (!It->IsPlaying())
		{
			continue;
		}

		if (SkipKeepsLastLines <= 0)
		{
			It->Finish();
		}
		else if (It->GetTimeUntilLine(-SkipKeepsLastLines) > 0.0f)
		{
			It->JumpToLine(-SkipKeepsLastLines, SkipBlackHold + SkipFadeIn);
		}
	}

	JumpTo(FMath::Max(DistanceAlongPath, Landing));

	// Start the wheels and the body afresh where it has landed, rather than roll the whole way in one frame
	bHasLast = false;
	UpdateGround(-1.0f);
	UpdateDriverHands();
	UE_LOG(LogHorror_Game, Log, TEXT("'%s' skipped ahead to %.0f of %.0f cm."), *GetNameSafe(this), DistanceAlongPath, Spline->GetSplineLength());
}

void ARideCar::UpdateSkip(float DeltaSeconds)
{
	APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
	APlayerCameraManager* Camera = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
	const bool bCan = Controller && CanSkipDrive();

	switch (SkipPhase)
	{
	case ESkipPhase::Waiting:
	{
		bool bHeld = false;
		if (bCan)
		{
			for (const FKey& Key : SkipKeys)
			{
				if (Controller->IsInputKeyDown(Key))
				{
					bHeld = true;
					break;
				}
			}

			// Counted down only once there is something to skip, so it is seen from the first moment that is so
			SkipPromptFor = FMath::Max(SkipPromptFor - DeltaSeconds, 0.0f);
		}

		if (bHeld)
		{
			SkipHeld += DeltaSeconds;
			SkipPromptFor = FMath::Max(SkipPromptFor, SkipPromptLinger);
		}
		else
		{
			// Let go short of it: the bar runs back down rather than snapping empty
			SkipHeld = FMath::Max(SkipHeld - DeltaSeconds * 2.0f, 0.0f);
		}

		if (bHeld && SkipHeld >= SkipHoldTime && SkipTo)
		{
			// The whole ride goes: hush whatever is being said and hand over to the next level, which
			// fades to black on its own and starts everyone at the door
			for (TActorIterator<ADialogueSequence> It(GetWorld()); It; ++It)
			{
				if (It->IsPlaying())
				{
					It->Stop();
				}
			}
			UE_LOG(LogHorror_Game, Log, TEXT("'%s' skipped the ride; going on through '%s'."), *GetNameSafe(this), *GetNameSafe(SkipTo));
			SkipTo->Go();
			SkipPhase = ESkipPhase::Done;
		}
		else if (bHeld && SkipHeld >= SkipHoldTime)
		{
			SkipPhase = ESkipPhase::FadingOut;
			SkipClock = 0.0f;
			if (Camera)
			{
				Camera->StartCameraFade(0.0f, 1.0f, SkipFadeOut, FLinearColor::Black, false, true);
			}
		}
		break;
	}

	case ESkipPhase::FadingOut:
		SkipClock += DeltaSeconds;
		if (SkipClock >= SkipFadeOut)
		{
			SkipDrive();
			SkipPhase = ESkipPhase::Black;
			SkipClock = 0.0f;
		}
		break;

	case ESkipPhase::Black:
		// A beat in the dark, so the car and everyone in it have settled before anything is seen
		SkipClock += DeltaSeconds;
		if (SkipClock >= SkipBlackHold)
		{
			if (Camera)
			{
				Camera->StartCameraFade(1.0f, 0.0f, SkipFadeIn, FLinearColor::Black, false, false);
			}
			SkipPhase = ESkipPhase::FadingIn;
			SkipClock = 0.0f;
		}
		break;

	case ESkipPhase::FadingIn:
		SkipClock += DeltaSeconds;
		if (SkipClock >= SkipFadeIn)
		{
			SkipPhase = ESkipPhase::Done;
		}
		break;

	default:
		break;
	}

	// The corner note: up at the start of the ride and while the key is down, full as it goes to black
	const bool bShow = SkipPhase == ESkipPhase::FadingOut || (SkipPhase == ESkipPhase::Waiting && bCan && (SkipPromptFor > 0.0f || SkipHeld > 0.0f));
	SkipPromptAlpha = FMath::FInterpConstantTo(SkipPromptAlpha, bShow ? 1.0f : 0.0f, DeltaSeconds, 4.0f);

	if (SkipPromptAlpha > 0.0f && !SkipNote && Controller)
	{
		SkipNote = CreateWidget<USkipPromptWidget>(Controller, USkipPromptWidget::StaticClass());
		if (SkipNote)
		{
			SkipNote->AddToViewport(10);
			SkipNote->SetPrompt(SkipPrompt);
		}
	}

	if (SkipNote)
	{
		SkipNote->SetProgress(SkipPhase == ESkipPhase::Waiting ? SkipHeld / SkipHoldTime : 1.0f);
		SkipNote->SetShown(SkipPromptAlpha);
	}
}

void ARideCar::UpdateWheels(float DeltaSeconds)
{
	const FVector Location = GetActorLocation();
	const float Yaw = GetActorRotation().Yaw;
	if (!bHasLast || DeltaSeconds <= 0.0f)
	{
		LastLocation = Location;
		LastYaw = Yaw;
		bHasLast = true;
		return;
	}

	// Roll the distance actually covered, forwards or back
	const FVector Moved = Location - LastLocation;
	const float Along = FVector::DotProduct(Moved, GetActorForwardVector());
	WheelSpin = FMath::Fmod(WheelSpin + Along / WheelRadius, 2.0f * UE_PI);

	Pace = Moved.Size2D() / DeltaSeconds;

	// Steer for the bend the road is in, read off the road itself. Reading it off how far the car
	// happened to turn since the last frame made the wheel twitch: frames do not come evenly, and the
	// turn comes in steps with them. The car heads for a point LookAhead up the road, so it is turning
	// for the bend about half way there; that is where the bend is measured.
	float Want = Steer;
	if (Spline && Pace > 30.0f)
	{
		const float Length = Spline->GetSplineLength();
		const float Middle = DistanceAlongPath + LookAhead * 0.5f;
		const float From = FMath::Clamp(Middle - SteerMeasureSpan, 0.0f, FMath::Max(Length - 1.0f, 0.0f));
		const float To = FMath::Clamp(Middle + SteerMeasureSpan, 0.0f, FMath::Max(Length - 1.0f, 0.0f));
		if (To - From > 10.0f)
		{
			const float YawFrom = Spline->GetDirectionAtDistanceAlongSpline(From, ESplineCoordinateSpace::World).Rotation().Yaw;
			const float YawTo = Spline->GetDirectionAtDistanceAlongSpline(To, ESplineCoordinateSpace::World).Rotation().Yaw;
			const float Curvature = FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(YawFrom, YawTo)) / (To - From);
			Want = FMath::RadiansToDegrees(FMath::Atan(Wheelbase * Curvature));
		}
	}
	Want = FMath::Clamp(Want, -MaxSteerAngle, MaxSteerAngle);
	Steer = FMath::FInterpTo(Steer, Want, DeltaSeconds, SteerSpeed);

	LastLocation = Location;
	LastYaw = Yaw;

	if (Wheels.Num() == 4)
	{
		// In the car's own space the axles run along Y. Rolling forward turns the top of the wheel towards +X.
		const FQuat Spin(FVector::YAxisVector, WheelSpin);
		const FQuat Turn(FVector::ZAxisVector, FMath::DegreesToRadians(Steer));
		for (int32 Index = 0; Index < 4; ++Index)
		{
			FTransform Pose = Wheels[Index].Rest;
			const FQuat Steering = Index < 2 ? Turn : FQuat::Identity;
			Pose.SetRotation(Steering * Spin * Wheels[Index].Rest.GetRotation());
			CarBody->SetBoneTransformByName(Wheels[Index].Bone, Pose, EBoneSpaces::ComponentSpace);
		}
	}

	FRotator Wheel = SteeringWheelRest;
	Wheel.Roll += Steer * SteeringRatio;
	SteeringWheel->SetRelativeRotation(Wheel);
}

void ARideCar::CollectRiders(TArray<AActor*>& Out) const
{
	Out.Add(const_cast<ARideCar*>(this));
	for (ASplineFollower* Person : { Driver.Get(), RearLeftPassenger.Get(), RearRightPassenger.Get() })
	{
		if (Person)
		{
			Out.Add(Person);
		}
	}
	if (AHorror_GameCharacter* Player = Rider.Get())
	{
		Out.Add(Player);
	}
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		Out.AddUnique(Pawn);
	}
	TArray<AActor*> Attached;
	GetAttachedActors(Attached, false, true);
	Out.Append(Attached);
}

void ARideCar::UpdateGround(float DeltaSeconds)
{
	if (!bFollowGround || Wheels.Num() != 4 || !GetWorld())
	{
		return;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(RideCarGround), false);
	TArray<AActor*> Riders;
	CollectRiders(Riders);
	Params.AddIgnoredActors(Riders);

	// Measured in the path's frame, before any tilt already given, so the body does not chase itself
	const FTransform Frame = Base->GetComponentTransform();
	const FVector Up = Frame.GetUnitAxis(EAxis::Z);
	float Rise[4];
	bool bAny = false;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FVector Centre = Frame.TransformPosition(Wheels[Index].Rest.GetLocation());
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Centre + Up * 120.0, Centre - Up * 250.0, ECC_Visibility, Params))
		{
			// How far the ground is above where this tyre's bottom would be without any lift
			Rise[Index] = Hit.ImpactPoint.Z - (Centre.Z - WheelRadius);
			bAny = true;
		}
		else
		{
			Rise[Index] = 0.0f;
		}
	}
	if (!bAny)
	{
		return;
	}

	const float Front = (Rise[0] + Rise[1]) * 0.5f;
	const float Rear = (Rise[2] + Rise[3]) * 0.5f;
	const float Left = (Rise[0] + Rise[2]) * 0.5f;
	const float Right = (Rise[1] + Rise[3]) * 0.5f;

	// Nose up where the front stands higher; right side down where the left does
	const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(Front - Rear, Wheelbase));
	const float Roll = FMath::RadiansToDegrees(FMath::Atan2(Left - Right, Track));
	const float Lift = (Front + Rear) * 0.5f;

	if (DeltaSeconds < 0.0f || BodySettleSpeed <= 0.0f)
	{
		BodyPitch = Pitch;
		BodyRoll = Roll;
		BodyLift = Lift;
	}
	else
	{
		BodyPitch = FMath::FInterpTo(BodyPitch, Pitch, DeltaSeconds, BodySettleSpeed);
		BodyRoll = FMath::FInterpTo(BodyRoll, Roll, DeltaSeconds, BodySettleSpeed);
		BodyLift = FMath::FInterpTo(BodyLift, Lift, DeltaSeconds, BodySettleSpeed);
	}

	// On its springs as well, after a door has been slammed
	CarBody->SetRelativeLocationAndRotation(FVector(0.0f, 0.0f, BodyLift - SlamDrop), FRotator(BodyPitch, 0.0f, BodyRoll + SlamRoll));
}

void ARideCar::SlamRock(float Side)
{
	if ((DoorSlamRock <= 0.0f && DoorSlamDip <= 0.0f) || Slams.Num() >= 8)
	{
		return;
	}
	FSlam Slam;
	Slam.Side = Side;
	Slams.Add(Slam);
}

void ARideCar::UpdateSlamRock(float DeltaSeconds)
{
	// A couple of quick sways dying away, about twice a second: the first one the slammed side going
	// down. Scaled so that first one is the size asked for.
	constexpr float Hertz = 2.0f;
	constexpr float Dying = 4.5f;
	constexpr float FirstPeak = 0.606f;

	SlamRoll = 0.0f;
	SlamDrop = 0.0f;
	for (int32 Index = Slams.Num() - 1; Index >= 0; --Index)
	{
		FSlam& Slam = Slams[Index];
		Slam.Age += DeltaSeconds;
		if (Slam.Age > 1.5f)
		{
			Slams.RemoveAtSwap(Index);
			continue;
		}
		const float Sway = FMath::Exp(-Dying * Slam.Age) * FMath::Sin(UE_TWO_PI * Hertz * Slam.Age) / FirstPeak;
		SlamRoll += Slam.Side * DoorSlamRock * Sway;
		SlamDrop += DoorSlamDip * Sway;
	}
}

void ARideCar::ClearFoliageUnderDrive()
{
	UWorld* World = GetWorld();
	const USkeletalMesh* Mesh = Cast<USkeletalMesh>(CarBody->GetSkinnedAsset());
	if (!World || !Mesh || ClearFoliageBelow <= 0.0f)
	{
		return;
	}

	// The body's footprint in the car's own frame, a little wider all round, and from under the
	// wheels up to the roof
	const FBox Body = Mesh->GetBounds().GetBox();
	const FVector2D Centre(Body.GetCenter().X, Body.GetCenter().Y);
	const FVector2D Half(Body.GetExtent().X + ClearFoliageMargin, Body.GetExtent().Y + ClearFoliageMargin);
	const float Floor = Body.Min.Z - 100.0f;
	const float Roof = Body.Max.Z;

	// Everywhere the car will stand: here, and every half metre of the drive, facing the way
	// PlaceAt will turn it there (towards a point LookAhead up the path, the tangent at the end)
	TArray<FTransform> Stops;
	Stops.Add(GetActorTransform());
	if (Spline)
	{
		const float Length = Spline->GetSplineLength();
		const int32 Steps = FMath::CeilToInt(Length / 50.0f);
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const float Distance = FMath::Min(Step * 50.0f, Length);
			const FVector Location = Spline->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
			const float Sample = FMath::Clamp(Distance, 0.0f, FMath::Max(Length - 1.0f, 0.0f));
			FVector Facing = Spline->GetDirectionAtDistanceAlongSpline(Sample, ESplineCoordinateSpace::World);
			if (LookAhead > 0.0f)
			{
				const FVector ToEye = Spline->GetLocationAtDistanceAlongSpline(FMath::Min(Distance + LookAhead, Length), ESplineCoordinateSpace::World) - Location;
				if (ToEye.SizeSquared2D() > 1.0f)
				{
					Facing = ToEye;
				}
			}
			Stops.Emplace(FRotator(0.0f, Facing.Rotation().Yaw, 0.0f), Location);
		}
	}

	// Which stops could cover each 4 m square of the map, so each instance is held up only against
	// the few that might
	const float Cell = 400.0f;
	const float Reach = Centre.Size() + (Half + FVector2D(100.0f, 100.0f)).Size();
	TMap<FIntPoint, TArray<int32>> Grid;
	for (int32 Index = 0; Index < Stops.Num(); ++Index)
	{
		const FVector At = Stops[Index].GetLocation();
		const int32 X0 = FMath::FloorToInt((At.X - Reach) / Cell), X1 = FMath::FloorToInt((At.X + Reach) / Cell);
		const int32 Y0 = FMath::FloorToInt((At.Y - Reach) / Cell), Y1 = FMath::FloorToInt((At.Y + Reach) / Cell);
		for (int32 X = X0; X <= X1; ++X)
		{
			for (int32 Y = Y0; Y <= Y1; ++Y)
			{
				Grid.FindOrAdd(FIntPoint(X, Y)).Add(Index);
			}
		}
	}

	int32 Cleared = 0;
	for (TActorIterator<AInstancedFoliageActor> It(World); It; ++It)
	{
		TInlineComponentArray<UInstancedStaticMeshComponent*> Parts(*It);
		for (UInstancedStaticMeshComponent* Part : Parts)
		{
			// Judged on the plant as it was made, not as painted: every bit of foliage here has its
			// collision off, trees included, and the tall grass was painted stretched to five times
			// its height, which lifted it out of reach of any limit on the scaled size
			const UStaticMesh* Plant = Part->GetStaticMesh();
			if (!Plant || Part->GetInstanceCount() == 0)
			{
				continue;
			}
			const FBoxSphereBounds PlantBounds = Plant->GetBounds();
			if (PlantBounds.Origin.Z + PlantBounds.BoxExtent.Z > ClearFoliageBelow)
			{
				continue;
			}
			const float PlantSpread = FMath::Max(PlantBounds.BoxExtent.X, PlantBounds.BoxExtent.Y);

			TArray<int32> Under;
			for (int32 Instance = 0; Instance < Part->GetInstanceCount(); ++Instance)
			{
				FTransform Where;
				if (!Part->GetInstanceTransform(Instance, Where, true))
				{
					continue;
				}
				const FVector At = Where.GetLocation();
				const TArray<int32>* Near = Grid.Find(FIntPoint(FMath::FloorToInt(At.X / Cell), FMath::FloorToInt(At.Y / Cell)));
				if (!Near)
				{
					continue;
				}

				// A wide clump rooted just outside still reaches in: half its spread on top of the margin
				const FVector Scale = Where.GetScale3D().GetAbs();
				const float Lean = FMath::Min(0.5f * PlantSpread * FMath::Max(Scale.X, Scale.Y), 100.0f);
				for (const int32 Index : *Near)
				{
					const FVector Local = Stops[Index].InverseTransformPosition(At);
					if (FMath::Abs(Local.X - Centre.X) <= Half.X + Lean && FMath::Abs(Local.Y - Centre.Y) <= Half.Y + Lean && Local.Z >= Floor && Local.Z <= Roof)
					{
						Under.Add(Instance);
						break;
					}
				}
			}

			if (Under.Num() > 0)
			{
				// Highest first, so taking one out does not move the ones still to go
				Algo::Reverse(Under);
				Part->RemoveInstances(Under, true);
				Cleared += Under.Num();
			}
		}
	}

	if (Cleared > 0)
	{
		UE_LOG(LogHorror_Game, Log, TEXT("'%s' cleared %d foliage instances from under its drive (%d stops)."), *GetNameSafe(this), Cleared, Stops.Num());
	}
}

void ARideCar::SetDoorsOpen(bool bDriverSide, bool bPassengerSide)
{
	bDriverSide ? OpenDoor(0) : CloseDoor(0, 0.0f);
	bPassengerSide ? OpenDoor(1) : CloseDoor(1, 0.0f);
}

void ARideCar::OpenDoor(int32 Seat)
{
	FDoor& Door = Doors[Seat];
	if (!Door.bValid)
	{
		return;
	}
	Door.CloseIn = -1.0f;
	SwingDoor(Door, 1.0f);
}

void ARideCar::CloseDoor(int32 Seat, float After)
{
	FDoor& Door = Doors[Seat];
	if (!Door.bValid)
	{
		return;
	}
	if (After > 0.0f)
	{
		Door.CloseIn = After;
	}
	else
	{
		Door.CloseIn = -1.0f;
		SwingDoor(Door, 0.0f);
	}
}

void ARideCar::SwingDoor(FDoor& Door, float To)
{
	// Already on its way there, or there
	if (FMath::IsNearlyEqual(Door.Want, To) && (Door.SwingT < 1.0f || FMath::IsNearlyEqual(Door.Open, To, 0.01f)))
	{
		return;
	}

	Door.From = Door.Open;
	Door.Want = To;
	Door.SwingT = 0.0f;

	// A short swing is a quick one, but never a snap
	Door.SwingTime = DoorSwingTime * FMath::Max(FMath::Abs(To - Door.From), 0.25f);
}

void ARideCar::HoldDoor(int32 Seat, float Open)
{
	FDoor& Door = Doors[Seat];
	if (!Door.bValid)
	{
		return;
	}

	Door.Open = Open;
	Door.From = Open;
	Door.Want = Open;
	Door.SwingT = 1.0f;
	Door.CloseIn = -1.0f;
	Door.BumpFor = -1.0f;
	Door.bHeld = true;
}

void ARideCar::ReleaseDoor(int32 Seat)
{
	FDoor& Door = Doors[Seat];
	if (!Door.bValid)
	{
		return;
	}

	// Let go of at the end of the pull, still moving: it carries on a little past its stop and back
	Door.Open = 1.0f;
	Door.From = 1.0f;
	Door.Want = 1.0f;
	Door.SwingT = 1.0f;
	Door.BumpDegrees = DoorOvershoot * DoorOpenAngle;
	Door.BumpTime = 0.4f;
	Door.BumpFor = Door.BumpDegrees > 0.0f ? 0.0f : -1.0f;
}

float ARideCar::DoorPullAt(float Time) const
{
	const float Share = FMath::Clamp((Time - DoorOpensAt) / FMath::Max(DoorPullTime, 0.01f), 0.0f, 1.0f);
	if (DoorPull.Num() < 2)
	{
		return FMath::SmoothStep(0.0f, 1.0f, Share);
	}
	const float At = Share * (DoorPull.Num() - 1);
	const int32 Index = FMath::Min(FMath::FloorToInt(At), DoorPull.Num() - 2);
	return FMath::Lerp(DoorPull[Index], DoorPull[Index + 1], At - Index);
}

void ARideCar::HoldDoorOffHands(int32 Seat)
{
	FDoor& Door = Doors[Seat];
	const USkeletalMeshComponent* Mesh = RiderMesh(Seat);
	if (!Door.bValid || !Mesh || DoorHandRoom <= 0.0f)
	{
		return;
	}

	// The hands and the tips of the fingers, which reach furthest
	static const FName Hands[] = {
		FName("hand_l"), FName("thumb_03_l"), FName("index_03_l"), FName("middle_03_l"), FName("ring_03_l"), FName("pinky_03_l"),
		FName("hand_r"), FName("thumb_03_r"), FName("index_03_r"), FName("middle_03_r"), FName("ring_03_r"), FName("pinky_03_r") };

	// Round the hinge from the shut door's line, which runs back along the car from its front edge: out
	// from the car on the door's side is open
	const FTransform Body = CarBody->GetComponentTransform();
	const FVector Hinge = Door.Rest.GetLocation();
	const double Out = Hinge.Y < 0.0 ? -1.0 : 1.0;
	float Floor = 0.0f;
	for (const FName& Bone : Hands)
	{
		if (Mesh->GetBoneIndex(Bone) == INDEX_NONE)
		{
			continue;
		}
		const FVector At = Body.InverseTransformPosition(Mesh->GetBoneLocation(Bone));
		const double Back = Hinge.X - At.X;
		const double Side = (At.Y - Hinge.Y) * Out;
		const double Reach = FMath::Sqrt(Back * Back + Side * Side);
		if (Back <= 0.0 || Reach < 8.0 || Reach > 130.0)
		{
			continue;
		}
		const double Degrees = FMath::RadiansToDegrees(FMath::Atan2(Side, Back) + FMath::Atan2((double)DoorHandRoom, Reach));
		Floor = FMath::Max(Floor, (float)Degrees);
	}
	Door.HandFloor = FMath::Max(Door.HandFloor, FMath::Min(Floor, DoorOpenAngle));
}

void ARideCar::UpdateDoors(float DeltaSeconds)
{
	for (FDoor& Door : Doors)
	{
		if (!Door.bValid)
		{
			continue;
		}

		if (Door.CloseIn >= 0.0f)
		{
			Door.CloseIn -= DeltaSeconds;
			if (Door.CloseIn < 0.0f)
			{
				Door.CloseIn = -1.0f;
				SwingDoor(Door, 0.0f);
			}
		}

		// On its own, unless a hand put it where it is this frame
		const bool bWasHeld = Door.bHeld;
		if (!Door.bHeld && Door.SwingT < 1.0f)
		{
			Door.SwingT = FMath::Min(Door.SwingT + DeltaSeconds / FMath::Max(Door.SwingTime, 0.01f), 1.0f);

			// Swung open it slows onto its stop, riding a little past it; swung shut it gathers speed
			// all the way into the frame
			const bool bOpening = Door.Want > Door.From;
			const float Shape = bOpening ? EaseOutPast(Door.SwingT, DoorOvershoot) : FMath::Square(Door.SwingT);
			Door.Open = FMath::Lerp(Door.From, Door.Want, Shape);
			if (!bOpening && Door.SwingT >= 1.0f && Door.Want <= 0.0f)
			{
				Door.Open = 0.0f;
			}
		}
		Door.bHeld = false;

		// Never shut through the hands of someone in its seat: swung to, it waits on them as they pull it
		float Shown = FMath::Max(Door.Open, FMath::Min(Door.HandFloor / FMath::Max(DoorOpenAngle, 1.0f), 1.0f));
		Door.HandFloor = 0.0f;

		// Let go of by them, it carries on shut from where they had it, no faster than a full slam ends
		if (!bWasHeld)
		{
			Shown = FMath::Max(Shown, Door.Shown - DeltaSeconds * 2.0f / FMath::Max(DoorSwingTime, 0.01f));
		}

		// The latch letting go as it starts to open, and catching as it comes home
		if (Door.Shown < 0.02f && Shown >= 0.02f && DoorOpenSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, DoorOpenSound, CarBody->GetBoneLocation(Door.Bone));
		}
		if (Door.Shown > 0.0f && Shown <= 0.0f)
		{
			if (DoorShutSound)
			{
				UGameplayStatics::PlaySoundAtLocation(this, DoorShutSound, CarBody->GetBoneLocation(Door.Bone));
			}

			// Slammed rather than eased or pushed to: it bounces off the latch and the car rocks on its springs
			if (!bWasHeld && Door.Want <= 0.0f && Door.From > 0.15f)
			{
				Door.BumpDegrees = DoorLatchBounce;
				Door.BumpTime = 0.16f;
				Door.BumpFor = DoorLatchBounce > 0.0f ? 0.0f : -1.0f;
				SlamRock(Door.Rest.GetLocation().Y < 0.0 ? -1.0f : 1.0f);
			}
		}
		Door.Shown = Shown;

		float Bump = 0.0f;
		if (Door.BumpFor >= 0.0f)
		{
			Door.BumpFor += DeltaSeconds;
			const float Through = Door.BumpFor / FMath::Max(Door.BumpTime, 0.01f);
			if (Through >= 1.0f)
			{
				Door.BumpFor = -1.0f;
			}
			else
			{
				Bump = Door.BumpDegrees * FMath::Sin(UE_PI * Through);
			}
		}

		// Hinged at the front edge, so the back of the door swings out: away from the car on each side
		const float Degrees = FMath::Max(DoorOpenAngle * Shown + Bump, 0.0f);
		if (FMath::IsNearlyEqual(Degrees, Door.PosedDegrees, 0.001f))
		{
			continue;
		}
		Door.PosedDegrees = Degrees;
		const float Outwards = Door.Rest.GetLocation().Y < 0.0 ? 1.0f : -1.0f;
		FTransform Pose = Door.Rest;
		Pose.SetRotation(FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Degrees * Outwards)) * Door.Rest.GetRotation());
		CarBody->SetBoneTransformByName(Door.Bone, Pose, EBoneSpaces::ComponentSpace);
	}
}

FTransform ARideCar::GetBoardingSpot(int32 Seat) const
{
	const USceneComponent* SeatComp = SeatComponent(Seat);
	if (!SeatComp)
	{
		return GetActorTransform();
	}

	// Asked in the editor too, to lay paths to the doors, before begin play has read the clip
	const_cast<ARideCar*>(this)->ReadClip();

	// The body hangs off whoever sits here turned to face up the car; without anyone to measure, the
	// people's skeleton faces +Y, so a quarter turn back
	FQuat MeshTurn = FRotator(0.0f, -90.0f, 0.0f).Quaternion();
	if (const USkeletalMeshComponent* Mesh = RiderMesh(Seat))
	{
		if (const AActor* Holder = Mesh->GetOwner())
		{
			MeshTurn = Mesh->GetComponentTransform().GetRelativeTransform(Holder->GetActorTransform()).GetRotation();
		}
	}
	const FTransform MeshWorld = FTransform(MeshTurn) * SeatComp->GetComponentTransform();

	FVector Start = SeatComp->GetComponentLocation() + SeatComp->GetRightVector() * (IsRightSide(Seat) ? 180.0 : -180.0);
	FVector Facing = -SeatComp->GetRightVector() * (IsRightSide(Seat) ? 1.0 : -1.0);
	if (bClipRead)
	{
		const FVector SeatHip = SeatedHipIn(Seat, MeshWorld);
		const FVector End = ClipTurn.RotateVector(ClipPelvis(ClipPelvisEnd, Seat));
		const FVector At = ClipTurn.RotateVector(ClipPelvis(ClipPelvisStart, Seat)) + FVector(SeatHip.X - End.X, SeatHip.Y - End.Y, 0.0f);
		Start = MeshWorld.TransformPosition(FVector(At.X, At.Y, 0.0f));
		Facing = MeshWorld.TransformVectorNoScale(ClipTurn.RotateVector(FVector(0.0f, IsRightSide(Seat) ? -1.0f : 1.0f, 0.0f)));
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(RideCarBoardingSpot), false);
	TArray<AActor*> Riders;
	CollectRiders(Riders);
	Params.AddIgnoredActors(Riders);
	FHitResult Hit;
	if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, Start + FVector(0.0, 0.0, 150.0), Start - FVector(0.0, 0.0, 400.0), ECC_Visibility, Params))
	{
		Start = Hit.ImpactPoint;
	}
	return FTransform(FRotator(0.0f, Facing.Rotation().Yaw, 0.0f), Start);
}

bool ARideCar::LetOut(ASplineFollower* Who)
{
	for (int32 Seat : { 0, 2, 3 })
	{
		if (SeatNpc(Seat) != Who || !Who || !Who->IsSeated())
		{
			continue;
		}
		if (Climbs[Seat].bActive)
		{
			return false;
		}
		if (Seat == 0)
		{
			// The driver getting out is the engine going off
			bDriverOut = true;
			StopEngine();
		}
		StartClimb(Seat, false);
		return true;
	}
	return false;
}

void ARideCar::StartClimb(int32 Seat, bool bIn)
{
	USceneComponent* SeatComp = SeatComponent(Seat);
	if (!SeatComp)
	{
		return;
	}

	ASplineFollower* Npc = SeatNpc(Seat);
	AHorror_GameCharacter* Player = Seat == 1 ? Cast<AHorror_GameCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)) : nullptr;

	// Climbing in: whoever it is stops where they are and is bolted to the seat. The body is then
	// posed from the clip, starting from where they stood, so nothing jumps.
	USkeletalMeshComponent* Mesh = Npc ? Npc->GetBodyMesh() : (Player ? Player->GetBodyMesh() : nullptr);
	const FTransform MeshBefore = Mesh ? Mesh->GetComponentTransform() : FTransform::Identity;
	const FVector PelvisBefore = Mesh ? Mesh->GetSocketLocation(PelvisBone) : FVector::ZeroVector;
	if (bIn)
	{
		if (Npc)
		{
			Npc->StopMoving();
			Npc->SitIn(SeatComp, SeatedAnimation, ArmsDownFor(Seat));
			Npc->SetRiddenCar(this);
			if (Seat == 0)
			{
				TInlineComponentArray<USkeletalMeshComponent*> Meshes(Npc);
				for (USkeletalMeshComponent* Each : Meshes)
				{
					Each->AddTickPrerequisiteActor(this);
				}
			}
		}
		else if (Player)
		{
			Player->SitIn(SeatComp, SeatedAnimation, ArmsDownFor(Seat));
			Rider = Player;
		}
	}

	// Without the clip there is nothing to climb with: in or out at once, the way it always was
	if (!ReadClip() || !Mesh)
	{
		if (!bIn)
		{
			OpenDoor(Seat);
			CloseDoor(Seat, DoorsOpenFor);
			const FTransform Spot = GetBoardingSpot(Seat);
			if (Npc)
			{
				Npc->FinishClimbingOut(Spot);
			}
			else if (AHorror_GameCharacter* Out = Rider.Get())
			{
				const float Half = Out->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
				const float Yaw = Out->GetController() ? Out->GetController()->GetControlRotation().Yaw : Spot.Rotator().Yaw;
				Out->StandUp(FTransform(FRotator(0.0f, Yaw, 0.0f), Spot.GetLocation() + FVector(0.0, 0.0, Half + 2.0)));
				Rider.Reset();
				bPlayerOut = true;
				bPlayerHasBeenOut = true;
			}
		}
		return;
	}

	FClimb& Climb = Climbs[Seat];
	Climb = FClimb();
	Climb.bActive = true;
	Climb.bIn = bIn;
	Climb.Time = bIn ? 0.0f : ClipLength;

	// The clip's seat end on this seat: its hips turned to face up the car and moved onto the seated hips,
	// where the seat fits them
	const FTransform MeshNow = Mesh->GetComponentTransform();
	const FVector SeatHip = SeatedHipIn(Seat, MeshNow);
	const FVector End = ClipTurn.RotateVector(ClipPelvis(ClipPelvisEnd, Seat));
	Climb.Offset = SeatHip - End;

	// Its outside end on the real ground outside the door
	const FVector Outside = ClipTurn.RotateVector(ClipPelvis(bIn ? ClipPelvisStart : ClipPelvisOut, Seat)) + FVector(Climb.Offset.X, Climb.Offset.Y, 0.0f);
	Climb.GroundZ = GroundUnder(MeshNow.TransformPosition(FVector(Outside.X, Outside.Y, SeatHip.Z)), Mesh, Climb.Offset.Z - SeatHip.Z);

	if (!bIn && Player && !PlayerStepAside.IsZero())
	{
		const FVector InSeat(PlayerStepAside.X, PlayerStepAside.Y * (IsRightSide(Seat) ? 1.0f : -1.0f), PlayerStepAside.Z);
		Climb.StepAside = MeshNow.InverseTransformVectorNoScale(SeatComp->GetComponentTransform().TransformVectorNoScale(InSeat));
	}

	if (bIn)
	{
		// Draw the clip's first hips in from wherever this one's really were, and keep the body that
		// was showing in place while it hands over
		const FVector Expected = ClipTurn.RotateVector(ClipPelvis(ClipPelvisStart, Seat)) + FVector(Climb.Offset.X, Climb.Offset.Y, Climb.GroundZ);
		Climb.Correction = (MeshNow.InverseTransformPosition(PelvisBefore) - Expected).GetClampedToMaxSize(300.0f);

		TArray<UNpcWalkAnimInstance*> Anims;
		if (Npc)
		{
			Npc->GetBodyAnims(Anims);
		}
		else if (UNpcWalkAnimInstance* Anim = RiderAnim(Seat))
		{
			Anims.Add(Anim);
		}
		for (UNpcWalkAnimInstance* Anim : Anims)
		{
			Anim->CarryPose(MeshBefore * MeshNow.Inverse(), PoseCarryTime);
		}
	}

	UpdateClimbs(0.0f);
}

void ARideCar::UpdateClimbs(float DeltaSeconds)
{
	for (int32 Seat = 0; Seat < 4; ++Seat)
	{
		FClimb& Climb = Climbs[Seat];
		if (!Climb.bActive)
		{
			continue;
		}

		Climb.Elapsed += DeltaSeconds;
		Climb.Time = FMath::Clamp(Climb.Time + (Climb.bIn ? DeltaSeconds : -DeltaSeconds), 0.0f, ClipLength);

		// The door goes with the hand on it: drawn open exactly as far as the hand has pulled it, let go
		// to ride on to its stop, then pulled shut behind with a slam. Getting out it is pushed open on
		// the way, and pushed shut once they are stood clear of it.
		const float PullEnd = DoorOpensAt + DoorPullTime;
		if (!Climb.bDoorShut && Climb.Time >= DoorOpensAt && Climb.Time <= PullEnd && (Climb.bIn || Doors[Seat].Open > 0.0f))
		{
			HoldDoor(Seat, DoorPullAt(Climb.Time));
			Climb.bDoorHeld = true;
		}
		else if (Climb.bIn)
		{
			if (!Climb.bDoorOpened && Climb.Time > PullEnd)
			{
				Climb.bDoorOpened = true;
				Climb.bDoorHeld ? ReleaseDoor(Seat) : OpenDoor(Seat);
			}
			if (!Climb.bDoorShut && Climb.Time >= DoorShutsAt)
			{
				Climb.bDoorShut = true;
				CloseDoor(Seat, 0.0f);
			}
		}
		else if (!Climb.bDoorOpened && Climb.Time <= DoorShutsAt + DoorSwingTime)
		{
			Climb.bDoorOpened = true;
			OpenDoor(Seat);
		}

		// Once they are in through the door, it is never shown shut through their hands: pulled to, it
		// waits on the hand pulling it; pushed open, it goes ahead of it. Outside, before the pull, the
		// hand is meant to be on the outside of it.
		if (Climb.Time >= PullEnd)
		{
			HoldDoorOffHands(Seat);
		}

		if (Seat == 1 && Rider.IsValid())
		{
			FollowClimbWithView(DeltaSeconds);
		}

		TArray<UNpcWalkAnimInstance*> Anims;
		if (ASplineFollower* Npc = SeatNpc(Seat))
		{
			Npc->GetBodyAnims(Anims);
		}
		else if (UNpcWalkAnimInstance* Anim = RiderAnim(Seat))
		{
			Anims.Add(Anim);
		}
		const float SeatWeight = SeatBlendTime > 0.0f ? FMath::SmoothStep(ClipLength - SeatBlendTime, ClipLength, Climb.Time) : (Climb.Time >= ClipLength ? 1.0f : 0.0f);
		const FTransform Root = ClimbRoot(Seat, Climb.Time, Climb.Elapsed);
		for (UNpcWalkAnimInstance* Anim : Anims)
		{
			Anim->CarClip = EnterAnimation;
			Anim->CarClipTime = Climb.Time;
			Anim->bCarClipMirror = IsRightSide(Seat);
			Anim->CarClipRoot = Root;
			Anim->CarSeatWeight = SeatWeight;
		}

		if ((Climb.bIn && Climb.Time >= ClipLength) || (!Climb.bIn && Climb.Time <= ClimbOutUntil))
		{
			EndClimb(Seat);
		}
	}
}

void ARideCar::EndClimb(int32 Seat)
{
	FClimb& Climb = Climbs[Seat];
	Climb.bActive = false;

	ASplineFollower* Npc = SeatNpc(Seat);
	AHorror_GameCharacter* Player = Seat == 1 ? Rider.Get() : nullptr;
	USkeletalMeshComponent* Mesh = RiderMesh(Seat);

	TArray<UNpcWalkAnimInstance*> Anims;
	if (Npc)
	{
		Npc->GetBodyAnims(Anims);
	}
	else if (UNpcWalkAnimInstance* Anim = RiderAnim(Seat))
	{
		Anims.Add(Anim);
	}

	if (Climb.bIn)
	{
		// Sat down: the seated pose has been blended all the way in, so it simply carries on from here
		for (UNpcWalkAnimInstance* Anim : Anims)
		{
			Anim->CarClip = nullptr;
			Anim->CarryPose(FTransform::Identity, PoseCarryTime);
		}
		return;
	}

	CloseDoor(Seat, DoorsOpenFor);
	if (!Mesh)
	{
		return;
	}

	// Standing at the door: put them on the ground under their hips, facing the way the clip has them
	const FTransform MeshBefore = Mesh->GetComponentTransform();
	const FVector Hips = Mesh->GetSocketLocation(PelvisBone);
	FVector Feet(Hips.X, Hips.Y, MeshBefore.TransformPosition(FVector(0.0f, 0.0f, Climb.GroundZ)).Z);
	const FVector Facing = MeshBefore.TransformVectorNoScale(Climb.Offset.IsZero() ? FVector::YAxisVector
		: ClipTurn.RotateVector(FVector(0.0f, IsRightSide(Seat) ? -1.0f : 1.0f, 0.0f)));
	const FRotator Yaw(0.0f, Facing.Rotation().Yaw, 0.0f);

	if (Npc)
	{
		Npc->FinishClimbingOut(FTransform(Yaw, Feet));
	}
	else if (Player)
	{
		// The view stays where the player had it; the capsule stands over the feet
		const float Half = Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const float ViewYaw = Player->GetController() ? Player->GetController()->GetControlRotation().Yaw : Yaw.Yaw;
		Player->StandUp(FTransform(FRotator(0.0f, ViewYaw, 0.0f), Feet + FVector(0.0, 0.0, Half + 2.0)));
		Rider.Reset();
		bPlayerOut = true;
		bPlayerHasBeenOut = true;
	}

	const FTransform MeshAfter = Mesh->GetComponentTransform();
	for (UNpcWalkAnimInstance* Anim : Anims)
	{
		Anim->CarClip = nullptr;
		Anim->CarryPose(MeshBefore * MeshAfter.Inverse(), PoseCarryTime);
	}
}

void ARideCar::HandleArrived()
{
	bArrived = true;

	// Driven off with something waiting in the road: the end of the path is the tree
	if (CrashGhost && bLeaving)
	{
		Crash();
	}
}

void ARideCar::UpdateCrash(float DeltaSeconds)
{
	if (!CrashGhost || !bLeaving || !Spline)
	{
		return;
	}

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);

	if (!bGhostShown && !bCrashed && Spline->GetSplineLength() - DistanceAlongPath <= GhostShowsBeforeEnd)
	{
		bGhostShown = true;
		GhostShownFor = 0.0f;
		CrashGhost->SetActorHiddenInGame(false);
		if (GhostSting)
		{
			UGameplayStatics::PlaySound2D(this, GhostSting);
		}

		// Whatever was still being said is cut off by what is in the road
		if (LeavingDialogue && LeavingDialogue->IsPlaying())
		{
			LeavingDialogue->Stop();
		}
		if (CrashScream)
		{
			CrashScream->Play();
		}
		UE_LOG(LogHorror_Game, Log, TEXT("'%s': '%s' in the road, %.0f cm short of the tree."), *GetNameSafe(this), *GetNameSafe(CrashGhost), Spline->GetSplineLength() - DistanceAlongPath);
	}

	if (bGhostShown && !bCrashed)
	{
		GhostShownFor += DeltaSeconds;

		// The driver stands on the brake, too late to stop
		if (CrashBraking > 0.0f)
		{
			PaceCap = FMath::Max(Speed - CrashBraking * GhostShownFor, FMath::Min(CrashImpactSpeed, Speed));
		}
	}

	// Eyes go to it, whichever way they were turned, and stay on it while it is ahead; once the wheel is
	// wrenched over and it slides away past the side window, back to the windscreen and the tree coming at it
	if (bGhostShown && !bCrashed && PC && LookAtGhostTime > 0.0f)
	{
		// Every part of it, not just what collides: the ghost has no collision at all, and its colliding
		// bounds are an empty box at the middle of the world
		FVector Origin, Extent;
		CrashGhost->GetActorBounds(false, Origin, Extent);
		const FVector Eye = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : GetActorLocation();
		const FVector Face = Origin + FVector(0.0f, 0.0f, Extent.Z * 0.6f);
		const FRotator ToGhost = (Face - Eye).Rotation();
		const float Heading = GetActorRotation().Yaw;
		const bool bAhead = FMath::Abs(FMath::FindDeltaAngleDegrees(Heading, ToGhost.Yaw)) <= GhostLookCone;
		const FRotator Want = bAhead ? ToGhost : FRotator(-3.0f, Heading, 0.0f);

		// Most of the way there in LookAtGhostTime
		FRotator View = FMath::RInterpTo(PC->GetControlRotation(), Want, DeltaSeconds, 3.0f / LookAtGhostTime);
		View.Roll = 0.0f;
		PC->SetControlRotation(View);
	}

	if (!bCrashed)
	{
		return;
	}

	// The hit throws the view about, dying away
	CrashedFor += DeltaSeconds;
	if (PC && CrashedFor < CrashShakeTime && CrashShakeTime > 0.0f)
	{
		const float Left = 1.0f - CrashedFor / CrashShakeTime;
		const float Amount = CrashShake * Left * Left;
		const FRotator Kick(-Amount * FMath::Sin(CrashedFor * 55.0f) - Amount * 0.5f, Amount * 0.7f * FMath::Sin(CrashedFor * 41.0f + 1.3f), 0.0f);
		PC->SetControlRotation(CrashViewRest + Kick);
	}

	// The ringing goes as the white gives way to whatever comes next
	if (Ringing.IsValid() && CrashedFor >= WhiteOutHold - 1.5f)
	{
		Ringing->FadeOut(1.5f, 0.0f);
		Ringing.Reset();
	}
}

void ARideCar::Crash()
{
	if (bCrashed)
	{
		return;
	}
	bCrashed = true;
	bEnded = true;
	CrashedFor = 0.0f;
	UE_LOG(LogHorror_Game, Log, TEXT("'%s' hit the end of the road."), *GetNameSafe(this));

	for (TActorIterator<ADialogueSequence> It(GetWorld()); It; ++It)
	{
		if (It->IsPlaying())
		{
			It->Stop();
		}
	}
	if (CrashGhost)
	{
		CrashGhost->SetActorHiddenInGame(true);
	}

	// Heard from inside the car, so not placed anywhere
	if (CrashSound)
	{
		UGameplayStatics::PlaySound2D(this, CrashSound, 1.0f, 1.0f, CrashSoundStartAt);
	}
	if (CrashGlassSound)
	{
		UGameplayStatics::PlaySound2D(this, CrashGlassSound, 0.8f);
	}
	if (WhiteOutSound)
	{
		if (UAudioComponent* Ring = UGameplayStatics::SpawnSound2D(this, WhiteOutSound, WhiteOutVolume))
		{
			Ring->FadeIn(1.0f, WhiteOutVolume);
			Ringing = Ring;
		}
	}

	// The engine dies with it
	EngineStartsIn = -1.0f;
	bEngineRunning = false;
	bEngineOff = true;
	if (Engine)
	{
		Engine->Stop();
	}

	// The story is over: the checkpoint would only reopen the drive away
	UGameplayStatics::DeleteGameInSlot(UHorrorSaveGame::GetSlotName(), UHorrorSaveGame::UserIndex);

	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		CrashViewRest = PC->GetControlRotation();
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, WhiteOutFadeTime, FLinearColor::White, false, true);
		}
	}

	FTimerHandle Unused;
	TSoftObjectPtr<UWorld> Next = EndLevel;
	GetWorldTimerManager().SetTimer(Unused, FTimerDelegate::CreateWeakLambda(this, [this, Next]()
		{
			if (!Next.IsNull())
			{
				UGameplayStatics::OpenLevelBySoftObjectPtr(this, Next);
			}
		}), FMath::Max(WhiteOutHold, 0.1f), false);
}

void ARideCar::HandleExitDialogueFinished()
{
	bExitSaid = true;
}

void ARideCar::UpdateArrival(float DeltaSeconds)
{
	if (!bArrived || bCrashed || bPlayerOut || !Rider.IsValid() || Climbs[1].bActive)
	{
		return;
	}
	ArrivedFor += DeltaSeconds;

	if (ExitClock < 0.0f)
	{
		const bool bReady = !ExitAfterDialogue || bExitSaid || ArrivedFor >= ExitTimeout;
		if (!bReady)
		{
			return;
		}
		ExitClock = 0.0f;
	}

	// From here the player may get out; with the use key it is theirs to do, when they like
	ExitClock += DeltaSeconds;
	if (ExitClock >= ExitDelay && !bPlayerUsesKey)
	{
		LetPlayerOut();
	}
}

void ARideCar::LetPlayerOut()
{
	if (!Rider.IsValid() || bPlayerOut || Climbs[1].bActive)
	{
		return;
	}

	// Everyone was in and the key turned, but the car has not pulled away: it waits for them again.
	// The engine dies and the talk stops; it all starts over once they are back in.
	if (AllAboardFor >= 0.0f && !bLeaving)
	{
		AllAboardFor = -1.0f;
		StopEngine();
		if (LeavingDialogue && LeavingDialogue->IsPlaying())
		{
			LeavingDialogue->Stop();
		}
		UE_LOG(LogHorror_Game, Log, TEXT("'%s': the player got out before pulling away; waiting for them again."), *GetNameSafe(this));
	}
	StartClimb(1, false);
}

void ARideCar::LetPlayerIn()
{
	if (Rider.IsValid() || Climbs[1].bActive)
	{
		return;
	}
	bPlayerOut = false;
	StartClimb(1, true);
}

bool ARideCar::CanPlayerGetIn() const
{
	// A car waiting for the player, or one they have got out of, standing still
	if (!bPlayerUsesKey || Rider.IsValid() || Climbs[1].bActive || bCrashed || bLeaving || IsMoving())
	{
		return false;
	}
	if (!bPlayerBoards && !bPlayerOut)
	{
		return false;
	}
	if (SkipPhase != ESkipPhase::Waiting && SkipPhase != ESkipPhase::Done)
	{
		return false;
	}

	const AHorror_GameCharacter* Player = Cast<AHorror_GameCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || Player->IsSeated() || !Player->GetCapsuleComponent())
	{
		return false;
	}

	// Stood by the passenger door: near the spot the climb starts from, on the same ground
	const FVector Spot = GetBoardingSpot(1).GetLocation();
	const FVector Feet = Player->GetActorLocation() - FVector(0.0, 0.0, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	return FVector::Dist2D(Feet, Spot) <= PlayerUseRadius && FMath::Abs(Feet.Z - Spot.Z) <= 100.0f;
}

bool ARideCar::CanPlayerGetOut() const
{
	if (!bPlayerUsesKey || !Rider.IsValid() || bPlayerOut || Climbs[1].bActive || bCrashed || bLeaving || IsMoving())
	{
		return false;
	}
	if (SkipPhase != ESkipPhase::Waiting && SkipPhase != ESkipPhase::Done)
	{
		return false;
	}

	// The ride the level starts in: out once it has got there and what is said on arriving has been said
	if (bSeatPlayer && !bPlayerHasBeenOut)
	{
		return bArrived && ExitClock >= ExitDelay;
	}
	return true;
}

void ARideCar::UpdatePlayerUse(float DeltaSeconds)
{
	APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
	const bool bOut = Controller && CanPlayerGetOut();
	const bool bIn = Controller && !bOut && CanPlayerGetIn();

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

	if (bPressed && bOut)
	{
		UE_LOG(LogHorror_Game, Log, TEXT("'%s': the player gets out by the passenger door."), *GetNameSafe(this));
		LetPlayerOut();
	}
	else if (bPressed && bIn)
	{
		UE_LOG(LogHorror_Game, Log, TEXT("'%s': the player gets in by the passenger door."), *GetNameSafe(this));
		LetPlayerIn();
	}

	// The note just under the middle of the view, while there is something the key would do
	const bool bShow = (bOut || bIn) && !bPressed;
	UseNoteAlpha = FMath::FInterpConstantTo(UseNoteAlpha, bShow ? 1.0f : 0.0f, DeltaSeconds, 5.0f);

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
			UseNote->SetPrompt(bOut ? GetOutPrompt : GetInPrompt);
		}
		UseNote->SetShown(UseNoteAlpha);
	}
}

void ARideCar::FollowClimbWithView(float DeltaSeconds)
{
	AHorror_GameCharacter* Player = Rider.Get();
	USkeletalMeshComponent* Body = RiderMesh(1);
	APlayerController* Controller = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
	if (!Controller || !Body || ClimbViewFollow <= 0.0f || DeltaSeconds <= 0.0f)
	{
		return;
	}

	// Which way the body faces: square to the line across the shoulders, which turn before the hips do
	static const FName LeftShoulder(TEXT("clavicle_l"));
	static const FName RightShoulder(TEXT("clavicle_r"));
	if (Body->GetBoneIndex(LeftShoulder) == INDEX_NONE || Body->GetBoneIndex(RightShoulder) == INDEX_NONE)
	{
		return;
	}
	FVector Across = Body->GetSocketLocation(RightShoulder) - Body->GetSocketLocation(LeftShoulder);
	Across.Z = 0.0;
	if (!Across.Normalize())
	{
		return;
	}
	const FVector Ahead = FVector::CrossProduct(Across, FVector::UpVector);

	// A little down, at the door handle and then the dash
	FRotator View = FMath::RInterpTo(Controller->GetControlRotation(), FRotator(-6.0f, Ahead.Rotation().Yaw, 0.0f), DeltaSeconds, ClimbViewFollow);
	View.Roll = 0.0f;
	Controller->SetControlRotation(View);
}

void ARideCar::UpdateBoarding(float DeltaSeconds)
{
	// People walked up to the car climb in once they stand at their door
	if (!bSeatRidersAtStart)
	{
		for (int32 Seat : { 0, 2, 3 })
		{
			ASplineFollower* Npc = SeatNpc(Seat);
			if (!Npc || Npc->IsSeated() || Climbs[Seat].bActive || Npc->IsMoving())
			{
				continue;
			}
			if (FVector::Dist2D(Npc->GetActorLocation(), GetBoardingSpot(Seat).GetLocation()) <= BoardingRadius)
			{
				StartClimb(Seat, true);
			}
		}
	}

	// Without the use key, the player is taken in as soon as they come up to their door
	if (bPlayerBoards && !bPlayerUsesKey && !bLeaving && !Rider.IsValid() && !Climbs[1].bActive)
	{
		const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
		if (Pawn && FVector::Dist2D(Pawn->GetActorLocation(), GetBoardingSpot(1).GetLocation()) <= BoardingRadius)
		{
			StartClimb(1, true);
		}
	}

	if (!bLeaveWhenAllAboard || bLeaving)
	{
		// With a crash waiting at the end of the road, that is how it ends instead
		if (bLeaving && !bEnded && EndAfterDriving > 0.0f && !CrashGhost)
		{
			DrivingFor += DeltaSeconds;
			if (DrivingFor >= EndAfterDriving)
			{
				bEnded = true;

				// The story is over: the checkpoint would only reopen the drive away
				UGameplayStatics::DeleteGameInSlot(UHorrorSaveGame::GetSlotName(), UHorrorSaveGame::UserIndex);

				if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
				{
					if (PC->PlayerCameraManager)
					{
						PC->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, EndFadeTime, FLinearColor::Black, false, true);
					}
				}
				FTimerHandle Unused;
				TSoftObjectPtr<UWorld> Next = EndLevel;
				GetWorldTimerManager().SetTimer(Unused, FTimerDelegate::CreateWeakLambda(this, [this, Next]()
					{
						if (!Next.IsNull())
						{
							UGameplayStatics::OpenLevelBySoftObjectPtr(this, Next);
						}
					}), FMath::Max(EndFadeTime, 0.1f), false);
			}
		}
		return;
	}

	bool bAll = true;
	for (int32 Seat : { 0, 2, 3 })
	{
		const ASplineFollower* Npc = SeatNpc(Seat);
		if (Npc && (!Npc->IsSeated() || Climbs[Seat].bActive))
		{
			bAll = false;
		}
	}
	if (bPlayerBoards && (!Rider.IsValid() || Climbs[1].bActive))
	{
		bAll = false;
	}
	if (!bAll)
	{
		return;
	}

	if (AllAboardFor < 0.0f)
	{
		AllAboardFor = 0.0f;
		StartEngine();
		if (LeavingDialogue)
		{
			LeavingDialogue->Play();
		}
	}
	AllAboardFor += DeltaSeconds;
	if (AllAboardFor >= PullAwayAfter)
	{
		bLeaving = true;
		StartMoving();
	}
}

void ARideCar::StartEngine()
{
	if (bEngineRunning || EngineStartsIn >= 0.0f)
	{
		return;
	}
	bEngineOff = false;
	if (EngineStartSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, EngineStartSound, Engine->GetComponentLocation());
	}
	EngineStartsIn = EngineStartSound ? EngineCatchesAfter : 0.0f;
}

void ARideCar::StopEngine()
{
	EngineStartsIn = -1.0f;
	if (!bEngineRunning)
	{
		return;
	}
	bEngineRunning = false;
	bEngineOff = true;
	if (EngineOffFade > 0.0f)
	{
		Engine->FadeOut(EngineOffFade, 0.0f);
	}
	else
	{
		Engine->Stop();
	}
}

void ARideCar::UpdateDriverHands()
{
	if (!Driver || !Driver->IsSeated() || !SteeringWheel)
	{
		return;
	}

	// The wheel as it sits before being turned. The hands are placed round it from there, so they can
	// go round with the turn only as far as DriverHandsFollow and then let the rim slide.
	const USceneComponent* Column = SteeringWheel->GetAttachParent();
	const FTransform Rest = FTransform(SteeringWheelRest.Quaternion(), SteeringWheel->GetRelativeLocation(), SteeringWheel->GetRelativeScale3D())
		* (Column ? Column->GetComponentTransform() : FTransform::Identity);

	// Which way a positive roll takes the top of the wheel, in the angle the hands are measured in
	const float Sense = FRotator(0.0f, 0.0f, 10.0f).RotateVector(FVector::UpVector).Y >= 0.0 ? 1.0f : -1.0f;
	const float Follow = FMath::Clamp(Steer * SteeringRatio * Sense, -DriverHandsFollow, DriverHandsFollow);

	const FTransform Body = CarBody->GetComponentTransform();
	auto Place = [&](float Side)
	{
		// Measured round from the top of the rim towards the driver's right, +Y
		const float Angle = FMath::DegreesToRadians(Side * DriverHandsAt + Follow);
		const float Sin = FMath::Sin(Angle);
		const float Cos = FMath::Cos(Angle);

		FNpcHandGrip Grip;
		Grip.Point = Rest.TransformPosition(FVector(-RimBack, RimRadius * Sin, RimRadius * Cos));

		// Down the rim, away from its top on this side, so the index finger is the upper one
		Grip.Along = Rest.TransformVectorNoScale(FVector(0.0f, Cos, -Sin) * Side);

		Grip.Elbow = Grip.Point + Body.TransformVectorNoScale(FVector(DriverElbows.X, DriverElbows.Y * Side, DriverElbows.Z));
		return Grip;
	};
	Driver->SetSeatedGrip(Place(-1.0f), Place(1.0f), DriverGrip);
}

void ARideCar::UpdateEngine(float DeltaSeconds)
{
	if (!Engine || !EngineLoop)
	{
		return;
	}

	// The key has been turned: the loop comes in once the engine has caught
	if (EngineStartsIn >= 0.0f)
	{
		EngineStartsIn -= DeltaSeconds;
		if (EngineStartsIn < 0.0f)
		{
			Engine->SetSound(EngineLoop);
			Engine->SetVolumeMultiplier(EngineVolume);
			Engine->SetPitchMultiplier(EngineIdlePitch);
			Engine->FadeIn(0.3f, 1.0f);
			bEngineRunning = true;
		}
	}
	if (!bEngineRunning)
	{
		return;
	}

	EnginePace = EngineResponse > 0.0f ? FMath::FInterpTo(EnginePace, Pace, DeltaSeconds, 1.0f / EngineResponse) : Pace;
	const float Load = Speed > 0.0f ? FMath::Clamp(EnginePace / Speed, 0.0f, 1.2f) : 0.0f;
	Engine->SetPitchMultiplier(FMath::Lerp(EngineIdlePitch, EngineCruisePitch, Load));
	Engine->SetVolumeMultiplier(EngineVolume * FMath::Lerp(0.7f, 1.0f, FMath::Min(Load, 1.0f)));

	const bool bMuffled = Rider.IsValid() && !Climbs[1].bActive && EngineInsideCutoff > 0.0f;
	Engine->SetLowPassFilterEnabled(bMuffled);
	if (bMuffled)
	{
		Engine->SetLowPassFilterFrequency(EngineInsideCutoff);
	}
}
