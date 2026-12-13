// Copyright Epic Games, Inc. All Rights Reserved.

#include "NpcWalkAnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Misc/ScopeExit.h"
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
	PelvisDropRise = Instance->PelvisDropRise;
	PelvisDropFall = Instance->PelvisDropFall;
	CrouchDrop = Instance->CrouchDrop;
	bHoldRightHand = Instance->bHoldRightHand;
	RightHandTarget = Instance->RightHandTarget;
	RightElbowHint = Instance->RightElbowHint;
	RightFingerCurl = Instance->RightFingerCurl;
	RightThumbTurn = Instance->RightThumbTurn;
	RightThumbCurl = Instance->RightThumbCurl;
	Seated = Instance->SeatedAnimation;
	bSeated = Instance->bSeated;
	SeatedArmsDown = Instance->SeatedArmsDown;
	bGripBothHands = Instance->bGripBothHands;
	LeftGrip = Instance->LeftGrip;
	RightGrip = Instance->RightGrip;
	GripShape = Instance->GripShape;
	bFitSeat = Instance->bFitSeat;
	SeatFit = Instance->SeatFit;

	Car.Clip = Instance->CarClip;
	Car.Time = Instance->CarClipTime;
	Car.bMirror = Instance->bCarClipMirror;
	Car.Root = Instance->CarClipRoot;
	Car.SeatWeight = Instance->CarSeatWeight;
	CarryRequest = Instance->CarryRequest;
	CarryRootFix = Instance->CarryRootFix;
	CarryTime = Instance->CarryTime;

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
	// A switch asked for: keep what is being shown now and fade it out over the asked time
	if (CarryRequest != SeenCarryRequest)
	{
		SeenCarryRequest = CarryRequest;
		if (LastPose.GetNumBones() > 0)
		{
			CarriedPose = LastPose;
			CarriedPose[FCompactPoseBoneIndex(0)] = CarriedPose[FCompactPoseBoneIndex(0)] * CarryRootFix;
			CarriedWeight = 1.0f;
		}
	}
	else if (CarriedWeight > 0.0f)
	{
		CarriedWeight = CarryTime > 0.0f ? FMath::Max(0.0f, CarriedWeight - DeltaSeconds / CarryTime) : 0.0f;
	}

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

	// The hips are let down over time, so the pose needs to know how much time it is being built for
	UnbuiltSeconds += DeltaSeconds;
	if (WalkWeight <= ZERO_ANIMWEIGHT_THRESH)
	{
		HeldPelvisDrop = 0.0;
	}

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
	// Climbing in or out of a car drives everything, the seat included
	if (Car.Clip)
	{
		BuildCarClip(Output);
		BlendCarried(Output);
		if (bHoldRightHand)
		{
			HoldRightHand(Output);
		}
		LastPose.CopyBonesFrom(Output.Pose);
		return true;
	}

	// In a seat nothing walks: the seated pose, and the hand on whatever it is holding
	if (bSeated && Seated)
	{
		BuildSeated(Output);
		BlendCarried(Output);
		if (bGripBothHands)
		{
			GripBothHands(Output);
		}
		if (bHoldRightHand)
		{
			HoldRightHand(Output);
		}
		LastPose.CopyBonesFrom(Output.Pose);
		return true;
	}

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

	// Only the walking share of the pose has a stride to lengthen. Hips still being let back up need the
	// legs bent under them too, or they would jump up the moment the stride came back to its own length.
	const float Scale = 1.0f + (StrideScale - 1.0f) * WalkWeight;
	if (!FMath::IsNearlyEqual(Scale, 1.0f, 0.005f) || HeldPelvisDrop > UE_KINDA_SMALL_NUMBER || CrouchDrop > 0.05f)
	{
		WarpStride(Output, Scale);
	}
	UnbuiltSeconds = 0.0f;

	BlendCarried(Output);

	// Last, so the hand goes where it was asked whatever the walk did to the arm on the way
	if (bHoldRightHand)
	{
		HoldRightHand(Output);
	}

	LastPose.CopyBonesFrom(Output.Pose);
	return true;
}

