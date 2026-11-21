// Copyright Epic Games, Inc. All Rights Reserved.

#include "NpcWalkAnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "TwoBoneIK.h"

FAnimInstanceProxy* UNpcWalkAnimInstance::CreateAnimInstanceProxy()
{
	return new FNpcWalkAnimInstanceProxy(this);
}

void FNpcWalkAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	const UNpcWalkAnimInstance* Instance = CastChecked<UNpcWalkAnimInstance>(InAnimInstance);
	Walk = Instance->WalkAnimation;
	Stand = Instance->StandAnimation;
	StandPoseTime = Instance->StandPoseTime;
	bWalking = Instance->bWalking;
	PlayRate = Instance->PlayRate;
	StrideScale = Instance->StrideScale;
	BlendTime = Instance->BlendTime;
	StrideAxis = Instance->StrideAxis;
	MaxPelvisDrop = Instance->MaxPelvisDrop;
	bHoldRightHand = Instance->bHoldRightHand;
	RightHandTarget = Instance->RightHandTarget;
	RightElbowHint = Instance->RightElbowHint;
	RightFingerCurl = Instance->RightFingerCurl;
	RightThumbTurn = Instance->RightThumbTurn;
	RightThumbCurl = Instance->RightThumbCurl;

	// A group all standing in the same clip from the same moment breathes and shifts its weight in
	// unison, which reads as a drill rather than people. Start each one somewhere different in it.
	if (Stand && !bStandSeeded && Stand->GetPlayLength() > 0.0f)
	{
		StandTime = FMath::FRand() * Stand->GetPlayLength();
		bStandSeeded = true;
	}
}

void FNpcWalkAnimInstanceProxy::Update(float DeltaSeconds)
{
	if (!Walk)
	{
		return;
	}

	// Setting off from a standstill: step out of the pose being held rather than from the top of the
	// clip, which is a different moment of the stride and would blend through a shuffle on the way
	if (bWalking && !bWasWalking && WalkWeight <= ZERO_ANIMWEIGHT_THRESH)
	{
		WalkTime = Stand ? 0.0f : StandPoseTime;
	}
	bWasWalking = bWalking;

	const float Target = bWalking ? 1.0f : 0.0f;
	WalkWeight = BlendTime > 0.0f ? FMath::FInterpConstantTo(WalkWeight, Target, DeltaSeconds, 1.0f / BlendTime) : Target;

	// The legs keep going while the walk is being blended out, so stopping is a last slowing step and
	// not a freeze in mid-stride
	const float Length = Walk->GetPlayLength();
	if (Length > 0.0f && WalkWeight > ZERO_ANIMWEIGHT_THRESH)
	{
		WalkTime = FMath::Fmod(WalkTime + DeltaSeconds * PlayRate, Length);
		if (WalkTime < 0.0f)
		{
			WalkTime += Length;
		}
	}

	if (Stand && Stand->GetPlayLength() > 0.0f)
	{
		StandTime = FMath::Fmod(StandTime + DeltaSeconds, Stand->GetPlayLength());
	}
}

bool FNpcWalkAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	if (!Walk)
	{
		Output.ResetToRefPose();
		return true;
	}

	// Nothing to stand in: hold one frame of the walk, as the follower always has
	const UAnimSequenceBase* StandClip = Stand ? Stand : Walk;
	const float StandAt = Stand ? StandTime : StandPoseTime;

	// Root motion is never extracted: the path moves the actor. The walk clips lock their root, so
	// the pose comes out in place.
	const FAnimExtractContext WalkContext(static_cast<double>(WalkTime), false, FDeltaTimeRecord(), true);
	const FAnimExtractContext StandContext(static_cast<double>(StandAt), false, FDeltaTimeRecord(), Stand != nullptr);

	if (WalkWeight >= 1.0f - ZERO_ANIMWEIGHT_THRESH)
	{
		FAnimationPoseData Pose(Output);
		Walk->GetAnimationPose(Pose, WalkContext);
	}
	else if (WalkWeight <= ZERO_ANIMWEIGHT_THRESH)
	{
		FAnimationPoseData Pose(Output);
		StandClip->GetAnimationPose(Pose, StandContext);
	}
	else
	{
		FPoseContext WalkPose(Output);
		FPoseContext StandPose(Output);
		FAnimationPoseData WalkData(WalkPose);
		FAnimationPoseData StandData(StandPose);
		Walk->GetAnimationPose(WalkData, WalkContext);
		StandClip->GetAnimationPose(StandData, StandContext);

		FAnimationPoseData Blended(Output);
		FAnimationRuntime::BlendTwoPosesTogether(WalkData, StandData, WalkWeight, Blended);
	}

	// Only the walking share of the pose has a stride to lengthen
	const float Scale = 1.0f + (StrideScale - 1.0f) * WalkWeight;
	if (!FMath::IsNearlyEqual(Scale, 1.0f, 0.005f))
	{
		WarpStride(Output, Scale);
	}

	// Last, so the hand goes where it was asked whatever the walk did to the arm on the way
	if (bHoldRightHand)
	{
		HoldRightHand(Output);
	}

	return true;
}

