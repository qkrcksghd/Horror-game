// Copyright Epic Games, Inc. All Rights Reserved.

#include "Horror_GameCharacter.h"
#include "Engine/LocalPlayer.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "Animation/AnimSequenceBase.h"
#include "Engine/SkeletalMesh.h"
#include "AnalyzerDevice.h"
#include "CrouchZone.h"
#include "HorrorGameUserSettings.h"
#include "Horror_Game.h"
#include "NpcWalkAnimInstance.h"

namespace
{
	FAnalyzerThumbPose MakeThumbPose(const FRotator& Turn, const FVector2D& Curl)
	{
		FAnalyzerThumbPose Pose;
		Pose.Turn = Turn;
		Pose.Curl = Curl;
		return Pose;
	}

	/** A thumb pose part of the way from A to B: the root turned the short way round, the bends straight across */
	FAnalyzerThumbPose BlendThumb(const FAnalyzerThumbPose& A, const FAnalyzerThumbPose& B, float Alpha)
	{
		return MakeThumbPose(
			FQuat::Slerp(A.Turn.Quaternion(), B.Turn.Quaternion(), Alpha).Rotator(),
			FMath::Lerp(A.Curl, B.Curl, static_cast<double>(Alpha)));
	}
}

AHorror_GameCharacter::AHorror_GameCharacter()
{
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);
		
	// First person: the body turns with the camera, so the yaw comes from the controller.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f);

	// Note: For faster iteration times these variables, and many more, can be tweaked in the Character Blueprint
	// instead of recompiling to adjust them
	GetCharacterMovement()->JumpZVelocity = 500.f;
	GetCharacterMovement()->AirControl = 0.35f;
	GetCharacterMovement()->MaxWalkSpeed = 300.f;
	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;

	// Crouch zones (the attic hatch) crouch the body on their own, and by default a crouched body may not step
	// off a ledge: coming down the attic ladder it then stood stuck on the edge of the walk ramp.
	GetCharacterMovement()->bCanWalkOffLedgesWhenCrouching = true;

	// There is a crouch key now, in place of the jump
	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;

	// Create the first person camera at eye height on the capsule.
	// The body is visible to its owner, so the camera must clear the shoulders: the head bone
	// sits at +71 and the clavicles at +55, which is why anything lower fills the view with chest.
	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(8.0f, 0.0f, 74.0f));
	FirstPersonCamera->bUsePawnControlRotation = true;

	// The analyzer's place in view. These are only a starting point: they are meant to be nudged in
	// the blueprint viewport, where the result can actually be seen. Right and a little below the
	// eyeline, turned so the screen faces back at it and tipped up, since it is held below eye level.
	AnalyzerMount = CreateDefaultSubobject<UChildActorComponent>(TEXT("AnalyzerMount"));
	AnalyzerMount->SetupAttachment(FirstPersonCamera);
	AnalyzerMount->SetRelativeLocation(FVector(34.0f, 10.0f, -17.0f));
	AnalyzerMount->SetRelativeRotation(FRotator(-6.0f, 88.0f, 16.0f));

	// Note: The skeletal mesh and anim blueprint references on the Mesh component (inherited from Character)
	// are set in the derived blueprint asset (to avoid direct content references in C++)
	// Which analyzer hangs off the mount is set the same way, on the component's Child Actor Class.

	// Holding the analyzer. Starting points, meant to be nudged in the blueprint.
	//
	// The grip is in hand_r's space, where -X runs down the fingers, +Y comes out of the palm and +Z is
	// the thumb side. It is the one-handed phone grip: the case's right edge sits in the web between the
	// thumb and the index finger, the index and middle fingers lie across its back, the ring and little
	// fingers close under its bottom, and the thumb lies across the front just below the buttons,
	// pointing left. In the case's own space (X right, Y out of the screen, Z up, pivot at the bottom):
	//   hand X = (0, 0.9, -0.44)   hand Y = (-1, 0, 0)   hand Z = (0, 0.44, 0.9)
	//
	// The position was found by skinning the posed hand and measuring it against the case
	// (UHoldDebugLibrary), with the finger and thumb shapes below: no skin more than a tenth of a
	// millimetre inside the case, and the palm, the fingers and the thumb each touching it. Set 3.5 cm
	// further into the hand, as it used to be, the web of the hand swallows the case's lower right
	// corner and the fingertips come through its back.
	AnalyzerGrip = FTransform(
		FRotationMatrix::MakeFromYZ(FVector(0.9, 0.0, 0.44), FVector(-0.44, 0.0, 0.9)).ToQuat(),
		FVector(-5.40, 7.25, 0.73));

	// Both holds are in the view's space and turn the screen to the eye: the case's +Y is its screen,
	// so it is pointed back along the line to the eye, with the top of the case kept roughly up.
	// Lowered: in the bottom right corner, clear of the subtitle box along the bottom middle
	const FVector LoweredAt(34.0, 22.0, -15.0);
	AnalyzerLoweredHold = FTransform(
		FRotationMatrix::MakeFromYZ(-LoweredAt.GetSafeNormal(), FVector(1.0, 0.0, 0.6)).ToQuat(),
		LoweredAt);

	// Raised: close enough that the little readout fills the middle of the view. The pivot is the bottom
	// of the case, so it sits well below the eye to put the screen, nine centimetres up the case, just
	// under the eyeline and turned square to it. The hand holding the bottom of the case shows below.
	const FVector RaisedAt(15.0, 1.5, -10.0);
	const FVector RaisedScreen = RaisedAt + FVector(0.0, 0.0, 9.05);
	AnalyzerRaisedHold = FTransform(
		FRotationMatrix::MakeFromYZ(-RaisedScreen.GetSafeNormal(), FVector(0.0, 0.0, 1.0)).ToQuat(),
		RaisedAt);

	// The thumb on the buttons, measured the same way as the grip, with the grip and the rest above. Each
	// lands the pad of the thumb on its button about a fifth of a millimetre in, as far as a button gives,
	// with the rest of the thumb clear of the case; and the way there, from the rest through Aim, keeps
	// the thumb off the face of the case until it lands. Aim is half a centimetre over the button.
	AnalyzerScreenPress.Aim = MakeThumbPose(FRotator(-33.7, 26.0, -51.2), FVector2D(21.7, 19.4));
	AnalyzerScreenPress.Press = MakeThumbPose(FRotator(-32.0, 22.0, -52.0), FVector2D(22.0, 21.0));
	AnalyzerLightPress.Aim = MakeThumbPose(FRotator(-38.5, 44.5, -59.0), FVector2D(58.7, 15.8));
	AnalyzerLightPress.Press = MakeThumbPose(FRotator(-38.0, 42.0, -59.0), FVector2D(61.0, 21.0));
}

