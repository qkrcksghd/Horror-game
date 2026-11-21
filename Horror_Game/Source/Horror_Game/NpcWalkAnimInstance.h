// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "NpcWalkAnimInstance.generated.h"

class UAnimSequenceBase;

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
	void WarpStride(FPoseContext& Output, float Scale) const;

	/** Close the right fingers round what is held, then bend the arm to put the hand where it was asked to be */
	void HoldRightHand(FPoseContext& Output) const;

	// Copied from the instance
	const UAnimSequenceBase* Walk = nullptr;
	const UAnimSequenceBase* Stand = nullptr;
	float StandPoseTime = 0.0f;
	bool bWalking = false;
	float PlayRate = 1.0f;
	float StrideScale = 1.0f;
	float BlendTime = 0.25f;
	FVector StrideAxis = FVector::YAxisVector;
	float MaxPelvisDrop = 15.0f;
	bool bHoldRightHand = false;
	FTransform RightHandTarget = FTransform::Identity;
	FVector RightElbowHint = FVector::ZeroVector;
	FVector RightFingerCurl = FVector::ZeroVector;
	FRotator RightThumbTurn = FRotator::ZeroRotator;
	FVector2D RightThumbCurl = FVector2D::ZeroVector;

	// Kept from frame to frame
	float WalkTime = 0.0f;
	float StandTime = 0.0f;
	float WalkWeight = 0.0f;
	bool bWasWalking = false;
	bool bStandSeeded = false;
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

protected:

	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
