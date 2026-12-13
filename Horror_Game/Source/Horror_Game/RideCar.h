// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "SplineFollower.h"
#include "RideCar.generated.h"

class UPoseableMeshComponent;
class UStaticMeshComponent;
class UAudioComponent;
class USoundBase;
class USpotLightComponent;
class UAnimSequenceBase;
class ADialogueSequence;
class AHorror_GameCharacter;
class USkeletalMeshComponent;
class UNpcWalkAnimInstance;

/**
 *  How whoever sits in a seat is fitted onto it.
 *
 *  The one seated pose came from another car, and on its own it leaves everyone's hips well down inside
 *  these cushions. So the body is slid to put the pelvis bone at Hip, leant back onto the backrest, and
 *  its feet are bent down onto the floor. All in the car body's space, from the seat's own point, with
 *  Y outwards: towards the seat's own door, on either side.
 */
USTRUCT(BlueprintType)
struct FRideSeatFit
{
	GENERATED_BODY()

	/** Fit at all; off leaves the seated pose where it falls */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Seat")
	bool bFit = true;

	/** Where the pelvis bone goes, from the seat's point. The cushion's top less a little sink, plus the hips' own depth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Seat")
	FVector Hip = FVector::ZeroVector;

	/** Degrees to lean back from the pose, about the bottom of the spine. The head is kept looking where it did. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Seat", meta = (ClampMin = "-30.0", ClampMax = "45.0"))
	float Recline = 0.0f;

	/** How high the floor the feet rest on is, from the seat's point */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Seat")
	float Floor = 0.0f;

	/** How far ahead of the hips the ankles may go: short of the seat in front, or of the bump in front of the footwell. 0 for no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Seat", meta = (ClampMin = "0.0"))
	float FeetReach = 0.0f;
};

/**
 *  A car that drives a road laid out in the level, with people in it.
 *
 *  It travels its path the way every walker does and only looks like a car doing it. The body is a
 *  poseable mesh: its wheels are turned by hand from how far and which way the car went each frame,
 *  and it is tilted to sit on the ground under its four wheels, since the path only knows the road's
 *  rough height. There is no vehicle physics, so the drive comes out the same every time and nothing
 *  can tip it over.
 *
 *  Who rides where is set per instance. The player goes in the front passenger seat at the start and
 *  is let out by that door once the car has arrived and what is said on arriving has been said.
 *
 *  Getting in and out is one clip of someone climbing in on the left: played as it is for the left-hand
 *  doors, mirrored for the right, and backwards for getting out. Each door opens and shuts with the
 *  hand on it. A car can also start empty and wait for everyone to climb in, then drive off.
 */
UCLASS(Blueprintable)
class HORROR_GAME_API ARideCar : public ASplineFollower
{
	GENERATED_BODY()

public:

	ARideCar();

	/** At the wheel: sits in the pose as it is, hands on the wheel */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Car|Seats")
	TObjectPtr<ASplineFollower> Driver;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Car|Seats")
	TObjectPtr<ASplineFollower> RearLeftPassenger;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Car|Seats")
	TObjectPtr<ASplineFollower> RearRightPassenger;

	/** Put the player in the front passenger seat at the start */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Seats")
	bool bSeatPlayer = true;

	/** How everyone sits: a driving pose on the people's skeleton */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Seats")
	TObjectPtr<UAnimSequenceBase> SeatedAnimation;

	/** How far the passengers' arms come down off the wheel the pose is holding, towards their laps */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Seats", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PassengerArmsDown = 0.6f;

	/**
	 *  Fitting the driver onto their seat. Sat lower than the others, in line with the wheel: the roof is
	 *  low over the front seats.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Seats")
	FRideSeatFit DriverSeatFit;

	/** Fitting the front passenger, the player, onto their seat: their feet stay off the bump at the front of the footwell */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Seats")
	FRideSeatFit PassengerSeatFit;

	/** Fitting the back seats' passengers: the feet are kept behind the front seats */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Seats")
	FRideSeatFit RearSeatFit;

	/** Let the player out once the car is there and this has finished. Without one, on arriving. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Car|Arrival")
	TObjectPtr<ADialogueSequence> ExitAfterDialogue;

	/** Seconds after arriving to let the player out anyway, in case that conversation never started */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Arrival", meta = (ClampMin = "0.0"))
	float ExitTimeout = 30.0f;

