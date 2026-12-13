// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "BonePose.h"
#include "NpcWalkAnimInstance.generated.h"

class UAnimSequenceBase;

/**
 *  How a hand closes round a bar or a rim, for a seated grip with both hands.
 *
 *  The same numbers serve both hands: the left hand's joints are a mirror of the right's, so the same
 *  turn in each joint's own space closes either hand the same way.
 */
USTRUCT(BlueprintType)
struct FHandGripShape
{
	GENERATED_BODY()

	/** Degrees every finger closes by at the knuckle (X), the middle joint (Y) and the tip (Z), from the reference pose */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grip")
	FVector FingerCurl = FVector(70.0, 75.0, 40.0);

	/** A turn of the thumb's root joint from its reference pose, in its own space */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grip")
	FRotator ThumbTurn = FRotator(-40.0, 15.0, -50.0);

	/** Degrees the thumb's two outer joints bend by, from the reference pose */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grip")
	FVector2D ThumbCurl = FVector2D(25.0, 25.0);

	/**
	 *  Degrees to roll the fist round what it holds. At 0 the back of the wrist faces the way the elbow
	 *  is bending to; turning it brings the knuckles up over the top of the rim or under it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grip")
	float Roll = 0.0f;

	/**
	 *  A nudge, in the right hand's own space and centimetres, to where the middle of the fist is worked
	 *  out to be. The left hand gets the mirror of it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grip")
	FVector CentreOffset = FVector::ZeroVector;

	/**
	 *  Degrees the wrist may stay bent sideways, towards the thumb or the little finger. A fist square to a
	 *  rim the forearm does not meet square leaves the hand hanging off the wrist at an angle; past this,
	 *  the fist turns a little off the rim's line, about its own middle, to ease it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grip", meta = (ClampMin = "0.0"))
	float WristBendAllowed = 10.0f;

	/** The most the fist turns off the line of what it holds to ease the wrist, in degrees. 0 keeps it square. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grip", meta = (ClampMin = "0.0", ClampMax = "45.0"))
	float MaxSkew = 15.0f;
};

/** Where one hand holds on, in whatever space it is handed over in */
struct FNpcHandGrip
{
	/** A point on the middle line of what is held: the middle of the fist goes here */
	FVector Point = FVector::ZeroVector;

	/** Which way that line runs here. The fist turns so its knuckles run from the index finger to the little finger this way. */
	FVector Along = FVector::DownVector;

	/** A point the elbow bends towards */
	FVector Elbow = FVector::ZeroVector;
};

/**
 *  Fitting the one seated pose to the seat it is in, in component space, as the car hands it over each frame.
 *
 *  The seated clip puts the hips wherever its own car had them, which in ours is well down inside the
 *  cushion, and each body's proportions move them up or down again. So the whole body is slid to put the
 *  pelvis where the seat wants it, the back is leant onto the backrest, and the feet are bent back down
 *  onto the floor.
 */
struct FNpcSeatFit
{
	/** Where the pelvis bone goes */
	FVector Hip = FVector::ZeroVector;

	/** The car's forward and up */
	FVector Forward = FVector::YAxisVector;
	FVector Up = FVector::ZAxisVector;

	/** Degrees to lean the upper body back from the clip's, about the bottom of the spine. The neck turns the head back, so it still looks where it did. */
	float Recline = 0.0f;

	/** How high the floor is, along Up from the component's origin */
	float Floor = 0.0f;

	/** How far forward of the hips the ankles may go, along Forward; 0 for no limit */
	float FeetReach = 0.0f;
};

/**
 *  One moment of climbing into or out of a car, as whoever runs it hands it over each frame.
 *
 *  The clip is someone getting in on the left of a car. A right-hand door plays it mirrored. Root is
 *  laid over the clip's own root, moving and turning the whole body in component space: that is what
 *  puts the clip's end on the seat and its start on the ground outside the door.
 */
struct FCarClipState
{
	const UAnimSequenceBase* Clip = nullptr;

	/** Seconds into the clip */
	float Time = 0.0f;

	/** Play it as a getting-in on the right */
	bool bMirror = false;

	FTransform Root = FTransform::Identity;

	/** How far to blend towards the seated pose: 1 at the seat end of the clip */
	float SeatWeight = 0.0f;
};

/**
 *  The anim-thread half of UNpcWalkAnimInstance.
 *
 *  Settings are copied across from the instance once a frame, so the walker can keep changing them
 *  from the game thread while the pose is built somewhere else.
 */
struct FNpcWalkAnimInstanceProxy : public FAnimInstanceProxy
{
	FNpcWalkAnimInstanceProxy() = default;
	explicit FNpcWalkAnimInstanceProxy(UAnimInstance* InAnimInstance) : FAnimInstanceProxy(InAnimInstance) {}

protected:

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:

	/** Push each foot further from its hip along the line of travel, then bend the legs to put them there */
	void WarpStride(FPoseContext& Output, float Scale);

