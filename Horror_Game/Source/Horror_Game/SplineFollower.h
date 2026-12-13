// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NpcWalkAnimInstance.h"
#include "SplineFollower.generated.h"

class USplineComponent;
class USkeletalMeshComponent;
class ADialogueSequence;
class ARideCar;

/** Fired on reaching the end of a path that does not loop, so a blueprint can take it from there */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FSplineFollowerFinished);

/**
 *  Rides a path that is laid out somewhere else in the level.
 *
 *  The path deliberately does not belong to this actor. A spline parented to the thing that travels
 *  it moves whenever that thing moves, so the traveller drags its own route along behind it and
 *  never arrives. Keeping the two apart is the whole point of the class.
 */
UCLASS(Blueprintable)
class HORROR_GAME_API ASplineFollower : public AActor
{
	GENERATED_BODY()

public:

	ASplineFollower();

	/**
	 *  The actor carrying the spline to follow. Set per instance in the level, because which path a
	 *  given car takes is a fact about this corner of this level, not about cars.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Path")
	TObjectPtr<AActor> Path;

	/** Centimetres a second */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path", meta = (ClampMin = "0.0"))
	float Speed = 1200.0f;

	/** Seconds to sit still before pulling away, so the player has a moment to look around first */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path", meta = (ClampMin = "0.0"))
	float StartDelay = 2.0f;

	/**
	 *  How much faster to walk while legs are still waiting to be walked.
	 *
	 *  A player who runs ahead sets the next scene going early, and the group is then a room
	 *  behind with somewhere else to be. Rather than jump them there, they hurry — at a brisk walk,
	 *  no more: the stride stretches to MaxStrideScale and no further, so anything faster skates,
	 *  and two and a half times walking pace read as someone sprinting up the stairs on their own.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path", meta = (ClampMin = "1.0"))
	float CatchUpSpeed = 1.35f;

	/** Set off on its own at begin play, rather than waiting for something to call StartMoving */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path")
	bool bAutoStart = true;

	/**
	 *  Drop onto the start of the path at begin play.
	 *
	 *  Clear it for anything that has somewhere else to be until its turn comes — a passenger in a
	 *  car should stay in the car, not jump to the top of a walk it has not been asked to take yet.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path")
	bool bSnapAtBeginPlay = true;

	/**
	 *  A conversation to start on arriving. Chaining a walk to the line that follows it is what
	 *  makes the line land as the group gets there, rather than at whatever second a timer says.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Path")
	TObjectPtr<ADialogueSequence> StartDialogue;

	/** Run the path again from the top on reaching the end */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path")
	bool bLoop = false;

	/**
	 *  Turn to face the way the path is going.
	 *
	 *  Only the yaw is taken. The pitch a spline reports is whatever its points' heights happen to
	 *  imply, and on a path drawn by hand that is a lurch at every point rather than a slope.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path")
	bool bOrientToPath = true;

	/**
	 *  Degrees a second the walker is allowed to turn.
	 *
	 *  A path drawn by a router is a run of straight segments, and the heading it reports jumps the
	 *  instant one segment ends. Handing that straight to the actor spins it on the spot between two
	 *  frames, which is the jerk you see at every corner. Turning at a person's pace hides the joins.
	 *  Zero means snap, which is what the old behaviour was.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path", meta = (ClampMin = "0.0"))
	float TurnRate = 600.0f;

	/**
	 *  How far up the path to look when deciding which way to face, in centimetres.
	 *
	 *  Facing the segment underfoot means the walker is still square to the old corridor as it
	 *  reaches the corner, and only swings round once it is past. Aiming at a point ahead turns it
	 *  into the corner the way a person does — they look where they are going before they get there.
	 *  Zero, the default, faces the path exactly underfoot, which is what reads as looking where
	 *  you are going. Raise it for a walker that should lead into its corners.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path", meta = (ClampMin = "0.0"))
	float LookAhead = 0.0f;

	/**
	 *  How much to slow down while still coming round to face the way the path goes.
	 *
	 *  Turning takes time, and walking full speed through that time carries the walker sideways
	 *  down the new corridor while still square to the old one. Slowing until they are pointed the
	 *  right way is what a person does at a corner, and it keeps them facing where they travel.
	 *  One means never slow down.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float CorneringSpeed = 0.2f;

	/**
	 *  How much of its pace it keeps going up or down a stair, 0 to 1. Nobody takes a stair at a
	 *  corridor walk, and the player is slowed on them too, so this keeps the two together.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float StairSpeedScale = 0.65f;

	/**
	 *  Played while it is travelling.
	 *
	 *  An in-place clip, not a root-motion one. The path already supplies every centimetre of the
	 *  travel, so a clip that also moves the actor would either double the speed or drag it off the
	 *  route entirely — the legs are the only part of the walk this needs.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Animation")
	TObjectPtr<UAnimSequenceBase> WalkAnimation;

	/** Played while it is standing still, including before it sets off and after it arrives */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Animation")
	TObjectPtr<UAnimSequenceBase> IdleAnimation;