	/** Seconds between everything being ready and the door opening */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Arrival", meta = (ClampMin = "0.0"))
	float ExitDelay = 0.5f;

	/**
	 *  Which line of ExitAfterDialogue the car comes to a stop on: counted from its first line (1, 2, …)
	 *  or, negative, from its last (-1 the last line, -2 the one before). Once that talk starts the car
	 *  eases off and rolls the rest of the way in so as to pull up just as that line goes up, rather than
	 *  run on at full speed and sit parked through the rest of it. 0 drives on at speed to the end.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Arrival")
	int32 ArriveOnLine = -2;

	/** How hard the car brakes for the last of the road when pulling up, in centimetres a second each second */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Arrival", meta = (ClampMin = "10.0"))
	float ArrivalBraking = 120.0f;

	/** The most the car slows by each second on first easing off for the arrival, in centimetres a second each second */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Arrival", meta = (ClampMin = "10.0"))
	float ArrivalEaseOff = 250.0f;

	/** Where the player stands on getting out, in the car body's space: just outside the passenger door */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Arrival")
	FVector PlayerExitPoint = FVector(0.0f, 165.0f, 0.0f);

	/**
	 *  Seconds after someone has climbed out before they push their door shut behind them. Getting out
	 *  ends with them stood in the open door, hand on it, so it goes as they step off rather than
	 *  drifting shut on its own a while after.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Doors", meta = (ClampMin = "0.0"))
	float DoorsOpenFor = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Doors")
	float DoorOpenAngle = 60.0f;

	/**
	 *  Seconds a door takes to swing all the way, open or shut, when nobody's hand is on it. A door swung
	 *  open slows onto its stop and rides a little past it; one swung shut gathers speed into the frame.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Doors", meta = (ClampMin = "0.05"))
	float DoorSwingTime = 0.7f;

	/** How far past its stop a door swung open carries before it comes back, as a share of DoorOpenAngle */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Doors", meta = (ClampMin = "0.0", ClampMax = "0.3"))
	float DoorOvershoot = 0.06f;

	/** Degrees a door slammed shut bounces back off its latch */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Doors", meta = (ClampMin = "0.0"))
	float DoorLatchBounce = 1.5f;

	/** Degrees the body rocks on its springs when a door is slammed, towards that side first. 0 keeps it still. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Doors", meta = (ClampMin = "0.0"))
	float DoorSlamRock = 0.6f;

	/** Centimetres the body dips on its springs when a door is slammed */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Doors", meta = (ClampMin = "0.0"))
	float DoorSlamDip = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Wheels", meta = (ClampMin = "1.0"))
	float WheelRadius = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Wheels")
	float MaxSteerAngle = 35.0f;

	/** Degrees the steering wheel turns for each degree the front wheels do */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Wheels")
	float SteeringRatio = 12.0f;

	/** How quickly the front wheels come round to a new angle */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Wheels", meta = (ClampMin = "0.0"))
	float SteerSpeed = 2.5f;

	/**
	 *  How far either side of the point being steered for the road's bend is measured over, in centimetres.
	 *  The road's path has a few sharp kinks at its points; measured over a short stretch, the wheel spun
	 *  half a turn and back passing each one. Five metres either way spreads them into a bend.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Wheels", meta = (ClampMin = "10.0"))
	float SteerMeasureSpan = 500.0f;

	/** Sit the body on the ground under its wheels rather than at whatever height the path is drawn at */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Ground")
	bool bFollowGround = true;

	/** How quickly the body settles onto a new slope; low enough that small bumps do not shake the view */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Ground", meta = (ClampMin = "0.0"))
	float BodySettleSpeed = 6.0f;

	/**
	 * Painted grass and ferns have no collision, so the car drives through them and they stand up
	 * inside it, round the seats. When play starts, every foliage instance the body will stand over
	 * somewhere on its drive is taken away, if its mesh is shorter than this as modelled (before the
	 * painting scaled it), which keeps the trees. Zero leaves the foliage alone.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Ground", meta = (ClampMin = "0.0"))
	float ClearFoliageBelow = 250.0f;

	/** How far past the body's edges that clearing reaches, for blades leaning in from outside */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Ground", meta = (ClampMin = "0.0"))
	float ClearFoliageMargin = 30.0f;