void AHorror_GameCharacter::BeginPlay()
{
	Super::BeginPlay();

	CameraRestLocation = FirstPersonCamera->GetRelativeLocation();

	BaseWalkSpeed = GetCharacterMovement()->MaxWalkSpeed;
	BaseCrouchSpeed = GetCharacterMovement()->MaxWalkSpeedCrouched;
	LastStepLocation = GetActorLocation();

	// The mount has already built the device by now; the character only has to find it again
	Analyzer = Cast<AAnalyzerDevice>(AnalyzerMount->GetChildActor());

	if (!Analyzer)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s' has no analyzer on its AnalyzerMount, so it carries none. Set the component's Child Actor Class."), *GetNameSafe(this));
		return;
	}

	// A child actor is born without an owner, and the device is set to be seen by its owner alone
	// so that it cannot turn up in anyone else's view. Without this it is invisible to everyone.
	Analyzer->SetOwner(this);

	Analyzer->ShowFrequency(Frequency);

	// Where the device used to pop up is where it is now brought up to
	if (bRaisedHoldFromMount)
	{
		AnalyzerRaisedHold = AnalyzerMount->GetRelativeTransform();
		AnalyzerRaisedHold.SetScale3D(FVector::OneVector);
	}

	SetUpHeldAnalyzer();
}