	/**
	 *  Where in the walk to stand, as a fraction of it, when there is no idle animation.
	 *
	 *  A skeletal mesh with nothing playing falls back to the pose it was built in, and for these
	 *  characters that is a T-pose — arms straight out through the whole conversation. Holding one
	 *  frame of the walk instead is still a placeholder, but it is a person standing. Pick the part
	 *  of the stride where the feet pass each other and it reads as standing still.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Animation", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float IdlePoseFraction = 0.25f;

	/**
	 *  How fast to run the walk clip, when the stride is not being fitted to the pace.
	 *
	 *  The clip was authored at whatever pace its animator walked at, and the path is travelled at
	 *  Speed, so the two rarely agree and the feet skate. Dial this until they stop. With
	 *  bFitStrideToPace on, the play rate is worked out every frame instead and this is not used.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Animation", meta = (ClampMin = "0.05"))
	float WalkPlayRate = 1.0f;

	/**
	 *  Fit the legs to the pace by taking longer steps as well as quicker ones.
	 *
	 *  Quickening the clip alone makes anything faster than its own pace whir its legs like a film run
	 *  fast. A person who hurries mostly lengthens their stride, so this does both, and bends the legs
	 *  with IK so the stretched feet still land. It follows the pace actually walked, so the feet also
	 *  stay put while slowing into a corner or hurrying to catch up.
	 *
	 *  Needs an in-place clip that keeps its travel on the root (the _RM ones), because that travel is
	 *  how the clip's own pace is measured. A clip without it falls back to WalkPlayRate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Animation")
	bool bFitStrideToPace = true;

	/** Longest step to stretch to, as a multiple of the clip's own. Past about 1.4 it reads as lunging. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Animation", meta = (ClampMin = "1.0", ClampMax = "2.0"))
	float MaxStrideScale = 1.35f;

	/** Shortest step to shrink to when slowing down, as a multiple of the clip's own */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Animation", meta = (ClampMin = "0.3", ClampMax = "1.0"))
	float MinStrideScale = 0.8f;

	/** Seconds to blend between walking and standing, so setting off and stopping do not snap */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Animation", meta = (ClampMin = "0.0"))
	float WalkBlendTime = 0.25f;

	/**
	 *  Played in place of the walk while crawling, and held for standing still on all fours.
	 *
	 *  Like the walks, an in-place clip that keeps its travel on the root, which is how its own pace is
	 *  measured. It plays at whatever rate the pace needs; the stride is never stretched, because the
	 *  stretch is worked out on the legs alone and hands that stay put while the knees reach look wrong.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Animation")
	TObjectPtr<UAnimSequenceBase> CrawlAnimation;

	/** Centimetres a second while crawling, in place of Speed */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path", meta = (ClampMin = "0.0"))
	float CrawlSpeed = 80.0f;

	/**
	 *  Seconds to go down onto all fours, or get back up.
	 *
	 *  The two poses are simply blended over this long, which reads as a body folding down to the floor
	 *  rather than a person kneeling — about right for something that is not a person.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Animation", meta = (ClampMin = "0.0"))
	float CrawlBlendTime = 0.7f;

	/** Drop onto all fours, or get back up. Whatever it was doing, walking or standing, it carries on doing in the new gait. */
	UFUNCTION(BlueprintCallable, Category="Path")
	void SetCrawling(bool bCrawl);