	/**
	 *  Where on the rim the driver's hands sit, in degrees round from the top: one on each side, 60 being
	 *  ten to two and 90 quarter to three. This wheel leans back, so higher up the rim runs across the
	 *  forearms at a slant and the wrists have to bend sideways to follow it; at quarter to three they
	 *  stay nearly straight.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Driver", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float DriverHandsAt = 90.0f;

	/**
	 *  How many degrees the hands go round with the wheel before it slides through them. A driver
	 *  taking a long bend lets the rim run through their fingers rather than winding their arms up.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Driver", meta = (ClampMin = "0.0"))
	float DriverHandsFollow = 45.0f;

	/** The middle of the rim, in the steering wheel's own space: its radius, and how far it stands back from the mesh's origin towards the driver */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Driver", meta = (ClampMin = "1.0"))
	float RimRadius = 16.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Driver")
	float RimBack = 23.2f;

	/** How the driver's hands close round the rim */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Driver")
	FHandGripShape DriverGrip;

	/** Where each elbow bends towards, from its hand, in the car body's space with Y pointing out of the car on that side */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Driver")
	FVector DriverElbows = FVector(-20.0f, 20.0f, -30.0f);

	/**
	 *  The engine: a loop, played from the front of the car, its pitch rising with the speed. It stops
	 *  once the driver has got out.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Sound")
	TObjectPtr<USoundBase> EngineLoop;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Sound", meta = (ClampMin = "0.0"))
	float EngineVolume = 0.8f;

	/** The loop's pitch standing still, and at the path's full speed */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Sound", meta = (ClampMin = "0.1"))
	float EngineIdlePitch = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Sound", meta = (ClampMin = "0.1"))
	float EngineCruisePitch = 1.1f;

	/** Seconds the pitch takes to follow a change of speed, so the engine does not jump with every bend */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Sound", meta = (ClampMin = "0.0"))
	float EngineResponse = 0.8f;

	/** Muffle it to this many hertz while the player is inside, as it is through a car's bulkhead. 0 leaves it open. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Sound", meta = (ClampMin = "0.0"))
	float EngineInsideCutoff = 4000.0f;

	/** Seconds the engine takes to die away once switched off */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Sound", meta = (ClampMin = "0.0"))
	float EngineOffFade = 1.0f;

	/** Running when the level opens. Off, it is started once everyone has climbed in. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Sound")
	bool bEngineRunningAtStart = true;

	/** Turning the key, before the loop takes over */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Sound")
	TObjectPtr<USoundBase> EngineStartSound;

	/** Seconds after the key is turned that the running loop comes in */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Sound", meta = (ClampMin = "0.0"))
	float EngineCatchesAfter = 1.2f;

	/** Played at a door as it starts to open, and as it closes */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Sound")
	TObjectPtr<USoundBase> DoorOpenSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Sound")
	TObjectPtr<USoundBase> DoorShutSound;

	/**
	 *  Someone climbing into a car through a left-hand door, on the people's skeleton, ending sat with
	 *  their hands on the wheel. The right-hand doors play it mirrored; getting out plays it backwards.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out")
	TObjectPtr<UAnimSequenceBase> EnterAnimation;

	/** Seconds into the clip that the hand pulls the door open, and that it starts pulling it shut */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out", meta = (ClampMin = "0.0"))
	float DoorOpensAt = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out", meta = (ClampMin = "0.0"))
	float DoorShutsAt = 3.3f;

	/**
	 *  Seconds from DoorOpensAt that the hand is pulling the door open. Over them the door goes with the
	 *  hand, as far along its path as the hand is along its own, so it neither leads nor lags it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out", meta = (ClampMin = "0.05"))
	float DoorPullTime = 0.6f;

	/**
	 *  How far outside the hands and fingertips of someone in the seat its door keeps. Swung shut, it is held
	 *  off them while they pull it to and slams once they let go; pushed open, it goes ahead of them. So it
	 *  never closes through a hand. 0 lets it go through them.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out", meta = (ClampMin = "0.0"))
	float DoorHandRoom = 5.0f;

	/**
	 *  The stretch of the clip in which the feet go from the ground outside up onto the car's floor.
	 *  The clip's car is lower than this one, so over this stretch the body is lifted from standing on
	 *  the real ground to sitting on the real seat.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out", meta = (ClampMin = "0.0"))
	float StepInFrom = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out", meta = (ClampMin = "0.0"))
	float StepInTo = 3.3f;

	/** Getting out runs the clip back to here: standing at the open door, about to walk off */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out", meta = (ClampMin = "0.0"))
	float ClimbOutUntil = 1.6f;