void FNpcWalkAnimInstanceProxy::BlendCarried(FPoseContext& Output)
{
	if (CarriedWeight <= ZERO_ANIMWEIGHT_THRESH || CarriedPose.GetNumBones() != Output.Pose.GetNumBones())
	{
		return;
	}

	// Eased, so the old pose lets go gently at both ends rather than at a constant rate
	const float Keep = FMath::SmoothStep(0.0f, 1.0f, CarriedWeight);
	for (const FCompactPoseBoneIndex Index : Output.Pose.ForEachBoneIndex())
	{
		FTransform& Bone = Output.Pose[Index];
		const FTransform& Old = CarriedPose[Index];
		Bone.SetTranslation(FMath::Lerp(Bone.GetTranslation(), Old.GetTranslation(), Keep));
		Bone.SetRotation(FQuat::Slerp(Bone.GetRotation(), Old.GetRotation(), Keep).GetNormalized());
	}
}

void FNpcWalkAnimInstanceProxy::MirrorAcrossY(FCompactPose& Pose)
{
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	const int32 Count = Bones.GetCompactPoseNumBones();

	// Partners by name: a bone ending _l goes with the same name ending _r. Rebuilt whenever the pose's
	// bone set changes, as it does with the mesh's level of detail.
	if (MirrorBoneCount != Count)
	{
		MirrorBoneCount = Count;
		MirrorBones.Reset(Count);
		MirrorRefRotations.SetNumUninitialized(Count);
		const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
		for (int32 Raw = 0; Raw < Count; ++Raw)
		{
			const FCompactPoseBoneIndex Index(Raw);
			MirrorBones.Add(Index);

			const int32 MeshIndex = Bones.MakeMeshPoseIndex(Index).GetInt();
			const FString Name = Ref.GetBoneName(MeshIndex).ToString();
			FString Partner;
			if (Name.EndsWith(TEXT("_l")))
			{
				Partner = Name.LeftChop(2) + TEXT("_r");
			}
			else if (Name.EndsWith(TEXT("_r")))
			{
				Partner = Name.LeftChop(2) + TEXT("_l");
			}
			if (!Partner.IsEmpty())
			{
				const int32 PartnerMesh = Bones.GetPoseBoneIndexForBoneName(FName(*Partner));
				if (PartnerMesh != INDEX_NONE)
				{
					const FCompactPoseBoneIndex PartnerIndex = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PartnerMesh));
					if (PartnerIndex.IsValid())
					{
						MirrorBones[Raw] = PartnerIndex;
					}
				}
			}

			const FQuat Local = Bones.GetRefPoseTransform(Index).GetRotation();
			const FCompactPoseBoneIndex Parent = Raw > 0 ? Bones.GetParentBoneIndex(Index) : FCompactPoseBoneIndex(INDEX_NONE);
			MirrorRefRotations[Index] = Parent.IsValid() ? MirrorRefRotations[Parent] * Local : Local;
		}
	}

	FAnimationRuntime::MirrorPose(Pose, EAxis::Y, MirrorBones, MirrorRefRotations);
}