	/** True while on all fours */
	UFUNCTION(BlueprintPure, Category="Path")
	bool IsCrawling() const { return bCrawling; }

	/**
	 *  Leave whatever path it was on and come straight at the played character, until within
	 *  ApproachStopDistance; then stand there facing them. It keeps coming if they back off.
	 *
	 *  Straight means straight: nothing is steered round, so walls and furniture are walked through.
	 *  For a ghost that is the point. Stage it where the line to the player is clear if that matters.
	 */
	UFUNCTION(BlueprintCallable, Category="Path|Approach")
	void ApproachPlayer(bool bCrawl = false);

	/** Stop coming and stand where it is */
	UFUNCTION(BlueprintCallable, Category="Path|Approach")
	void StopApproach();

	/** True from ApproachPlayer until StopApproach, a new path, or being hidden by a scene cue */
	UFUNCTION(BlueprintPure, Category="Path|Approach")
	bool IsApproaching() const { return bApproaching; }

	/** How close to the player to come, in centimetres, measured on the floor from where it stands */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Approach", meta = (ClampMin = "0.0"))
	float ApproachStopDistance = 120.0f;

	/** Raised each time it comes within ApproachStopDistance of the player */
	UPROPERTY(BlueprintAssignable, Category="Path|Approach")
	FSplineFollowerFinished OnApproachReached;

	/** How far along the path it has travelled, in centimetres */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Path")
	float DistanceAlongPath = 0.0f;

	/** Raised once, on arriving at the end of a path that does not loop */
	UPROPERTY(BlueprintAssignable, Category="Path")
	FSplineFollowerFinished OnPathFinished;

	/**
	 *  Only ever seen in a mirror. Whenever it is shown it is kept out of the played pawn's own view
	 *  (the pawn is made its owner and is not let see it), which leaves reflections alone. It casts no
	 *  shadow and blocks nothing, so it gives itself away in neither.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Apparition")
	bool bOnlyInReflections = false;

	/**
	 *  With bOnlyInReflections, the mirror it is meant to be caught in. While shown it keeps to wherever
	 *  the played pawn, from where they stand, would see it in that glass: behind them and off to one side
	 *  of their own reflection. Left empty it stands on its spot, which reads in the glass from only one
	 *  narrow patch of the room.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Path|Apparition")
	TObjectPtr<AActor> Mirror;

	/**
	 *  With Mirror, above 0: a scene showing it only sets it waiting, out of sight, for the played pawn to
	 *  first look at the glass. Then it is there in the glass for this many seconds and gone for good, so
	 *  it is seen once whenever the player happens to look rather than only if they look at the right line.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path|Apparition", meta = (ClampMin = "0.0"))
	float ShowOnceWhenSeen = 0.0f;

	/**
	 *  Opens a house door it walks into. The group do; a ghost does not, because a door swinging open
	 *  on its own is a scene's to cue, on the line it belongs to.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path")
	bool bOpensDoors = true;

	virtual void SetActorHiddenInGame(bool bNewHidden) override;

	/** Pull away. Clears the finished state, so it can be sent round a path it has already run. */
	UFUNCTION(BlueprintCallable, Category="Path")
	void StartMoving();

	/**
	 *  Hand over the next leg of the walk.
	 *
	 *  A scripted evening is a dozen short walks rather than one long one, and the follower is given
	 *  them one at a time as each scene ends. Progress resets, so the new path is walked from its own
	 *  first point — which is why every leg is drawn starting where the previous one left off.
	 */
	UFUNCTION(BlueprintCallable, Category="Path")
	void SetPath(AActor* NewPath, bool bStartNow = true);

	/** Stop where it stands. StartMoving carries on from the same place. */
	UFUNCTION(BlueprintCallable, Category="Path")
	void StopMoving();

	/** True while it is actually travelling, which excludes the wait before it sets off */
	UFUNCTION(BlueprintPure, Category="Path")
	bool IsMoving() const { return bMoving && TimeUntilStart <= 0.0f; }

