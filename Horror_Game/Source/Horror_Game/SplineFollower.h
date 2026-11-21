// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SplineFollower.generated.h"

class USplineComponent;
class USkeletalMeshComponent;
class ADialogueSequence;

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
	 *  behind with somewhere else to be. Rather than jump them there, they hurry.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Path", meta = (ClampMin = "1.0"))
	float CatchUpSpeed = 2.5f;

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

	/** How far along the path it has travelled, in centimetres */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Path")
	float DistanceAlongPath = 0.0f;

	/** Raised once, on arriving at the end of a path that does not loop */
	UPROPERTY(BlueprintAssignable, Category="Path")
	FSplineFollowerFinished OnPathFinished;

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

	/** 0 at the start of the path, 1 at the end */
	UFUNCTION(BlueprintPure, Category="Path")
	float GetProgress() const;

	/** Drop the actor onto its path where DistanceAlongPath says. Handy for placing it before play. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category="Path")
	void SnapToPath();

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

private:

	/** Whatever spline Path is carrying, or null */
	USplineComponent* FindSpline() const;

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

	/** Move along the path for this frame. Returns the pace walked, in centimetres a second; 0 when standing. */
	float Travel(float DeltaSeconds);

	/**
	 *  Hand the legs of every mesh the walk belongs to over to UNpcWalkAnimInstance, if the clip can
	 *  be measured. Leaves FittedMeshes empty, and the old single-clip playback in charge, if not.
	 */
	void SetUpFittedLegs();

	/** Tell the fitted legs how fast the walker is going this frame */
	void DriveFittedLegs(float Pace);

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
};