void AHorror_GameCharacter::SetUpHeldAnalyzer()
{
	if (!Analyzer || !BodyWalkAnimation || !BodyStandAnimation)
	{
		return;
	}

	// The body the clips were made for. Clothes follow it through a leader pose and must be left to,
	// and the face has a skeleton of its own.
	USkeletalMeshComponent* Body = nullptr;
	TArray<USkeletalMeshComponent*> Meshes;
	GetComponents(Meshes);
	for (USkeletalMeshComponent* Candidate : Meshes)
	{
		const USkeletalMesh* Asset = Candidate ? Candidate->GetSkeletalMeshAsset() : nullptr;
		if (Asset && Asset->GetSkeleton() == BodyStandAnimation->GetSkeleton() && !Candidate->LeaderPoseComponent.IsValid())
		{
			Body = Candidate;
			break;
		}
	}

	if (!Body || Body->GetBoneIndex(AnalyzerHandBone) == INDEX_NONE)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s' has no body for '%s' with a '%s' to hold the analyzer in; it stays on the camera."),
			*GetNameSafe(this), *GetNameSafe(BodyStandAnimation), *AnalyzerHandBone.ToString());
		return;
	}

	// The walk's own pace, read off its root: an in-place clip keeps its travel there
	const double Length = BodyWalkAnimation->GetPlayLength();
	const FVector Travelled =
		BodyWalkAnimation->ExtractRootTrackTransform(FAnimExtractContext(Length), nullptr).GetTranslation()
		- BodyWalkAnimation->ExtractRootTrackTransform(FAnimExtractContext(0.0), nullptr).GetTranslation();
	if (Length <= 0.0 || Travelled.Size2D() < 10.0)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s': body walk '%s' carries no travel on its root. Use an in-place _RM clip; the analyzer stays on the camera."),
			*GetNameSafe(this), *GetNameSafe(BodyWalkAnimation));
		return;
	}
	BodyWalkClipSpeed = Travelled.Size2D() / Length;

	Body->SetAnimInstanceClass(UNpcWalkAnimInstance::StaticClass());
	UNpcWalkAnimInstance* Legs = Cast<UNpcWalkAnimInstance>(Body->GetAnimInstance());
	if (!Legs)
	{
		return;
	}

	Legs->WalkAnimation = BodyWalkAnimation;
	Legs->StandAnimation = BodyStandAnimation;
	Legs->StrideAxis = Travelled.GetSafeNormal2D();
	Legs->bHoldRightHand = true;

	// Out of the view and into the hand
	AnalyzerMount->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform, AnalyzerHandBone);
	AnalyzerMount->SetRelativeTransform(AnalyzerGrip);

	// In hand it is always there: lowering it is a matter of where the hand goes
	Analyzer->bHideWhenLowered = false;
	Analyzer->SetRaised(false);
	bAnalyzerWanted = false;
	AnalyzerRaise = 0.0f;

	// The arm is aimed from this actor's tick, so the body has to be posed after it, or the hand and
	// the device in it trail the view by a frame
	Body->PrimaryComponentTick.AddPrerequisite(this, PrimaryActorTick);

	// The body's bounds come from its physics bodies, which stop at the chest, so a hand brought up to
	// the face is outside them. Looking straight ahead the whole bounds are then out of view and the
	// body — the hand with it — is culled, leaving the sleeve holding nothing. Double them.
	if (Body->BoundsScale < 2.0f)
	{
		Body->SetBoundsScale(2.0f);
	}

	HoldingBody = Body;
	UpdateHeldAnalyzer(0.0f);
}