	/**
	 *  True once it has walked to the end of the leg it was given and is standing there, with nothing
	 *  more queued. Not while still in a car, waiting to set off, or on the way.
	 */
	UFUNCTION(BlueprintPure, Category="Path")
	bool HasArrived() const { return bFinished && !bMoving && !bSeated && !bClimbingOut && PathQueue.Num() == 0; }

	/** 0 at the start of the path, 1 at the end */
	UFUNCTION(BlueprintPure, Category="Path")
	float GetProgress() const;

	/**
	 *  Jump straight to this far along the path, facing the way it goes there, and carry on from there.
	 *  Any wait before setting off is over. Nothing along the stretch jumped is passed through.
	 */
	UFUNCTION(BlueprintCallable, Category="Path")
	void JumpTo(float Distance);

	/** Drop the actor onto its path where DistanceAlongPath says. Handy for placing it before play. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category="Path")
	void SnapToPath();

	/**
	 *  Sit down in a seat: bolted to it, in Pose, with the arms let ArmsDown of the way down off the
	 *  wheel the pose is holding (0 for the driver). Handing over a path, or setting off, gets up again.
	 */
	UFUNCTION(BlueprintCallable, Category="Path")
	void SitIn(USceneComponent* Seat, UAnimSequenceBase* Pose, float ArmsDown = 0.0f);

	/** True while sitting in a seat */
	UFUNCTION(BlueprintPure, Category="Path")
	bool IsSeated() const { return bSeated; }

	/**
	 *  While seated, hold on with both hands, the grips given in world space; call every frame the
	 *  thing held moves. Getting up lets go.
	 */
	void SetSeatedGrip(const FNpcHandGrip& Left, const FNpcHandGrip& Right, const FHandGripShape& Shape);

	/** Let go of whatever SetSeatedGrip was holding */
	void ReleaseSeatedGrip();

	/**
	 *  Riding in a car: while seated there, setting off or being handed a path asks the car to let this
	 *  one out first, and the walk starts once it is standing outside the door.
	 */
	void SetRiddenCar(ARideCar* Car) { RiddenCar = Car; }

	/** Out of the car: stand here, carry on with the walk asked for while climbing out, if any */
	void FinishClimbingOut(const FTransform& StandAt);

	/** The body mesh the walk drives, and its anim instance; null for a walker on the old single-clip playback */
	USkeletalMeshComponent* GetBodyMesh() const;
	UNpcWalkAnimInstance* GetBodyAnim() const;

	/** Every anim instance the walk drives: the body, and anything worn that animates on its own */
	void GetBodyAnims(TArray<UNpcWalkAnimInstance*>& Out) const;

protected:

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/**
	 *  Something for the rest of the actor to hang off.
	 *
	 *  Without a root of its own the class leaves a blueprint built on it with nothing to attach to,
	 *  and a mesh added there keeps its transform but never joins the actor's bounds — so it is
	 *  there, it is not hidden, and it does not draw.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> Base;

	/** The spline being followed, found on Path at begin play */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Path")
	TObjectPtr<USplineComponent> Spline;

	/** The most it may go this frame, in centimetres a second, below Speed; negative for no limit. Set by subclasses that pace themselves. */
	float PaceCap = -1.0f;

private:

	/** 0 on the flat, 1 on a stair, eased so the pace does not jolt at the first step */
	float StairEase = 0.0f;

	/** Whatever spline Path is carrying, or null */
	USplineComponent* FindSpline() const;

	/** For bOnlyInReflections: hand it to the played pawn as something it owns and cannot see */
	void KeepOutOfPlayersView();

	/**
	 *  For Mirror: move to where the played pawn would see it in the glass. A negative DeltaSeconds puts
	 *  it there at once; a real one drifts it there, so it does not jump about as they shift their feet.
	 *  False when nowhere would read in the glass from where they stand (someone in the way, say).
	 */
	bool KeepInMirror(float DeltaSeconds);

	/** True while the played pawn is looking at Mirror from near enough, with nothing in between */
	bool IsMirrorLookedAt() const;

	/** For ShowOnceWhenSeen: shown by a scene and waiting for that first look */
	bool bWaitingToBeSeen = false;