	/** Seconds of the clip at its seat end over which it blends with the seated pose */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out", meta = (ClampMin = "0.0"))
	float SeatBlendTime = 0.6f;

	/** Seconds over which a body eases from one way of being driven into the next, starting and ending a climb */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out", meta = (ClampMin = "0.0"))
	float PoseCarryTime = 0.35f;

	/**
	 *  Where the player steps to while getting out, in the seat's space with Y pointing out of the car on
	 *  their side: back along the car and out from it. The clip leaves them standing in the door's swing,
	 *  holding it, and the door would shut through their head.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out")
	FVector PlayerStepAside = FVector(-35.0f, 30.0f, 0.0f);

	/** Seconds of the clip, before it ends, over which the player steps aside */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out", meta = (ClampMin = "0.0"))
	float StepAsideOver = 1.2f;

	/** Seconds over which someone who started climbing in from a little off the clip's start is drawn onto it */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out", meta = (ClampMin = "0.0"))
	float StartCorrectionTime = 0.8f;

	/** Put the assigned people in their seats when the level opens. Off, they walk up and climb in. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out")
	bool bSeatRidersAtStart = true;

	/**
	 *  With bSeatRidersAtStart off, those of the assigned people who are in their seats already when the
	 *  level opens, having got to the car first; only the rest walk up. Give them no path of their own,
	 *  or they set off along it out of the seat.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Car|Getting In and Out")
	TArray<TObjectPtr<ASplineFollower>> AlreadySeated;

	/**
	 *  Wait for the player to climb into the passenger seat. With bPlayerUsesKey they get in on pressing
	 *  the key by its door; without, as soon as they come within BoardingRadius of it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out")
	bool bPlayerBoards = false;

	/**
	 *  The player gets in and out themselves, with one of UseKeys. In: standing by the passenger door of
	 *  a car that is waiting for them, or that they have got out of. Out: once the car has stopped and
	 *  can be left, which on the ride the level starts in is once it has arrived and what is said on
	 *  arriving has been said, and in a car being boarded is right up to pulling away: getting out once
	 *  everyone is in and the key has been turned stops the engine and the talk, and they start over
	 *  when the player is back in. Off, they are put in and let out without being asked.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Player")
	bool bPlayerUsesKey = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Player")
	TArray<FKey> UseKeys;

	/** How near the spot outside the passenger door the player has to be for the key to get them in */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Player", meta = (ClampMin = "10.0"))
	float PlayerUseRadius = 160.0f;

	/** What the note says while the key would get the player in, and while it would get them out */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Player")
	FText GetInPrompt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Player")
	FText GetOutPrompt;

	/**
	 *  How quickly the player's view is drawn round to where their body faces while they climb in or out,
	 *  so they see the door they are reaching for and the seat they are turning into. 0 leaves it alone.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Player", meta = (ClampMin = "0.0"))
	float ClimbViewFollow = 3.0f;

	/** True while the use key would put the player in the passenger seat */
	UFUNCTION(BlueprintPure, Category="Car")
	bool CanPlayerGetIn() const;

	/** True while the use key would let the player out */
	UFUNCTION(BlueprintPure, Category="Car")
	bool CanPlayerGetOut() const;

	/** Have the player climb in by the passenger door, from wherever they stand */
	UFUNCTION(BlueprintCallable, Category="Car")
	void LetPlayerIn();

	/** How near the spot outside a door someone has to be to climb in */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Getting In and Out", meta = (ClampMin = "10.0"))
	float BoardingRadius = 200.0f;

	/** Once everyone is in: start the engine and drive the car's path */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Leaving")
	bool bLeaveWhenAllAboard = false;

	/** Seconds from the key being turned to pulling away */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Leaving", meta = (ClampMin = "0.0"))
	float PullAwayAfter = 2.5f;

	/** Seconds of driving away before the screen goes dark and EndLevel opens. 0 never ends. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Leaving", meta = (ClampMin = "0.0"))
	float EndAfterDriving = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Leaving", meta = (ClampMin = "0.0"))
	float EndFadeTime = 2.5f;

	/** Where the story ends up after driving off: the main menu, with the checkpoint cleared */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Leaving")
	TSoftObjectPtr<UWorld> EndLevel;