	/** Close the right fingers round what is held, then bend the arm to put the hand where it was asked to be */
	void HoldRightHand(FPoseContext& Output) const;

	/** The seated pose, with the arms let part of the way down to where the standing clip has them */
	void BuildSeated(FPoseContext& Output);

	/** Close both hands into fists and bend both arms to put each fist round its grip */
	void GripBothHands(FPoseContext& Output) const;

	/** Slide the seated pose onto the seat, lean it back onto the backrest and put its feet on the floor */
	void FitSeat(FPoseContext& Output) const;

	/** The getting-in clip at its moment, mirrored if asked, moved by its root, and blended towards the seat */
	void BuildCarClip(FPoseContext& Output);

	/** Swap left and right across the plane facing Y, the way the clip's car faces */
	void MirrorAcrossY(FCompactPose& Pose);

	/** Blend from the pose kept when the last switch of what drives the body came, so the switch does not jump */
	void BlendCarried(FPoseContext& Output);

	// Copied from the instance
	FCarClipState Car;
	int32 CarryRequest = 0;
	FTransform CarryRootFix = FTransform::Identity;
	float CarryTime = 0.3f;
	const UAnimSequenceBase* Walk = nullptr;
	const UAnimSequenceBase* Stand = nullptr;
	const UAnimSequenceBase* Seated = nullptr;
	bool bSeated = false;
	float SeatedArmsDown = 0.0f;
	float StandPoseTime = 0.0f;
	bool bWalking = false;
	float PlayRate = 1.0f;
	float StrideScale = 1.0f;
	float BlendTime = 0.25f;
	FVector StrideAxis = FVector::YAxisVector;
	float MaxPelvisDrop = 15.0f;
	float PelvisDropRise = 30.0f;
	float PelvisDropFall = 1.5f;
	float CrouchDrop = 0.0f;
	bool bHoldRightHand = false;
	FTransform RightHandTarget = FTransform::Identity;
	FVector RightElbowHint = FVector::ZeroVector;
	FVector RightFingerCurl = FVector::ZeroVector;
	FRotator RightThumbTurn = FRotator::ZeroRotator;
	FVector2D RightThumbCurl = FVector2D::ZeroVector;
	bool bGripBothHands = false;
	FNpcHandGrip LeftGrip;
	FNpcHandGrip RightGrip;
	FHandGripShape GripShape;
	bool bFitSeat = false;
	FNpcSeatFit SeatFit;

	// Kept from frame to frame
	float WalkTime = 0.0f;
	float StandTime = 0.0f;
	float WalkWeight = 0.0f;
	bool bWasWalking = false;
	bool bStandSeeded = false;

	/** How far the hips are being held down, in centimetres. Moves slowly, so it does not follow the stride. */
	double HeldPelvisDrop = 0.0;

	/** Seconds the anim thread has moved on since the pose was last built */
	float UnbuiltSeconds = 0.0f;

	/**
	 *  The last pose built, and the one being blended away from after a switch, with how much of it is
	 *  left. Kept on the heap: a pose built during evaluation lives on the evaluating thread's scratch
	 *  stack, which is handed to something else the moment the evaluation ends.
	 */
	FCompactHeapPose LastPose;
	FCompactHeapPose CarriedPose;
	float CarriedWeight = 0.0f;
	int32 SeenCarryRequest = 0;

	/** Left and right partners of each bone, and the reference rotations the mirror is worked out against */
	TArray<FCompactPoseBoneIndex> MirrorBones;
	TCustomBoneIndexArray<FQuat, FCompactPoseBoneIndex> MirrorRefRotations;
	int32 MirrorBoneCount = -1;
};

/**
 *  Legs for something that is carried along a path rather than walking itself there.
 *
 *  The path decides how fast the walker goes. Matching the feet to that speed by play rate alone makes
 *  anything quicker than the clip's own pace whir its legs, the way a film run fast does. A person who
 *  speeds up mostly takes longer steps, so this does both: it lengthens the stride as well as quickening
 *  it, and bends the legs with two-bone IK so the stretched feet still land on the ground. The hips come
 *  down a little when a long stride needs more reach, as they do on anyone striding out.
 *
 *  It also blends between walking and standing, so starting and stopping no longer snap between poses.
 *
 *  Driven by ASplineFollower for the NPCs, and by the player character for its own body, which also
 *  uses the right-hand hold to carry the analyzer. Whoever drives it sets the fields below every frame.
 *  Not for use as a blueprint parent.
 */
UCLASS(Transient, NotBlueprintable)
class HORROR_GAME_API UNpcWalkAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:

	/** In-place walk loop: its travel kept on the root, with the root locked */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> WalkAnimation;

	/** Looping clip to stand in. Without one, the walk is held at StandPoseTime instead. */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> StandAnimation;

	/** Seconds into the walk to hold when there is nothing to stand in */
	float StandPoseTime = 0.0f;

	bool bWalking = false;

	/** How fast the walk clip runs */
	float PlayRate = 1.0f;

	/** How long a step is, as a multiple of the clip's own. 1 leaves the legs alone. */
	float StrideScale = 1.0f;