namespace
{
	/** A bone in the pose being built, or an invalid index if this LOD has dropped it */
	FCompactPoseBoneIndex FindPoseBone(const FBoneContainer& Bones, const TCHAR* Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	}
}

void FNpcWalkAnimInstanceProxy::HoldRightHand(FPoseContext& Output) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();

	const FCompactPoseBoneIndex Upper = FindPoseBone(Bones, TEXT("upperarm_r"));
	const FCompactPoseBoneIndex Lower = FindPoseBone(Bones, TEXT("lowerarm_r"));
	const FCompactPoseBoneIndex Hand = FindPoseBone(Bones, TEXT("hand_r"));
	if (!Upper.IsValid() || !Lower.IsValid() || !Hand.IsValid())
	{
		return;
	}

	// Shape the hand first, in each joint's own space, so the arm below carries it along with the wrist.
	// These fingers close about their local -Z, the thumb's outer joints about their local -Y.
	//
	// Each joint starts from the skeleton's reference pose, not from what the walk or the stand clip is
	// doing with it. A hand closed round something keeps its shape; left to the clips, an idle fidget
	// curls the fingers a little further now and then and their tips go through the back of the case.
	auto Bend = [&Output, &Bones](const TCHAR* Name, const FQuat& Turn)
	{
		const FCompactPoseBoneIndex Joint = FindPoseBone(Bones, Name);
		if (Joint.IsValid())
		{
			Output.Pose[Joint].SetRotation(Output.Pose.GetRefPose(Joint).GetRotation() * Turn);
		}
	};

	// The palm the same way: its bones cup and flatten with the clips, which moves the edge of the case
	// in and out of the palm
	static const TCHAR* const Metacarpals[] = {
		TEXT("index_metacarpal_r"), TEXT("middle_metacarpal_r"), TEXT("ring_metacarpal_r"), TEXT("pinky_metacarpal_r")
	};
	for (const TCHAR* Metacarpal : Metacarpals)
	{
		Bend(Metacarpal, FQuat::Identity);
	}

	// Every joint is set even when its bend is zero, so none of them is left to the clips
	{
		static const TCHAR* const Fingers[4][3] = {
			{ TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r") },
			{ TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r") },
			{ TEXT("ring_01_r"), TEXT("ring_02_r"), TEXT("ring_03_r") },
			{ TEXT("pinky_01_r"), TEXT("pinky_02_r"), TEXT("pinky_03_r") },
		};
		const FVector Closing(0.0, 0.0, -1.0);
		const FQuat Joints[3] = {
			FQuat(Closing, FMath::DegreesToRadians(RightFingerCurl.X)),
			FQuat(Closing, FMath::DegreesToRadians(RightFingerCurl.Y)),
			FQuat(Closing, FMath::DegreesToRadians(RightFingerCurl.Z)),
		};

		for (const auto& Finger : Fingers)
		{
			for (int32 Joint = 0; Joint < 3; ++Joint)
			{
				Bend(Finger[Joint], Joints[Joint]);
			}
		}
	}

	Bend(TEXT("thumb_01_r"), RightThumbTurn.Quaternion());
	{
		const FVector Closing(0.0, -1.0, 0.0);
		Bend(TEXT("thumb_02_r"), FQuat(Closing, FMath::DegreesToRadians(RightThumbCurl.X)));
		Bend(TEXT("thumb_03_r"), FQuat(Closing, FMath::DegreesToRadians(RightThumbCurl.Y)));
	}

	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);

	FTransform UpperTransform = Pose.GetComponentSpaceTransform(Upper);
	FTransform LowerTransform = Pose.GetComponentSpaceTransform(Lower);
	FTransform HandTransform = Pose.GetComponentSpaceTransform(Hand);

	AnimationCore::SolveTwoBoneIK(UpperTransform, LowerTransform, HandTransform, RightElbowHint, RightHandTarget.GetLocation(), false, 1.0, 1.0);

	// The arm decides where the hand is; what it is holding decides which way it faces
	HandTransform.SetRotation(RightHandTarget.GetRotation());

	TArray<FBoneTransform, TInlineAllocator<3>> Arm;
	Arm.Emplace(Upper, UpperTransform);
	Arm.Emplace(Lower, LowerTransform);
	Arm.Emplace(Hand, HandTransform);
	Pose.SafeSetCSBoneTransforms(Arm);

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPosesSafe(Pose, Output.Pose);
}