	/**
	 *  What gets said on the way out, started with the engine: the talk in the car as everyone gets their
	 *  breath back, ending with the pull away and the first stretch of road.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Car|Leaving")
	TObjectPtr<ADialogueSequence> LeavingDialogue;

	/**
	 *  The way the game ends: round a corner something is standing in the road, the wheel is wrenched
	 *  over and the drive ends in a tree. The path is drawn into the tree; reaching its end is the hit.
	 *  This is what stands in the road, hidden until the car is GhostShowsBeforeEnd short of the tree.
	 *  Left empty, the drive simply carries on to EndAfterDriving.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Car|Crash")
	TObjectPtr<AActor> CrashGhost;

	/** Centimetres short of the end of the path at which the ghost is there in the headlights */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash", meta = (ClampMin = "0.0"))
	float GhostShowsBeforeEnd = 2500.0f;

	/** The scream, started as the ghost is seen */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Car|Crash")
	TObjectPtr<ADialogueSequence> CrashScream;

	/** About how long the view takes to be drawn round onto the ghost, wherever the player was looking (0 leaves the view alone) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash", meta = (ClampMin = "0.0"))
	float LookAtGhostTime = 0.25f;

	/** The eyes stay on the ghost while it is within this many degrees of straight ahead, then go back to the road */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float GhostLookCone = 35.0f;

	/**
	 *  How hard the driver stands on the brake once the ghost is seen (cm/s/s). It keeps the ghost in the
	 *  headlights a moment longer, and the car still goes into the tree at no less than CrashImpactSpeed.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash", meta = (ClampMin = "0.0"))
	float CrashBraking = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash", meta = (ClampMin = "0.0"))
	float CrashImpactSpeed = 600.0f;

	/** The sting as it is seen */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash")
	TObjectPtr<USoundBase> GhostSting;

	/** The hit: metal into wood, and the glass going */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash")
	TObjectPtr<USoundBase> CrashSound;

	/** Seconds into CrashSound that the hit itself is: the recording has a breath of silence first */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash", meta = (ClampMin = "0.0"))
	float CrashSoundStartAt = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash")
	TObjectPtr<USoundBase> CrashGlassSound;

	/** What is heard in the white: a ringing in the ears */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash")
	TObjectPtr<USoundBase> WhiteOutSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash", meta = (ClampMin = "0.0"))
	float WhiteOutVolume = 0.6f;

	/** Seconds from the hit to a white screen */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash", meta = (ClampMin = "0.0"))
	float WhiteOutFadeTime = 0.25f;

	/** Seconds the white holds before EndLevel opens */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash", meta = (ClampMin = "0.0"))
	float WhiteOutHold = 4.0f;

	/** How hard the view is thrown about by the hit, in degrees, dying away over CrashShakeTime */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash", meta = (ClampMin = "0.0"))
	float CrashShake = 7.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Crash", meta = (ClampMin = "0.0"))
	float CrashShakeTime = 0.5f;

	/**
	 *  Let the player skip the drive in. While they ride along to wherever the path ends, holding one of
	 *  SkipKeys for SkipHoldTime goes straight on through SkipTo to the next level. With no SkipTo it
	 *  fades to black, cuts what is being said down to its last SkipKeepsLastLines, and puts the car far
	 *  enough short of the end to say those on the way to SkipLandsBeforeEnd, driving the rest of the
	 *  way in from there.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Skip")
	bool bPlayerCanSkip = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Skip")
	TArray<FKey> SkipKeys;

	/**
	 *  Where a skip takes the player: the way into the next level, gone through at once. On the
	 *  Beginning road that is the zone by the house, so skipping starts the player at the front door
	 *  in Play with the others, the drive, the arrival and the walk up all left out. Can be done the
	 *  whole time they are still in the car. Left empty, a skip only cuts the drive short instead
	 *  (SkipKeepsLastLines, SkipLandsBeforeEnd).
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Car|Skip")
	TObjectPtr<class ALevelTransitionZone> SkipTo;

	/** Seconds the key has to be held, so a stray tap does not throw the drive away */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Skip", meta = (ClampMin = "0.1"))
	float SkipHoldTime = 1.2f;