void AHorror_GameCharacter::UpdateHeldAnalyzer(float DeltaSeconds)
{
	USkeletalMeshComponent* Body = HoldingBody.Get();
	UNpcWalkAnimInstance* Legs = Body ? Cast<UNpcWalkAnimInstance>(Body->GetAnimInstance()) : nullptr;
	if (!Legs)
	{
		return;
	}

	// The legs walk at the pace the capsule is actually going, taking longer steps as well as quicker
	// ones, the same way the rest of the group's do
	const float Pace = GetVelocity().Size2D();
	const bool bWalking = Pace > 10.0f && BodyWalkClipSpeed > 0.0f;
	Legs->bWalking = bWalking;

	// Ducked down, the hips go down with the eye and the knees bend under them, so the view stays at the
	// head rather than sinking into the chest of a body still standing up straight
	Legs->CrouchDrop = GetCrouchDip();
	if (bWalking)
	{
		const float Ratio = Pace / BodyWalkClipSpeed;
		const float Stride = FMath::Clamp(FMath::Sqrt(Ratio), 0.8f, 1.35f);
		Legs->StrideScale = Stride;
		Legs->PlayRate = Ratio / Stride;
	}

	const float Step = DeltaSeconds / FMath::Max(AnalyzerRaiseTime, 0.01f);
	AnalyzerRaise = FMath::Clamp(AnalyzerRaise + (bAnalyzerWanted ? Step : -Step), 0.0f, 1.0f);
	const float Alpha = FMath::SmoothStep(0.0f, 1.0f, AnalyzerRaise);

	// The view as it is this frame. The camera component only takes up the control rotation when the
	// view is worked out at the end of the frame, so its own rotation here is last frame's.
	const FVector Eye = FirstPersonCamera->GetComponentLocation();
	const FRotator Look = Controller ? Controller->GetControlRotation() : FirstPersonCamera->GetComponentRotation();
	FRotator LowLook = Look;
	LowLook.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch), -LoweredHoldPitchLimit, LoweredHoldPitchLimit);

	const FTransform Low = AnalyzerLoweredHold * FTransform(LowLook, Eye);
	const FTransform High = AnalyzerRaisedHold * FTransform(Look, Eye);
	const FTransform Device(
		FQuat::Slerp(Low.GetRotation(), High.GetRotation(), Alpha),
		FMath::Lerp(Low.GetLocation(), High.GetLocation(), static_cast<double>(Alpha)));

	// The hand goes wherever puts the device there, shaped round it. Sent every frame, so the shape can
	// be tuned in the details panel while playing.
	const FTransform BodyTransform = Body->GetComponentTransform();
	Legs->RightHandTarget = (AnalyzerGrip.Inverse() * Device).GetRelativeTransform(BodyTransform);
	Legs->RightFingerCurl = AnalyzerFingerCurl;
	UpdateAnalyzerPress(DeltaSeconds, Legs->RightThumbTurn, Legs->RightThumbCurl);

	// The elbow drops and swings out to the side, the way it does holding something up to the face
	const FVector Shoulder = Body->GetSocketLocation(TEXT("upperarm_r"));
	const FVector ElbowAim = Shoulder + (GetActorRightVector() * 0.6 - GetActorUpVector() * 0.8 - GetActorForwardVector() * 0.1) * 50.0;
	Legs->RightElbowHint = BodyTransform.InverseTransformPosition(ElbowAim);
}

void AHorror_GameCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);

	// The capsule, and the camera with it, has just dropped by ScaledHalfHeightAdjust. Hold the view
	// where it was and let it sink only as far as a duck of the head.
	CrouchEyeOffset += ScaledHalfHeightAdjust;
	CrouchEyeTarget = FMath::Max(ScaledHalfHeightAdjust - MaxCrouchDip, 0.0f);
	CrouchHeightAdjust = ScaledHalfHeightAdjust;
}