void FNpcWalkAnimInstanceProxy::WarpStride(FPoseContext& Output, float Scale) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();

	auto Find = [&Bones](const TCHAR* Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};

	struct FLeg
	{
		FCompactPoseBoneIndex Thigh;
		FCompactPoseBoneIndex Calf;
		FCompactPoseBoneIndex Foot;
		FVector Target;
	};

	const FCompactPoseBoneIndex Pelvis = Find(TEXT("pelvis"));
	FLeg Legs[2] = {
		{ Find(TEXT("thigh_l")), Find(TEXT("calf_l")), Find(TEXT("foot_l")), FVector::ZeroVector },
		{ Find(TEXT("thigh_r")), Find(TEXT("calf_r")), Find(TEXT("foot_r")), FVector::ZeroVector },
	};

	// A mesh at a LOD that has dropped any of these has no legs to bend; leave it as it is
	if (!Pelvis.IsValid())
	{
		return;
	}
	for (const FLeg& Leg : Legs)
	{
		if (!Leg.Thigh.IsValid() || !Leg.Calf.IsValid() || !Leg.Foot.IsValid())
		{
			return;
		}
	}

	const FVector Up = FVector::ZAxisVector;
	const FVector Axis = FVector(StrideAxis.X, StrideAxis.Y, 0.0).GetSafeNormal();
	if (Axis.IsNearlyZero())
	{
		return;
	}

	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);

	// Where each foot goes on the longer stride: further from its hip along the line of travel, at the
	// same height, so a planted foot stays on the floor and a swinging one keeps its arc
	double Drop = 0.0;
	for (FLeg& Leg : Legs)
	{
		const FVector Hip = Pose.GetComponentSpaceTransform(Leg.Thigh).GetLocation();
		const FVector Knee = Pose.GetComponentSpaceTransform(Leg.Calf).GetLocation();
		const FVector Foot = Pose.GetComponentSpaceTransform(Leg.Foot).GetLocation();

		Leg.Target = Foot + Axis * (FVector::DotProduct(Foot - Hip, Axis) * (Scale - 1.0));

		// A foot pushed further out needs more leg than there is. Rather than let the knee lock and the foot
		// fall short of the floor, bring the hips down until it reaches — stopping just short of a straight
		// leg, where two-bone IK starts to snap
		const double Reach = ((Knee - Hip).Size() + (Foot - Knee).Size()) * 0.995;
		const FVector ToTarget = Leg.Target - Hip;
		const double Below = -FVector::DotProduct(ToTarget, Up);
		const double Across = (ToTarget + Up * Below).Size();
		const double Needed = Across < Reach ? Below - FMath::Sqrt(Reach * Reach - Across * Across) : MaxPelvisDrop;
		Drop = FMath::Max(Drop, Needed);
	}
	Drop = FMath::Clamp(Drop, 0.0, static_cast<double>(MaxPelvisDrop));

	if (Drop > UE_KINDA_SMALL_NUMBER)
	{
		FTransform Hips = Pose.GetComponentSpaceTransform(Pelvis);
		Hips.AddToTranslation(-Up * Drop);

		TArray<FBoneTransform, TInlineAllocator<1>> Lowered;
		Lowered.Emplace(Pelvis, Hips);
		Pose.SafeSetCSBoneTransforms(Lowered);
	}

	for (const FLeg& Leg : Legs)
	{
		FTransform ThighTransform = Pose.GetComponentSpaceTransform(Leg.Thigh);
		FTransform CalfTransform = Pose.GetComponentSpaceTransform(Leg.Calf);
		FTransform FootTransform = Pose.GetComponentSpaceTransform(Leg.Foot);

		// Keep the knee bending the way it already does, by aiming it further out along its present bend.
		// A leg that is dead straight has no bend to read, so point the knee the way the walk goes.
		FVector Bend = CalfTransform.GetLocation() - (ThighTransform.GetLocation() + FootTransform.GetLocation()) * 0.5;
		if (Bend.SizeSquared() < 1.0)
		{
			Bend = Axis;
		}
		const FVector KneeTarget = CalfTransform.GetLocation() + Bend.GetSafeNormal() * 50.0;

		// The foot keeps its own rotation; only where it is changes
		AnimationCore::SolveTwoBoneIK(ThighTransform, CalfTransform, FootTransform, KneeTarget, Leg.Target, false, 1.0, 1.0);

		TArray<FBoneTransform, TInlineAllocator<3>> Bent;
		Bent.Emplace(Leg.Thigh, ThighTransform);
		Bent.Emplace(Leg.Calf, CalfTransform);
		Bent.Emplace(Leg.Foot, FootTransform);
		Pose.SafeSetCSBoneTransforms(Bent);
	}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPosesSafe(Pose, Output.Pose);
}