	/**
	 *  Centimetres short of the end of the path at which what a skip keeps of the talk has been said.
	 *  Far enough out that whatever is waiting along the last stretch is still driven into rather than
	 *  jumped over: on the Beginning road the talk of arriving starts at a zone about 80 m out, and
	 *  110 m leaves a couple of seconds between the two, as the drive itself does.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Skip", meta = (ClampMin = "0.0"))
	float SkipLandsBeforeEnd = 11000.0f;

	/**
	 *  How many lines at the end of what is being said on the way a skip still keeps. On the Beginning
	 *  road the last four are Seohyun showing how the detector works (TAB to look, Q to switch it on,
	 *  E for the torch), which is how the player learns the keys, and the talk of arriving opens with
	 *  thanks for it. The chatter before them goes; these start as the picture comes back, and
	 *  the car comes back in far enough out to fit them in. 0 cuts the whole of it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Skip", meta = (ClampMin = "0"))
	int32 SkipKeepsLastLines = 4;

	/** What the corner note says */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Skip")
	FText SkipPrompt;

	/** Seconds the note shows at the start of the ride, so the player knows it can be done */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Skip", meta = (ClampMin = "0.0"))
	float SkipPromptAtStart = 6.0f;

	/** Seconds the note stays after the key is let go of short of skipping */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Skip", meta = (ClampMin = "0.0"))
	float SkipPromptLinger = 2.5f;

	/** Seconds to fade to black, to stay there while the car is moved, and to come back in */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Skip", meta = (ClampMin = "0.0"))
	float SkipFadeOut = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Skip", meta = (ClampMin = "0.0"))
	float SkipBlackHold = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Car|Skip", meta = (ClampMin = "0.0"))
	float SkipFadeIn = 1.0f;

	/** Skip the drive in now, without the fade: what holding the key leads to */
	UFUNCTION(BlueprintCallable, Category="Car")
	void SkipDrive();

	/** True while the drive in can still be skipped */
	UFUNCTION(BlueprintPure, Category="Car")
	bool CanSkipDrive() const;

	/** How far along the path a skip now would put the car, given what it keeps of the talk */
	UFUNCTION(BlueprintPure, Category="Car")
	float GetSkipLanding() const;

	/** Swing the front doors open or shut */
	UFUNCTION(BlueprintCallable, Category="Car")
	void SetDoorsOpen(bool bDriverSide, bool bPassengerSide);

	/** Have the player climb out of the passenger door */
	UFUNCTION(BlueprintCallable, Category="Car")
	void LetPlayerOut();

	/** Have someone riding climb out of their door. False if they are not in a seat of this car, or already on the way out. */
	bool LetOut(ASplineFollower* Who);

	/**
	 *  Where someone stands to climb into a seat, on the ground outside its door, facing the way the
	 *  clip starts: 0 driver, 1 front passenger, 2 rear left, 3 rear right. For laying paths to.
	 */
	UFUNCTION(BlueprintCallable, Category="Car")
	FTransform GetBoardingSpot(int32 Seat) const;

protected:

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** The car itself. Wheels and doors are bones, turned by hand every frame. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UPoseableMeshComponent> CarBody;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> SteeringWheel;

	/** Where each rider's feet go, facing up the car. They tilt with the body. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> SeatDriver;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> SeatPassenger;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> SeatRearLeft;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> SeatRearRight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USpotLightComponent> HeadlightLeft;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USpotLightComponent> HeadlightRight;

	/** The engine's sound, over the front axle */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UAudioComponent> Engine;

private:

	struct FWheel
	{
		FName Bone;
		FTransform Rest;
	};

	struct FDoor
	{
		FName Bone;
		FTransform Rest;

		/** How far open it is, as a share of DoorOpenAngle */
		float Open = 0.0f;

		/** Where it is swinging to, from where, and how far through that swing it is (1 once there) */
		float Want = 0.0f;
		float From = 0.0f;
		float SwingT = 1.0f;
		float SwingTime = 0.0f;

		float CloseIn = -1.0f;

		/** A hand has it this frame and has put it where it is: it does not swing on its own */
		bool bHeld = false;

		/** Degrees it is knocked past where it is by a bump, and the seconds into that bump */
		float BumpDegrees = 0.0f;
		float BumpTime = 0.0f;
		float BumpFor = -1.0f;

		/** Degrees the hands of whoever is in its seat hold it open by, this frame: it shows no less open */
		float HandFloor = 0.0f;

		/** How far open it was shown last frame, hands and all, as a share of DoorOpenAngle */
		float Shown = 0.0f;

		/** The angle last put on the bone, so a door at rest is not posed again every frame */
		float PosedDegrees = 0.0f;

		bool bValid = false;
	};

	/** Wheels in a fixed order: front left, front right, rear left, rear right. Left is -Y. */
	TArray<FWheel> Wheels;

	/** Doors in seat order: driver, front passenger, rear left, rear right. A car without rear doors leaves those invalid. */
	FDoor Doors[4];