	/** For ShowOnceWhenSeen: it has had its moment */
	bool bSeenOnce = false;

	/** For ShowOnceWhenSeen: how much longer it stays in the glass */
	float SeenTimeLeft = 0.0f;

	/**
	 *  Put the actor on the path at this distance along it.
	 *
	 *  A negative DeltaSeconds means put it there facing the path outright, for dropping a walker
	 *  onto the start of a leg. A real delta turns it towards the path at TurnRate instead.
	 */
	void PlaceAt(float Distance, float DeltaSeconds = -1.0f);

	/** Hand the walking or standing clip to every mesh the clip's skeleton belongs to */
	void PushAnimation(bool bWalking);

	/** Set how fast the walk clip runs on every mesh it belongs to */
	void SetWalkPlayRate(float Rate);

	/** Take the next leg off the queue, if the walk that just ended left one there */
	void TakeQueuedPath();

	/** Get out of the seat, if in one: unbolt, and stand in the standing clips again */
	void LeaveSeat();

	/** Tell every body mesh whether it is sitting, and in what */
	void ApplySeated();

	bool bSeated = false;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> SeatedPose;

	float SeatedArmsDown = 0.0f;

	/** Move along the path for this frame. Returns the pace walked, in centimetres a second; 0 when standing. */
	float Travel(float DeltaSeconds);

	/**
	 *  Hand the legs of every mesh the walk belongs to over to UNpcWalkAnimInstance, if the clip can
	 *  be measured. Leaves FittedMeshes empty, and the old single-clip playback in charge, if not.
	 */
	void SetUpFittedLegs();

	/** Tell the fitted legs how fast the walker is going this frame */
	void DriveFittedLegs(float Pace);

	/** The clip that travelling plays now: the crawl while crawling, if there is one, else the walk */
	UAnimSequenceBase* GaitClip() const;

	/** Centimetres a second for the gait it is in */
	float GaitSpeed() const { return (bCrawling && CrawlAnimation) ? CrawlSpeed : Speed; }

	/**
	 *  Pace and direction of a travelling clip, read off its root, in the clip's own space.
	 *  False for a clip that carries no travel there.
	 */
	static bool MeasureClip(const UAnimSequenceBase* Clip, float& OutSpeed, FVector& OutAxis);

	/** Hand the fitted legs the clip for the gait it is in now; blend into it if asked */
	void ApplyGait(bool bBlend);

	/** Come towards the player for this frame. Returns the pace walked, in centimetres a second; 0 when standing. */
	float Approach(float DeltaSeconds);

	bool bCrawling = false;
	bool bApproaching = false;

	/** Within reach of the player last frame, so OnApproachReached goes once per arrival */
	bool bApproachArrived = false;

	/** True while approaching and actually covering ground, for the legs of a walker without fitted ones */
	bool bApproachMoving = false;

	/** Meshes whose legs are fitted to the pace rather than just played */
	TArray<TWeakObjectPtr<USkeletalMeshComponent>> FittedMeshes;

	/** Centimetres a second the walk clip covers at its own pace, measured off its root */
	float ClipSpeed = 0.0f;

	/**
	 *  Legs handed over while this one was still being walked.
	 *
	 *  The player can outrun the group, and when they do the scene that was waiting at the next
	 *  room starts early and hands everyone the leg after. Snapping to the start of it would jump
	 *  them across the house, so the legs wait their turn and are walked in order.
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> PathQueue;

	/** What the meshes were last told, so they are only told again when it changes */
	int32 LastAnimState = -1;

	/** Degrees between where it is pointed and where the path goes, from the last placement */
	float FacingError = 0.0f;

	bool bMoving = false;
	bool bFinished = false;
	float TimeUntilStart = 0.0f;

	/** The car being sat in, if any, and whether it is letting this one out right now */
	TWeakObjectPtr<ARideCar> RiddenCar;
	bool bClimbingOut = false;

	/** Set off once out of the car */
	bool bStartAfterClimb = false;

	/** In a car seat that has to let this one out before it can walk anywhere */
	bool AskCarToLetOut();
};