float AHorror_GameCharacter::GetCrouchDip() const
{
	// Crouched, the capsule is CrouchHeightAdjust lower and the camera is held up by CrouchEyeOffset of it;
	// standing again, the camera is held down by -CrouchEyeOffset until it has risen
	const float Dip = bIsCrouched ? CrouchHeightAdjust - CrouchEyeOffset : -CrouchEyeOffset;
	return FMath::Max(Dip, 0.0f);
}

void AHorror_GameCharacter::ToggleCrouch()
{
	if (IsSeated())
	{
		return;
	}

	bCrouchHeld = !bCrouchHeld;
	if (bCrouchHeld)
	{
		Crouch();
		return;
	}

	// Under the attic hatch the passage keeps them down; it stands them up itself on the way out
	TArray<AActor*> Passages;
	GetOverlappingActors(Passages, ACrouchZone::StaticClass());
	if (Passages.Num() == 0)
	{
		UnCrouch();
	}
}

void AHorror_GameCharacter::UnCrouch(bool bClientSimulation)
{
	// Ducked down by choice: only the crouch key stands them up
	if (bCrouchHeld && !bClientSimulation)
	{
		return;
	}
	Super::UnCrouch(bClientSimulation);
}

void AHorror_GameCharacter::UpdateStairPace(float DeltaSeconds)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement || BaseWalkSpeed <= 0.0f || DeltaSeconds <= 0.0f)
	{
		return;
	}

	const FVector Here = GetActorLocation();
	const FVector Step = Here - LastStepLocation;
	LastStepLocation = Here;

	// The capsule takes a stair as a run of small jumps up, so look at the last third of a second together
	const float Fade = FMath::Exp(-DeltaSeconds / 0.3f);
	if (Movement->IsMovingOnGround() && Step.Size2D() < 100.0f)
	{
		RecentRun = RecentRun * Fade + static_cast<float>(Step.Size2D());
		RecentRise = RecentRise * Fade + static_cast<float>(FMath::Abs(Step.Z));
	}
	else
	{
		RecentRun *= Fade;
		RecentRise *= Fade;
	}

	// Standing still says nothing about the ground underfoot: keep what was last decided
	if (RecentRun > 4.0f)
	{
		const float Slope = RecentRise / RecentRun;
		bOnStair = bOnStair ? Slope > StairSlope * 0.6f : Slope > StairSlope;
	}

	StairBlend = FMath::FInterpConstantTo(StairBlend, bOnStair ? 1.0f : 0.0f, DeltaSeconds, 3.0f);
	const float Scale = FMath::Lerp(1.0f, StairSpeedScale, StairBlend);
	Movement->MaxWalkSpeed = BaseWalkSpeed * Scale;
	Movement->MaxWalkSpeedCrouched = BaseCrouchSpeed * Scale;
}

void AHorror_GameCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);

	// Standing back up lifts the capsule; hold the view down and let it rise
	CrouchEyeOffset -= ScaledHalfHeightAdjust;
	CrouchEyeTarget = 0.0f;
}

void AHorror_GameCharacter::SitIn(USceneComponent* Seat, UAnimSequenceBase* Pose, float ArmsDown)
{
	USkeletalMeshComponent* Body = HoldingBody.Get();
	if (!Seat)
	{
		return;
	}

	// Nobody rides along ducked down
	if (bCrouchHeld)
	{
		bCrouchHeld = false;
		UnCrouch();
	}

	// Nowhere to walk to. The capsule keeps its collision: the zones along the road notice the player
	// by overlapping it, and riding along bolted to the seat it never sweeps into anything anyway.
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();

	// The view turns on its own; the body stays facing up the car
	bUseControllerRotationYaw = false;

	// The seat is where the body's feet go and which way it faces. The capsule sits above them by
	// however far the body hangs below it.
	// Measured from the actor rather than read off the body's own parent, which may be another mesh
	const USceneComponent* BodyOrMesh = Body ? static_cast<USceneComponent*>(Body) : GetMesh();
	const FTransform BodyRest = BodyOrMesh->GetComponentTransform().GetRelativeTransform(GetActorTransform());
	AttachToComponent(Seat, FAttachmentTransformRules(EAttachmentRule::SnapToTarget, EAttachmentRule::SnapToTarget, EAttachmentRule::KeepWorld, false));
	SetActorRelativeLocation(-BodyRest.GetLocation());

	if (UNpcWalkAnimInstance* Legs = Body ? Cast<UNpcWalkAnimInstance>(Body->GetAnimInstance()) : nullptr)
	{
		Legs->SeatedAnimation = Pose;
		Legs->SeatedArmsDown = ArmsDown;
		Legs->bSeated = Pose != nullptr;
		Legs->bWalking = false;
	}

	SeatedIn = Seat;
	LastSeatYaw = Seat->GetComponentRotation().Yaw;
}