	/** Someone climbing in or out of one seat */
	struct FClimb
	{
		bool bActive = false;
		bool bIn = false;
		float Time = 0.0f;
		float Elapsed = 0.0f;

		/** The clip's root turned and moved to put its seat end on this seat, height at the seat end */
		FVector Offset = FVector::ZeroVector;

		/** The ground outside the door, as a height in the body mesh's space */
		float GroundZ = 0.0f;

		/** How far off the clip's start the climber really was, drawn in over StartCorrectionTime */
		FVector Correction = FVector::ZeroVector;

		/** PlayerStepAside in the body mesh's space, for the player getting out */
		FVector StepAside = FVector::ZeroVector;

		bool bDoorOpened = false;
		bool bDoorShut = false;

		/** The hand has had hold of the door through its pull */
		bool bDoorHeld = false;
	};
	FClimb Climbs[4];

	/** Where the clip and the seated pose have the hips, in the body mesh's space, read once */
	bool bClipRead = false;
	float ClipLength = 0.0f;

	/** How far the hand pulling the door open has gone along its path, at even steps over DoorPullTime: 0 to 1 */
	TArray<float> DoorPull;

	FVector ClipPelvisStart = FVector::ZeroVector;
	FVector ClipPelvisEnd = FVector::ZeroVector;
	FVector ClipPelvisOut = FVector::ZeroVector;
	FVector SeatPelvis = FVector::ZeroVector;

	bool bEngineRunning = false;
	float EngineStartsIn = -1.0f;
	float AllAboardFor = -1.0f;
	bool bLeaving = false;
	float DrivingFor = 0.0f;
	bool bEnded = false;
	float Wheelbase = 270.0f;
	float Track = 160.0f;
	FRotator SteeringWheelRest = FRotator::ZeroRotator;

	FVector LastLocation = FVector::ZeroVector;
	float LastYaw = 0.0f;
	bool bHasLast = false;
	float WheelSpin = 0.0f;
	float Steer = 0.0f;

	/** How fast the car went last frame, in centimetres a second */
	float Pace = 0.0f;

	/** The speed the engine sounds at: Pace, followed slowly */
	float EnginePace = 0.0f;
	bool bEngineOff = false;

	float BodyPitch = 0.0f;
	float BodyRoll = 0.0f;
	float BodyLift = 0.0f;

	bool bArrived = false;
	bool bExitSaid = false;
	bool bPlayerOut = false;
	bool bDriverOut = false;
	float ArrivedFor = 0.0f;

	/** Seconds into getting the player out: the door swings first, then they are stood outside it */
	float ExitClock = -1.0f;

	TWeakObjectPtr<AHorror_GameCharacter> Rider;

	/** Find the wheel and door bones in the mesh's reference pose */
	void ReadRig();

	/** Put each assigned NPC in its seat: all of them, or with bSeatRidersAtStart off those AlreadySeated */
	void SeatPeople();

	/** Put the player in, once there is a player and it has finished setting itself up */
	void TrySeatPlayer();

	void UpdateWheels(float DeltaSeconds);

	/** Tilt and lift the body onto the ground under its wheels. A negative delta snaps. */
	void UpdateGround(float DeltaSeconds);

	/** Take the short foliage out from under everywhere the body will stand, here and along the path */
	void ClearFoliageUnderDrive();

	/** Watch the skip keys, keep the corner note up to date, and run the fade round a skip */
	void UpdateSkip(float DeltaSeconds);

	enum class ESkipPhase : uint8 { Waiting, FadingOut, Black, FadingIn, Done };
	ESkipPhase SkipPhase = ESkipPhase::Waiting;
	float SkipHeld = 0.0f;
	float SkipClock = 0.0f;
	float SkipPromptFor = 0.0f;
	float SkipPromptAlpha = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<class USkipPromptWidget> SkipNote;

	void UpdateDoors(float DeltaSeconds);
	void UpdateArrival(float DeltaSeconds);

	/** Ease off for the end of the road in time with the talk of arriving: see ArriveOnLine. Before the move, for this frame's pace. */
	void UpdateArrivalPace(float DeltaSeconds);

	/** The pace the car is easing in at, in centimetres a second; negative until it starts easing off */
	float ArrivalPace = -1.0f;

	/** Put the driver's hands on the rim, turned with the wheel as far as they go with it */
	void UpdateDriverHands();