void FNpcWalkAnimInstanceProxy::BuildCarClip(FPoseContext& Output)
{
	// The clip's root is not taken out as motion: its moves stay in the pose, laid over by Car.Root
	{
		FAnimationPoseData Pose(Output);
		Car.Clip->GetAnimationPose(Pose, FAnimExtractContext(static_cast<double>(Car.Time), false, FDeltaTimeRecord(), false));
	}
	if (Car.bMirror)
	{
		MirrorAcrossY(Output.Pose);
	}
	const FCompactPoseBoneIndex Root(0);
	Output.Pose[Root] = Output.Pose[Root] * Car.Root;

	const float Seat = FMath::Clamp(Car.SeatWeight, 0.0f, 1.0f);
	if (Seat <= ZERO_ANIMWEIGHT_THRESH || !Seated)
	{
		return;
	}

	FPoseContext SeatPose(Output);
	BuildSeated(SeatPose);
	if (Seat >= 1.0f - ZERO_ANIMWEIGHT_THRESH)
	{
		Output.Pose.CopyBonesFrom(SeatPose.Pose);
		return;
	}
	FAnimationPoseData ClipData(Output);
	FAnimationPoseData SeatData(SeatPose);
	FPoseContext Blended(Output);
	FAnimationPoseData BlendedData(Blended);
	FAnimationRuntime::BlendTwoPosesTogether(SeatData, ClipData, Seat, BlendedData);
	Output.Pose.CopyBonesFrom(Blended.Pose);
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

void FNpcWalkAnimInstanceProxy::BuildSeated(FPoseContext& Output)
{
	// The seated clip is a single held pose, so where in it to read makes no difference
	const FAnimExtractContext SeatContext(0.0, false, FDeltaTimeRecord(), true);
	{
		FAnimationPoseData Pose(Output);
		Seated->GetAnimationPose(Pose, SeatContext);
	}

	// Last, once the arms are where they will be, so they lean back with the rest of the body
	ON_SCOPE_EXIT
	{
		if (bFitSeat)
		{
			FitSeat(Output);
		}
	};

	const float Alpha = FMath::Clamp(SeatedArmsDown, 0.0f, 1.0f);
	if (Alpha <= ZERO_ANIMWEIGHT_THRESH || !Stand)
	{
		return;
	}

	FPoseContext StandPose(Output);
	{
		FAnimationPoseData StandData(StandPose);
		Stand->GetAnimationPose(StandData, FAnimExtractContext(static_cast<double>(StandTime), false, FDeltaTimeRecord(), true));
	}

	// Every joint from each collarbone out to the fingertips turns part of the way to the standing arm.
	// Only rotations: the bones keep the seated pose's lengths and the shoulders stay where they sit.
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	const FCompactPoseBoneIndex ClavicleL = FindPoseBone(Bones, TEXT("clavicle_l"));
	const FCompactPoseBoneIndex ClavicleR = FindPoseBone(Bones, TEXT("clavicle_r"));
	if (!ClavicleL.IsValid() && !ClavicleR.IsValid())
	{
		return;
	}

	for (const FCompactPoseBoneIndex Index : Output.Pose.ForEachBoneIndex())
	{
		bool bArm = false;
		for (FCompactPoseBoneIndex Walker = Index; Walker.IsValid(); Walker = Bones.GetParentBoneIndex(Walker))
		{
			if (Walker == ClavicleL || Walker == ClavicleR)
			{
				bArm = true;
				break;
			}
		}
		if (bArm)
		{
			FTransform& Bone = Output.Pose[Index];
			Bone.SetRotation(FQuat::Slerp(Bone.GetRotation(), StandPose.Pose[Index].GetRotation(), Alpha).GetNormalized());
		}
	}
}

void FNpcWalkAnimInstanceProxy::FitSeat(FPoseContext& Output) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	const FCompactPoseBoneIndex Root(0);
	const FCompactPoseBoneIndex Pelvis = FindPoseBone(Bones, TEXT("pelvis"));
	if (!Pelvis.IsValid() || Pelvis == Root)
	{
		return;
	}

	const FVector Up = SeatFit.Up.GetSafeNormal();
	const FVector Forward = FVector::VectorPlaneProject(SeatFit.Forward, Up).GetSafeNormal();
	if (Up.IsNearlyZero() || Forward.IsNearlyZero())
	{
		return;
	}

	FCSPose<FCompactPose> Pose;

	// Hips onto the seat. The root carries everything, so the body slides there whole and keeps its shape.
	Pose.InitPose(Output.Pose);
	Output.Pose[Root].AddToTranslation(SeatFit.Hip - Pose.GetComponentSpaceTransform(Pelvis).GetLocation());
	Pose.InitPose(Output.Pose);

	// Back onto the backrest: the spine turns back about its bottom joint, and the neck turns the head the
	// other way again so the face still looks where the clip had it looking
	const FCompactPoseBoneIndex Spine = FindPoseBone(Bones, TEXT("spine_01"));
	const FCompactPoseBoneIndex Neck = FindPoseBone(Bones, TEXT("neck_01"));
	if (Spine.IsValid() && FMath::Abs(SeatFit.Recline) > 0.1f)
	{
		const double Angle = FMath::DegreesToRadians(static_cast<double>(SeatFit.Recline));
		const FQuat Lean = FQuat::FindBetweenNormals(Up, (Up * FMath::Cos(Angle) - Forward * FMath::Sin(Angle)).GetSafeNormal());
		const FQuat NeckWas = Neck.IsValid() ? Pose.GetComponentSpaceTransform(Neck).GetRotation() : FQuat::Identity;

		FTransform SpineTransform = Pose.GetComponentSpaceTransform(Spine);
		SpineTransform.SetRotation((Lean * SpineTransform.GetRotation()).GetNormalized());
		TArray<FBoneTransform, TInlineAllocator<1>> Leant;
		Leant.Emplace(Spine, SpineTransform);
		Pose.SafeSetCSBoneTransforms(Leant);

		if (Neck.IsValid())
		{
			FTransform NeckTransform = Pose.GetComponentSpaceTransform(Neck);
			NeckTransform.SetRotation(NeckWas);
			TArray<FBoneTransform, TInlineAllocator<1>> Held;
			Held.Emplace(Neck, NeckTransform);
			Pose.SafeSetCSBoneTransforms(Held);
		}
	}

	// Feet down onto the floor. The clip's feet were on its own car's pedals, and now hang wherever the hips
	// took them. The sole is read off the reference pose, where the skeleton stands on its root.
	for (const TCHAR* Suffix : { TEXT("_l"), TEXT("_r") })
	{
		auto Find = [&Bones, Suffix](const TCHAR* Name)
		{
			return FindPoseBone(Bones, *(FString(Name) + Suffix));
		};
		const FCompactPoseBoneIndex Thigh = Find(TEXT("thigh"));
		const FCompactPoseBoneIndex Calf = Find(TEXT("calf"));
		const FCompactPoseBoneIndex Foot = Find(TEXT("foot"));
		const FCompactPoseBoneIndex Ball = Find(TEXT("ball"));
		if (!Thigh.IsValid() || !Calf.IsValid() || !Foot.IsValid() || !Ball.IsValid())
		{
			continue;
		}

		// The reference pose in component space, for the two bones the sole hangs off
		auto RefComponent = [&Output, &Bones](FCompactPoseBoneIndex Bone)
		{
			FTransform Out = Output.Pose.GetRefPose(Bone);
			for (FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(Bone); Parent.IsValid(); Parent = Bones.GetParentBoneIndex(Parent))
			{
				Out = Out * Output.Pose.GetRefPose(Parent);
			}
			return Out;
		};
		const FTransform FootRef = RefComponent(Foot);
		const FVector BallRef = RefComponent(Ball).GetLocation();
		const FVector Toes = FVector(BallRef.X - FootRef.GetLocation().X, BallRef.Y - FootRef.GetLocation().Y, 0.0).GetSafeNormal();
		const FVector SoleRef[3] = {
			FVector(FootRef.GetLocation().X, FootRef.GetLocation().Y, 0.0) - Toes * 4.0,	// heel
			FVector(BallRef.X, BallRef.Y, 0.0),												// ball
			FVector(BallRef.X, BallRef.Y, 0.0) + Toes * 5.0,								// toes
		};

		FTransform ThighTransform = Pose.GetComponentSpaceTransform(Thigh);
		FTransform CalfTransform = Pose.GetComponentSpaceTransform(Calf);
		FTransform FootTransform = Pose.GetComponentSpaceTransform(Foot);
		const FVector HipAt = ThighTransform.GetLocation();
		const FVector KneeAt = CalfTransform.GetLocation();
		const FVector AnkleAt = FootTransform.GetLocation();

		// Bring the whole foot, turned as it is, down (or up) until the lowest of its sole touches the floor
		double Lowest = TNumericLimits<double>::Max();
		for (const FVector& Point : SoleRef)
		{
			const FVector Now = FootTransform.TransformPosition(FootRef.InverseTransformPosition(Point));
			Lowest = FMath::Min(Lowest, FVector::DotProduct(Now, Up));
		}
		FVector Target = AnkleAt - Up * (Lowest - SeatFit.Floor);

		// No further forward than there is room for
		if (SeatFit.FeetReach > 0.0f)
		{
			const double Ahead = FVector::DotProduct(Target - SeatFit.Hip, Forward) - SeatFit.FeetReach;
			if (Ahead > 0.0)
			{
				Target -= Forward * Ahead;
			}
		}

		// Within reach of a leg just short of straight: draw the foot in along the floor, not up off it
		const double Reach = ((KneeAt - HipAt).Size() + (AnkleAt - KneeAt).Size()) * 0.995;
		const FVector ToTarget = Target - HipAt;
		const double Rise = FVector::DotProduct(ToTarget, Up);
		const FVector Across = ToTarget - Up * Rise;
		if (ToTarget.Size() > Reach && FMath::Abs(Rise) < Reach)
		{
			Target = HipAt + Up * Rise + Across.GetSafeNormal() * FMath::Sqrt(Reach * Reach - Rise * Rise);
		}

		// The knee keeps bending the way it already does; the foot keeps its own turn
		FVector Bend = KneeAt - (HipAt + AnkleAt) * 0.5;
		if (Bend.SizeSquared() < 1.0)
		{
			Bend = Forward + Up;
		}
		AnimationCore::SolveTwoBoneIK(ThighTransform, CalfTransform, FootTransform, KneeAt + Bend.GetSafeNormal() * 50.0, Target, false, 1.0, 1.0);

		TArray<FBoneTransform, TInlineAllocator<3>> Bent;
		Bent.Emplace(Thigh, ThighTransform);
		Bent.Emplace(Calf, CalfTransform);
		Bent.Emplace(Foot, FootTransform);
		Pose.SafeSetCSBoneTransforms(Bent);
	}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPosesSafe(Pose, Output.Pose);
}