void AHorror_GameCharacter::StandUp(const FTransform& Where)
{
	if (!SeatedIn.IsValid())
	{
		return;
	}
	SeatedIn.Reset();

	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorLocationAndRotation(Where.GetLocation(), FRotator(0.0f, Where.Rotator().Yaw, 0.0f), false, nullptr, ETeleportType::TeleportPhysics);
	if (Controller)
	{
		FRotator View = Controller->GetControlRotation();
		View.Yaw = Where.Rotator().Yaw;
		Controller->SetControlRotation(View);
	}

	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	bUseControllerRotationYaw = true;
	FirstPersonCamera->SetRelativeLocation(CameraRestLocation + FVector(0.0f, 0.0f, CrouchEyeOffset));

	if (UNpcWalkAnimInstance* Legs = HoldingBody.IsValid() ? Cast<UNpcWalkAnimInstance>(HoldingBody->GetAnimInstance()) : nullptr)
	{
		Legs->bSeated = false;
	}
}

void AHorror_GameCharacter::UpdateSeated()
{
	USceneComponent* Seat = SeatedIn.Get();
	if (!Seat)
	{
		return;
	}

	// Turn the view with the seat, so a bend in the road does not swing it round to the side window,
	// and keep it within a look over the shoulder of straight ahead
	const float SeatYaw = Seat->GetComponentRotation().Yaw;
	if (Controller)
	{
		FRotator View = Controller->GetControlRotation();
		View.Yaw += FMath::FindDeltaAngleDegrees(LastSeatYaw, SeatYaw);
		const float FromSeat = FMath::Clamp(FMath::FindDeltaAngleDegrees(SeatYaw, View.Yaw), -SeatedLookLimit, SeatedLookLimit);
		View.Yaw = SeatYaw + FromSeat;
		Controller->SetControlRotation(View);
	}
	LastSeatYaw = SeatYaw;

	// The eye goes where the seated head is, which is well below where it sits on a standing capsule
	USkeletalMeshComponent* Body = HoldingBody.IsValid() ? HoldingBody.Get() : GetMesh();
	if (Body && Body->GetBoneIndex(TEXT("head")) != INDEX_NONE)
	{
		const FVector Head = Body->GetSocketLocation(TEXT("head"));
		const FVector Eye = Head + GetActorQuat().RotateVector(SeatedEyeOffset);
		FirstPersonCamera->SetWorldLocation(Eye);
	}
}

void AHorror_GameCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (SeatedIn.IsValid())
	{
		UpdateSeated();
	}
	else
	{
		if (!FMath::IsNearlyEqual(CrouchEyeOffset, CrouchEyeTarget, 0.01f))
		{
			CrouchEyeOffset = FMath::FInterpTo(CrouchEyeOffset, CrouchEyeTarget, DeltaSeconds, CrouchEaseSpeed);
			FirstPersonCamera->SetRelativeLocation(CameraRestLocation + FVector(0.0f, 0.0f, CrouchEyeOffset));
		}
		UpdateStairPace(DeltaSeconds);
	}

	// After the camera has settled, so the hold is aimed at where the eye actually is this frame
	UpdateHeldAnalyzer(DeltaSeconds);
}