	/** Pitch the engine to the speed, muffle it for whoever is inside, and switch it off when the driver gets out */
	void UpdateEngine(float DeltaSeconds);

	/** Everyone riding, so the ground traces see through them */
	void CollectRiders(TArray<AActor*>& Out) const;

	/** The seat by number, who is assigned to it, their body and its anim instance */
	USceneComponent* SeatComponent(int32 Seat) const;
	ASplineFollower* SeatNpc(int32 Seat) const;
	USkeletalMeshComponent* RiderMesh(int32 Seat) const;
	UNpcWalkAnimInstance* RiderAnim(int32 Seat) const;
	float ArmsDownFor(int32 Seat) const { return Seat == 0 ? 0.0f : PassengerArmsDown; }

	/** Read where the climbing clip and the seated pose put the hips */
	bool ReadClip();

	const FRideSeatFit& SeatFitFor(int32 Seat) const { return Seat == 0 ? DriverSeatFit : (Seat == 1 ? PassengerSeatFit : RearSeatFit); }

	/** Where the seated hips end up in a body mesh's space with the mesh at MeshWorld: fitted, or the pose's own */
	FVector SeatedHipIn(int32 Seat, const FTransform& MeshWorld) const;

	/** Hand every rider's anim the fit for their seat, in their own mesh's space */
	void UpdateSeatFits();

	/** Start someone climbing into or out of a seat */
	void StartClimb(int32 Seat, bool bIn);

	/** Move every climb on a frame: the clip, the doors, and handing over at the end */
	void UpdateClimbs(float DeltaSeconds);
	void EndClimb(int32 Seat);

	/** The clip's root for this seat at this moment: turned onto the seat, lifted between ground and floor */
	FTransform ClimbRoot(int32 Seat, float Time, float Elapsed) const;

	/** Hips in the clip's space at a moment, mirrored for a right-hand door */
	FVector ClipPelvis(const FVector& Unmirrored, int32 Seat) const;

	/** The ground under a point in the world, as a height in the given mesh's space */
	float GroundUnder(const FVector& World, const USkeletalMeshComponent* Mesh, float Fallback) const;

	/** Watch for people reaching their doors, and for everyone being in */
	void UpdateBoarding(float DeltaSeconds);

	void StartEngine();
	void StopEngine();

	/** The ending: the ghost in the road, then the tree. See CrashGhost. */
	void UpdateCrash(float DeltaSeconds);
	void Crash();
	bool bGhostShown = false;
	bool bCrashed = false;
	float GhostShownFor = 0.0f;
	float CrashedFor = 0.0f;
	FRotator CrashViewRest = FRotator::ZeroRotator;
	TWeakObjectPtr<UAudioComponent> Ringing;

	void OpenDoor(int32 Seat);
	void CloseDoor(int32 Seat, float After);

	/** Start a door swinging, on its own, to open or shut */
	void SwingDoor(FDoor& Door, float To);

	/** A hand has the door: put it exactly this far open for this frame */
	void HoldDoor(int32 Seat, float Open);

	/** The hand lets go of the door it pulled open, which rides on a little past its stop and back */
	void ReleaseDoor(int32 Seat);

	/** How far the hand pulling a door open has drawn it at this moment of the clip */
	float DoorPullAt(float Time) const;

	/** Keep a seat's door open past the hands of whoever is climbing through it, this frame */
	void HoldDoorOffHands(int32 Seat);

	/** A door slammed on one side: the body rocks and dips on its springs */
	void SlamRock(float Side);

	/** The roll and drop the slams under way are giving the body this frame */
	void UpdateSlamRock(float DeltaSeconds);

	struct FSlam
	{
		float Side = 0.0f;
		float Age = 0.0f;
	};
	TArray<FSlam> Slams;
	float SlamRoll = 0.0f;
	float SlamDrop = 0.0f;

	/** Watch the use key, get the player in or out on it, and keep its note up to date */
	void UpdatePlayerUse(float DeltaSeconds);

	/** Draw the player's view round to where their climbing body faces */
	void FollowClimbWithView(float DeltaSeconds);

	/** The player has been out of this car at least once: what is left is getting back in and out as they like */
	bool bPlayerHasBeenOut = false;

	bool bUseKeyWasDown = false;
	float UseNoteAlpha = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<class USkipPromptWidget> UseNote;

	UFUNCTION()
	void HandleArrived();

	UFUNCTION()
	void HandleExitDialogueFinished();
};