	/** Seconds to blend between walking and standing */
	float BlendTime = 0.25f;

	/** The way the clip walks, in component space */
	FVector StrideAxis = FVector::YAxisVector;

	/** The furthest the hips may come down to let a long stride reach the ground, in centimetres */
	float MaxPelvisDrop = 15.0f;

	/**
	 *  How fast the hips may come down, and go back up, in centimetres a second.
	 *
	 *  A long stride needs the hips lower only while the feet are furthest apart. Lowering them just then
	 *  and raising them again in between bobbed the walkers up and down twice a stride, on top of the bob
	 *  the walk already has. So the hips go down quickly to what the widest step needs and come back up
	 *  slowly enough to still be there for the next one: they settle at one height for the pace.
	 */
	float PelvisDropRise = 30.0f;
	float PelvisDropFall = 1.5f;

	/**
	 *  Ducked down: the hips lowered this many centimetres on top of anything the stride asks for, with
	 *  the feet left where they were and the knees bent forward under them. The player's body sets it to
	 *  how far the eye has dropped, so the head stays where the view is.
	 */
	float CrouchDrop = 0.0f;

	/**
	 *  Hold something in the right hand: bend the right arm so the hand lands on RightHandTarget,
	 *  whatever the walk or the stand is doing with it. This is how the player carries the analyzer.
	 */
	bool bHoldRightHand = false;

	/** Where the right hand goes, as the hand_r bone's transform in component space */
	FTransform RightHandTarget = FTransform::Identity;

	/** A point in component space the right elbow bends towards */
	FVector RightElbowHint = FVector::ZeroVector;

	/**
	 *  Degrees the right fingers close by at each joint, from the reference pose: X the knuckle, Y the
	 *  middle joint, Z the tip. While holding, the hand's bones start from the reference pose rather
	 *  than the clip, so the grip keeps its shape whatever the body is doing.
	 */
	FVector RightFingerCurl = FVector::ZeroVector;

	/** A turn of the right thumb's root joint from its reference pose, in its own space */
	FRotator RightThumbTurn = FRotator::ZeroRotator;

	/** Degrees the right thumb's two outer joints bend by, from the reference pose */
	FVector2D RightThumbCurl = FVector2D::ZeroVector;

	/**
	 *  Sitting in a seat: SeatedAnimation replaces walking and standing outright. The right-hand hold
	 *  still goes on top, so the player can work the analyzer from a car seat.
	 */
	bool bSeated = false;

	/** The pose to sit in. A driving pose: hips and knees bent for a car seat, hands up on a wheel. */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> SeatedAnimation;

	/**
	 *  How far to let the arms down from the seated clip towards where the standing clip has them.
	 *
	 *  There is one seated pose and it is a driver's, so everyone else would sit holding a wheel that
	 *  is not there. Turning each arm joint part of the way to how it hangs when standing brings the
	 *  hands down off the wheel and into the lap. 0 keeps the clip's arms, for whoever is driving.
	 */
	float SeatedArmsDown = 0.0f;

	/**
	 *  While seated, hold on with both hands: whoever is driving, on the wheel.
	 *
	 *  The seated clip's own hands are no use for this. It was made for another car's wheel, and the
	 *  retarget onto this skeleton bent the left palm over on itself. So the hands are built here
	 *  instead: closed into fists from the reference pose by GripShape, turned so the rim runs through
	 *  them, and the arms bent with two-bone IK to put them there.
	 */
	bool bGripBothHands = false;

	/** Where each hand holds on, in component space */
	FNpcHandGrip LeftGrip;
	FNpcHandGrip RightGrip;

	FHandGripShape GripShape;

	/**
	 *  Fit the seated pose to the seat it is in (see FNpcSeatFit). Set by the car every frame while
	 *  someone is in one of its seats, getting in and getting out included.
	 */
	bool bFitSeat = false;
	FNpcSeatFit SeatFit;

	/**
	 *  Climbing into or out of a car: while CarClip is set it drives the whole body, ahead of sitting,
	 *  walking or standing. The hand hold still goes on top.
	 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> CarClip;

	float CarClipTime = 0.0f;
	bool bCarClipMirror = false;
	FTransform CarClipRoot = FTransform::Identity;
	float CarSeatWeight = 0.0f;

	/**
	 *  Ask for the next pose to start from the one being shown now and blend away from it over
	 *  CarryTime, for a switch that would otherwise jump: into the car clip, out of it, or the mesh being
	 *  carried off somewhere else. RootFix takes the kept pose's root from where the mesh was to where it
	 *  is now, so the kept pose stays put in the world while the mesh moves under it.
	 */
	void CarryPose(const FTransform& RootFix = FTransform::Identity, float Seconds = 0.3f)
	{
		CarryRootFix = RootFix;
		CarryTime = Seconds;
		++CarryRequest;
	}

	FTransform CarryRootFix = FTransform::Identity;
	float CarryTime = 0.3f;
	int32 CarryRequest = 0;

protected:

	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