void FNpcWalkAnimInstanceProxy::GripBothHands(FPoseContext& Output) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();

	struct FSide
	{
		const TCHAR* Suffix;
		const FNpcHandGrip* Grip;

		/** The left hand's joints are the mirror of the right's, so a nudge or a roll given for the right one turns round for it */
		double Mirror;
	};
	const FSide Sides[2] = { { TEXT("_l"), &LeftGrip, -1.0 }, { TEXT("_r"), &RightGrip, 1.0 } };

	auto Find = [&Bones](const TCHAR* Name, const TCHAR* Suffix)
	{
		return FindPoseBone(Bones, *(FString(Name) + Suffix));
	};

	// Close the hands first, from the reference pose as the analyzer hold does, so the clip's mangled
	// left palm plays no part. Every finger closes about its local -Z, the thumb's outer joints about -Y,
	// on either hand.
	auto Bend = [&Output](FCompactPoseBoneIndex Joint, const FQuat& Turn)
	{
		if (Joint.IsValid())
		{
			Output.Pose[Joint].SetRotation(Output.Pose.GetRefPose(Joint).GetRotation() * Turn);
		}
	};
	static const TCHAR* const Fingers[] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
	const FVector FingerClosing(0.0, 0.0, -1.0);
	const FQuat FingerJoints[3] = {
		FQuat(FingerClosing, FMath::DegreesToRadians(GripShape.FingerCurl.X)),
		FQuat(FingerClosing, FMath::DegreesToRadians(GripShape.FingerCurl.Y)),
		FQuat(FingerClosing, FMath::DegreesToRadians(GripShape.FingerCurl.Z)),
	};
	const FVector ThumbClosing(0.0, -1.0, 0.0);
	for (const FSide& Side : Sides)
	{
		for (const TCHAR* Finger : Fingers)
		{
			Bend(Find(*(FString(Finger) + TEXT("_metacarpal")), Side.Suffix), FQuat::Identity);
			for (int32 Joint = 0; Joint < 3; ++Joint)
			{
				Bend(Find(*FString::Printf(TEXT("%s_0%d"), Finger, Joint + 1), Side.Suffix), FingerJoints[Joint]);
			}
		}
		Bend(Find(TEXT("thumb_01"), Side.Suffix), GripShape.ThumbTurn.Quaternion());
		Bend(Find(TEXT("thumb_02"), Side.Suffix), FQuat(ThumbClosing, FMath::DegreesToRadians(GripShape.ThumbCurl.X)));
		Bend(Find(TEXT("thumb_03"), Side.Suffix), FQuat(ThumbClosing, FMath::DegreesToRadians(GripShape.ThumbCurl.Y)));
	}

	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);

	for (const FSide& Side : Sides)
	{
		const FCompactPoseBoneIndex Upper = Find(TEXT("upperarm"), Side.Suffix);
		const FCompactPoseBoneIndex Lower = Find(TEXT("lowerarm"), Side.Suffix);
		const FCompactPoseBoneIndex Hand = Find(TEXT("hand"), Side.Suffix);
		if (!Upper.IsValid() || !Lower.IsValid() || !Hand.IsValid())
		{
			continue;
		}
		const FNpcHandGrip& Grip = *Side.Grip;

		// Where the fist closes, in the hand's own space: the middle of the circle the middle finger's
		// three joints were just bent round, with the line through the fist square to that circle
		const FTransform HandRest = Pose.GetComponentSpaceTransform(Hand);
		auto Local = [&Pose, &HandRest](FCompactPoseBoneIndex Joint)
		{
			return HandRest.InverseTransformPosition(Pose.GetComponentSpaceTransform(Joint).GetLocation());
		};
		FVector Centre(0.0, 0.0, 0.0);
		FVector Across(0.0, 0.0, 1.0);
		FVector HandAxis(1.0, 0.0, 0.0);
		{
			const FCompactPoseBoneIndex M1 = Find(TEXT("middle_01"), Side.Suffix);
			const FCompactPoseBoneIndex M2 = Find(TEXT("middle_02"), Side.Suffix);
			const FCompactPoseBoneIndex M3 = Find(TEXT("middle_03"), Side.Suffix);
			const FCompactPoseBoneIndex I1 = Find(TEXT("index_01"), Side.Suffix);
			const FCompactPoseBoneIndex P1 = Find(TEXT("pinky_01"), Side.Suffix);
			if (!M1.IsValid() || !M2.IsValid() || !M3.IsValid() || !I1.IsValid() || !P1.IsValid())
			{
				continue;
			}
			const FVector A = Local(M1);
			const FVector B = Local(M2);

			// The hand's own length, wrist to middle knuckle, for how far the wrist is bent against the forearm
			HandAxis = A.GetSafeNormal();
			const FVector C = Local(M3);
			const FVector AB = B - A;
			const FVector AC = C - A;
			const FVector Normal = AB ^ AC;
			const double NormalSize = Normal.SizeSquared();
			Centre = NormalSize > 1.0e-4
				? A + ((Normal ^ AB) * AC.SizeSquared() + (AC ^ Normal) * AB.SizeSquared()) / (2.0 * NormalSize)
				: (A + C) * 0.5;

			// The knuckles say which way the line through the fist runs; the circle's square says it truer
			Across = (Local(P1) - Local(I1)).GetSafeNormal();
			FVector Square = Normal.GetSafeNormal();
			if (!Square.IsNearlyZero())
			{
				Across = (Square | Across) < 0.0 ? -Square : Square;
			}
		}
		Centre += GripShape.CentreOffset * Side.Mirror;

		const FVector Along = Grip.Along.GetSafeNormal();
		if (Along.IsNearlyZero() || Across.IsNearlyZero())
		{
			continue;
		}
		const FQuat Align = FQuat::FindBetweenNormals(Across, Along);

		const FTransform UpperRest = Pose.GetComponentSpaceTransform(Upper);
		const FTransform LowerRest = Pose.GetComponentSpaceTransform(Lower);
		FTransform UpperTransform = UpperRest;
		FTransform LowerTransform = LowerRest;
		FTransform HandTransform = HandRest;

		// Roll the fist round the rim so the wrist faces back along the forearm. Where the forearm ends up
		// depends on where the hand goes, which depends on the roll, so place it more than once: first
		// facing the elbow hint, then facing the elbow the try before actually bent to.
		const double BendAllowed = FMath::DegreesToRadians(static_cast<double>(GripShape.WristBendAllowed));
		const double SkewAllowed = FMath::DegreesToRadians(static_cast<double>(GripShape.MaxSkew));
		FVector ElbowAt = Grip.Elbow;
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			const FVector From = FVector::VectorPlaneProject(Align.RotateVector(-Centre), Along).GetSafeNormal();
			const FVector To = FVector::VectorPlaneProject(ElbowAt - Grip.Point, Along).GetSafeNormal();
			double Angle = 0.0;
			if (!From.IsNearlyZero() && !To.IsNearlyZero())
			{
				Angle = FMath::Atan2((From ^ To) | Along, From | To);
			}
			Angle += FMath::DegreesToRadians(static_cast<double>(GripShape.Roll)) * Side.Mirror;
			FQuat Rotation = (FQuat(Along, Angle) * Align).GetNormalized();

			// Square to the rim, the fist leaves the wrist bent towards the thumb or the little finger by
			// however far the forearm comes in off square to the rim too: on a wheel tilted back like this
			// one, far enough that the hand looks hung off the rim. Turn the fist about its own middle, a
			// little off the rim's line, to take out what is past a comfortable bend.
			if (SkewAllowed > 0.0)
			{
				const FVector Forearm = (Grip.Point - Rotation.RotateVector(Centre) - ElbowAt).GetSafeNormal();
				const FVector Length = Rotation.RotateVector(HandAxis);
				const FVector Pivot = (Length ^ Rotation.RotateVector(Across)).GetSafeNormal();
				const FVector Seen = FVector::VectorPlaneProject(Forearm, Pivot).GetSafeNormal();
				if (!Pivot.IsNearlyZero() && !Seen.IsNearlyZero())
				{
					const double WristBend = FMath::Atan2((Seen ^ Length) | Pivot, Seen | Length);
					const double Excess = FMath::Abs(WristBend) - BendAllowed;
					if (Excess > 0.0)
					{
						const double Skew = FMath::Min(Excess, SkewAllowed) * FMath::Sign(WristBend);
						Rotation = (FQuat(Pivot, -Skew) * Rotation).GetNormalized();
					}
				}
			}

			UpperTransform = UpperRest;
			LowerTransform = LowerRest;
			HandTransform = HandRest;
			AnimationCore::SolveTwoBoneIK(UpperTransform, LowerTransform, HandTransform, Grip.Elbow, Grip.Point - Rotation.RotateVector(Centre), false, 1.0, 1.0);
			HandTransform.SetRotation(Rotation);
			ElbowAt = LowerTransform.GetLocation();
		}

		TArray<FBoneTransform, TInlineAllocator<3>> Arm;
		Arm.Emplace(Upper, UpperTransform);
		Arm.Emplace(Lower, LowerTransform);
		Arm.Emplace(Hand, HandTransform);
		Pose.SafeSetCSBoneTransforms(Arm);
	}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPosesSafe(Pose, Output.Pose);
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