void AHorror_GameCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent)) {
		
		// Crouching, on the crouch key and on what used to be the jump key: nobody jumps in here
		if (CrouchAction)
		{
			EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Started, this, &AHorror_GameCharacter::ToggleCrouch);
		}
		if (JumpAction && JumpAction != CrouchAction)
		{
			EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &AHorror_GameCharacter::ToggleCrouch);
		}

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AHorror_GameCharacter::Move);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &AHorror_GameCharacter::Look);

		// Looking
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AHorror_GameCharacter::Look);

		// Raising and lowering the analyzer
		if (AnalyzerAction)
		{
			EnhancedInputComponent->BindAction(AnalyzerAction, ETriggerEvent::Started, this, &AHorror_GameCharacter::ToggleAnalyzer);
		}

		// The two buttons on the front of it: screen on the left, lamp on the right
		if (AnalyzerScreenAction)
		{
			EnhancedInputComponent->BindAction(AnalyzerScreenAction, ETriggerEvent::Started, this, &AHorror_GameCharacter::ToggleAnalyzerScreen);
		}

		if (AnalyzerLightAction)
		{
			EnhancedInputComponent->BindAction(AnalyzerLightAction, ETriggerEvent::Started, this, &AHorror_GameCharacter::ToggleAnalyzerLight);
		}
	}
	else
	{
		UE_LOG(LogHorror_Game, Error, TEXT("'%s' Failed to find an Enhanced Input component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}

void AHorror_GameCharacter::Move(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D MovementVector = Value.Get<FVector2D>();

	// route the input
	DoMove(MovementVector.X, MovementVector.Y);
}

void AHorror_GameCharacter::Look(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	// route the input
	DoLook(LookAxisVector.X, LookAxisVector.Y);
}

void AHorror_GameCharacter::DoMove(float Right, float Forward)
{
	if (GetController() != nullptr)
	{
		// find out which way is forward
		const FRotator Rotation = GetController()->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		// get forward vector
		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);

		// get right vector 
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		// add movement 
		AddMovementInput(ForwardDirection, Forward);
		AddMovementInput(RightDirection, Right);
	}
}

void AHorror_GameCharacter::DoLook(float Yaw, float Pitch)
{
	if (GetController() != nullptr)
	{
		// the player's own sensitivity from the settings screen; 1 when there is none
		const float Sensitivity = UHorrorGameUserSettings::GetMouseSensitivityOrDefault();

		// add yaw and pitch input to controller
		AddControllerYawInput(Yaw * Sensitivity);
		AddControllerPitchInput(Pitch * Sensitivity);
	}
}

void AHorror_GameCharacter::DoJumpStart()
{
	// The jump press crouches now
	ToggleCrouch();
}

void AHorror_GameCharacter::DoJumpEnd()
{
	// The crouch is a toggle: letting go changes nothing
}

bool AHorror_GameCharacter::IsAnalyzerRaised() const
{
	return Analyzer && Analyzer->IsRaised();
}

void AHorror_GameCharacter::ToggleAnalyzer()
{
	if (!Analyzer)
	{
		return;
	}

	const bool bRaise = !Analyzer->IsRaised();
	Analyzer->SetRaised(bRaise);

	// Held in hand, this is where the hand is headed; the arm gets there over AnalyzerRaiseTime
	bAnalyzerWanted = bRaise;

	if (bRaise)
	{
		// The frequency kept running while the analyzer was lowered, so open on the current value
		Analyzer->ShowFrequency(Frequency);
	}
}

void AHorror_GameCharacter::ToggleAnalyzerScreen()
{
	PressAnalyzerButton(EAnalyzerButton::Screen);
}

void AHorror_GameCharacter::ToggleAnalyzerLight()
{
	PressAnalyzerButton(EAnalyzerButton::Light);
}

void AHorror_GameCharacter::PressAnalyzerButton(EAnalyzerButton Button)
{
	// The buttons are on the front of the device, so they are only in reach while it is up
	if (!Analyzer || !Analyzer->IsRaised() || Button == EAnalyzerButton::None)
	{
		return;
	}

	// Hung off the view there is no thumb to wait for
	if (!HoldingBody.IsValid())
	{
		WorkAnalyzerButton(Button);
		return;
	}

	if (PressingButton == EAnalyzerButton::None)
	{
		PressingButton = Button;
		PressClock = 0.0f;
		bPressLanded = false;
	}
	else
	{
		NextButton = Button;
	}
}

void AHorror_GameCharacter::WorkAnalyzerButton(EAnalyzerButton Button)
{
	// Lowered while the thumb was on its way, the button is out of reach after all
	if (!Analyzer || !Analyzer->IsRaised())
	{
		return;
	}

	if (Button == EAnalyzerButton::Screen)
	{
		Analyzer->TogglePower();
	}
	else if (Button == EAnalyzerButton::Light)
	{
		Analyzer->ToggleLight();
	}
}

void AHorror_GameCharacter::UpdateAnalyzerPress(float DeltaSeconds, FRotator& OutThumbTurn, FVector2D& OutThumbCurl)
{
	const FAnalyzerThumbPose Rest = MakeThumbPose(AnalyzerThumbTurn, AnalyzerThumbCurl);
	OutThumbTurn = Rest.Turn;
	OutThumbCurl = Rest.Curl;

	if (PressingButton == EAnalyzerButton::None)
	{
		return;
	}

	PressClock += DeltaSeconds;

	const float Reach = FMath::Max(AnalyzerPressReachTime, 0.02f);
	const float Hold = FMath::Max(AnalyzerPressHoldTime, 0.0f);
	const float Back = FMath::Max(AnalyzerPressReturnTime, 0.02f);

	// The button works the moment the thumb lands on it, not the moment the key goes down
	if (!bPressLanded && PressClock >= Reach)
	{
		bPressLanded = true;
		WorkAnalyzerButton(PressingButton);
	}

	// How far along the way to the button the thumb is: out, a moment down on it, and back
	float Along;
	if (PressClock < Reach)
	{
		Along = FMath::SmoothStep(0.0f, 1.0f, PressClock / Reach);
	}
	else if (PressClock < Reach + Hold)
	{
		Along = 1.0f;
	}
	else
	{
		Along = 1.0f - FMath::SmoothStep(0.0f, 1.0f, (PressClock - Reach - Hold) / Back);
	}

	// Up off the case to over the button for the first part of the way, then down onto it
	static constexpr float AimAlong = 0.6f;
	const FAnalyzerButtonPress& Press = PressingButton == EAnalyzerButton::Screen ? AnalyzerScreenPress : AnalyzerLightPress;
	const FAnalyzerThumbPose Thumb = Along < AimAlong
		? BlendThumb(Rest, Press.Aim, Along / AimAlong)
		: BlendThumb(Press.Aim, Press.Press, (Along - AimAlong) / (1.0f - AimAlong));
	OutThumbTurn = Thumb.Turn;
	OutThumbCurl = Thumb.Curl;

	// Back at rest: on to the press that was waiting, if there is one
	if (PressClock >= Reach + Hold + Back)
	{
		PressingButton = NextButton;
		NextButton = EAnalyzerButton::None;
		PressClock = 0.0f;
		bPressLanded = false;
	}
}

void AHorror_GameCharacter::SetFrequency(float NewFrequency)
{
	// The house only ever pushes the frequency down; a rise means walking back out, which the
	// finished level is not meant to allow.
	if (!bFrequencyCanRise && NewFrequency > Frequency)
	{
		return;
	}

	if (FMath::IsNearlyEqual(NewFrequency, Frequency))
	{
		return;
	}

	const float OldFrequency = Frequency;
	Frequency = NewFrequency;

	if (Analyzer)
	{
		Analyzer->ShowFrequency(Frequency);
	}

	OnFrequencyChanged.Broadcast(Frequency, OldFrequency);
}