void FNpcWalkAnimInstanceProxy::WarpStride(FPoseContext& Output, float Scale)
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
	double Needed = 0.0;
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
		const double LegNeeds = Across < Reach ? Below - FMath::Sqrt(Reach * Reach - Across * Across) : MaxPelvisDrop;
		Needed = FMath::Max(Needed, LegNeeds);
	}
	Needed = FMath::Clamp(Needed, 0.0, static_cast<double>(MaxPelvisDrop));

	// What this moment of the stride needs comes and goes twice a stride; the hips should not. Go down
	// quickly to the most it asks for and come back up slowly, so they sit at the height the widest step
	// needs. Once the walk is being left, come all the way back up within the blend.
	const double Fall = bWalking ? PelvisDropFall : FMath::Max(PelvisDropFall, MaxPelvisDrop / FMath::Max(BlendTime, 0.05f));
	if (Needed > HeldPelvisDrop)
	{
		HeldPelvisDrop = FMath::Min(Needed, HeldPelvisDrop + PelvisDropRise * UnbuiltSeconds);
	}
	else
	{
		HeldPelvisDrop = FMath::Max(Needed, HeldPelvisDrop - Fall * UnbuiltSeconds);
	}
	// Ducking down comes on top: the feet stay put and the legs fold to make up the difference
	const double Crouch = FMath::Max(static_cast<double>(CrouchDrop), 0.0);
	const double Drop = HeldPelvisDrop + Crouch;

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
		// A deep duck folds the knees out in front, whichever way the clip had them bent
		const double Forward = FMath::Clamp(Crouch / 15.0, 0.0, 1.0);
		const FVector KneeAim = FMath::Lerp(Bend.GetSafeNormal(), Axis, Forward).GetSafeNormal();
		const FVector KneeTarget = CalfTransform.GetLocation() + (KneeAim.IsNearlyZero() ? Axis : KneeAim) * 50.0;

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
