// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "Horror_GameCharacter.generated.h"

class UCameraComponent;
class UChildActorComponent;
class UInputAction;
class USkeletalMeshComponent;
class UAnimSequenceBase;
class AAnalyzerDevice;
struct FInputActionValue;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

/** Fired whenever the master frequency moves, so a blueprint can react to it without any code */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FAnalyzerFrequencyChanged, float, NewFrequency, float, OldFrequency);

/** How the holding thumb is set: the same two things AnalyzerThumbTurn and AnalyzerThumbCurl set for its rest */
USTRUCT(BlueprintType)
struct FAnalyzerThumbPose
{
	GENERATED_BODY()

	/** A turn of the thumb's root joint from its reference pose, in its own space */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Hold")
	FRotator Turn = FRotator::ZeroRotator;

	/** Degrees the thumb's two outer joints bend by, from the reference pose */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Hold")
	FVector2D Curl = FVector2D::ZeroVector;
};

/**
 *  Where the thumb goes to press one of the analyzer's buttons.
 *
 *  It goes there by way of Aim, a little above the button, rather than straight from its rest: the
 *  straight way drags it across the face of the case and through the edge of it.
 */
USTRUCT(BlueprintType)
struct FAnalyzerButtonPress
{
	GENERATED_BODY()

	/** Over the button and clear of the case, lined up to come down onto it */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Hold")
	FAnalyzerThumbPose Aim;

	/** The pad of the thumb down on the button */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Hold")
	FAnalyzerThumbPose Press;
};

/** The analyzer's two buttons, as far as the thumb is concerned */
enum class EAnalyzerButton : uint8
{
	None,
	Screen,
	Light,
};

/**
 *  First person player character.
 *  The camera sits at eye height on the capsule and drives the body yaw.
 */
UCLASS(abstract)
class AHorror_GameCharacter : public ACharacter
{
	GENERATED_BODY()

	/** First person camera, mounted at eye height on the capsule */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FirstPersonCamera;

	/**
	 *  Where the analyzer is carried.
	 *
	 *  A child actor rather than a spawn at begin play so the device is present in the blueprint's
	 *  own viewport: pick this component, drag the gizmo, and the hold is set by eye against the
	 *  actual view instead of by guessing numbers. Its Child Actor Class says which analyzer.
	 *
	 *  In the blueprint it hangs off the camera, and where it sits there is where Tab brings the
	 *  device up to (see bRaisedHoldFromMount). At begin play it is moved into the right hand, if the
	 *  body has the clips to hold it with; otherwise it stays on the camera and pops up and down.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UChildActorComponent> AnalyzerMount;

	/** The analyzer being carried: the mount's child actor, picked up at begin play */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Analyzer", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AAnalyzerDevice> Analyzer;

protected:

	/**
	 *  The old jump key. There is no jumping in the house any more: it crouches instead, as CrouchAction
	 *  does, so a blueprint that only has this set still gets a crouch on it.
	 */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* JumpAction;

	/** Crouch Input Action: each press ducks down or stands back up. Falls back to JumpAction when unset. */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* CrouchAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* MoveAction;

	/** Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* LookAction;

	/** Mouse Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* MouseLookAction;

	/** Raises and lowers the environment analyzer */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* AnalyzerAction;

	/** The analyzer's left button: switches the screen on and off */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* AnalyzerScreenAction;

	/** The analyzer's right button: switches the lamp on and off */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* AnalyzerLightAction;

	/**
	 *  The master frequency: the game's progress clock, not a physical reading.
	 *  Runs 96 down to ERROR as the player moves further into the house.
	 *
	 *  It belongs to the character rather than the device because it is a fact about how deep into
	 *  the house this person is: put the analyzer down and the reading it would give is unchanged.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Analyzer")
	float Frequency = 96.0f;

	/**
	 *  Whether the frequency is allowed back up. The level design is forward-only, so the finished
	 *  game most likely wants this off; it is on so a test level can be walked back and forth.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer")
	bool bFrequencyCanRise = true;

	/**
	 *  How far the view dips when ducking, in centimetres.
	 *
	 *  Crouching shrinks the capsule, and the camera rides the capsule, so left alone the view drops by
	 *  the whole difference in an instant — and into the chest of a body that is still standing. This
	 *  keeps the dip to a duck of the head. The capsule still shrinks the full amount, so what fits
	 *  through a gap is decided by it, not by this.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta = (ClampMin = "0.0"))
	float MaxCrouchDip = 38.0f;

	/**
	 *  How much of its walking pace the body keeps on a stair, 0 to 1. Read off the way it is actually
	 *  going rather than off the stair meshes, so ramps and the attic ladder count too.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float StairSpeedScale = 0.6f;

	/** Rise over run, averaged over the last moment, above which the ground counts as a stair */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta = (ClampMin = "0.05"))
	float StairSlope = 0.25f;

	/** How quickly the view settles after ducking or standing up. Higher is snappier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta = (ClampMin = "0.1"))
	float CrouchEaseSpeed = 6.0f;

	/**
	 *  The analyzer is carried in the right hand rather than hung off the view.
	 *
	 *  The body is visible to its owner, so the device sits in the hand that holds it: low and to the
	 *  right of the view when down, brought up in front of the face with Tab. The arm is bent onto it
	 *  every frame, so it follows the view however the body is moving. Needs both clips below; without
	 *  them the device stays on the camera and pops up and down as it used to.
	 */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold")
	TObjectPtr<UAnimSequenceBase> BodyWalkAnimation;

	/** What the body does standing still. Without it the body stands in its build pose, arms out. */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold")
	TObjectPtr<UAnimSequenceBase> BodyStandAnimation;

	/** The bone the analyzer is held by */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold")
	FName AnalyzerHandBone = TEXT("hand_r");

	/**
	 *  Where the analyzer sits in that hand: the device relative to the hand bone. Held the way a phone
	 *  is held in one hand — its right edge in the web of the hand, the fingers across its back, the
	 *  thumb across its front below the buttons. Measured so no skin goes into the case; nudging it
	 *  further into the hand brings that back.
	 */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold")
	FTransform AnalyzerGrip;

	/**
	 *  Where the analyzer is held while it is down, relative to the view: at chest height, off to the
	 *  right and tipped up at the eyes, so it shows in the bottom corner without being in the way.
	 */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold")
	FTransform AnalyzerLoweredHold;

	/** Where Tab brings the analyzer, relative to the view: in front of the face, screen to the eyes */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold")
	FTransform AnalyzerRaisedHold;

	/**
	 *  Take the raised hold from wherever AnalyzerMount was placed in the blueprint, which is where the
	 *  device used to pop up. Off by default: that framing was set for a device floating on its own, and
	 *  with a hand holding the bottom of it the readout has to sit lower and closer.
	 */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold")
	bool bRaisedHoldFromMount = false;

	/** Seconds to bring the analyzer up, and to take it down again */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold", meta = (ClampMin = "0.05"))
	float AnalyzerRaiseTime = 0.35f;

	/**
	 *  How far the lowered analyzer follows the view up and down, in degrees. A hand at the chest goes
	 *  some of the way with a glance up or down and no further — following it all the way would swing
	 *  it into the face looking up and into the belly looking down.
	 */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold", meta = (ClampMin = "0.0", ClampMax = "89.0"))
	float LoweredHoldPitchLimit = 35.0f;

	/**
	 *  Degrees the fingers close by at the knuckle (X), the middle joint (Y) and the tip (Z), from the
	 *  skeleton's reference pose. The held hand no longer takes its finger pose from the walk or the
	 *  stand clip, so this is the whole of its shape and it stays put while walking.
	 */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold")
	FVector AnalyzerFingerCurl = FVector(60.0, 15.0, 0.0);

	/**
	 *  A turn of the thumb's root joint from its reference pose, to lay the thumb across the front of the
	 *  case just under the buttons, its tip below the left one, clear of the screen and the labels.
	 */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold")
	FRotator AnalyzerThumbTurn = FRotator(-40.0, 15.0, -50.0);

	/** Degrees the thumb's two outer joints bend by, from the reference pose: enough to rest the pad on the case */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold")
	FVector2D AnalyzerThumbCurl = FVector2D(20.0, 20.0);

	/**
	 *  The thumb pressing the left button, the screen's. A small turn up from its rest: the pad comes
	 *  down on the middle of the button.
	 */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold")
	FAnalyzerButtonPress AnalyzerScreenPress;

	/**
	 *  The thumb pressing the right button, the lamp's. That one is close to the hand, so the thumb
	 *  folds back on itself to reach it.
	 */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold")
	FAnalyzerButtonPress AnalyzerLightPress;

	/** Seconds from the thumb leaving its rest to its landing on the button, which is when the button works */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold", meta = (ClampMin = "0.02"))
	float AnalyzerPressReachTime = 0.14f;

	/** Seconds the thumb stays down on the button */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold", meta = (ClampMin = "0.0"))
	float AnalyzerPressHoldTime = 0.06f;

	/** Seconds the thumb takes to go back to its rest */
	UPROPERTY(EditAnywhere, Category="Analyzer|Hold", meta = (ClampMin = "0.02"))
	float AnalyzerPressReturnTime = 0.16f;

public:

	/** Constructor */
	AHorror_GameCharacter();	

protected:

	/** Initialize input action bindings */
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

protected:

	/** Called for movement input */
	void Move(const FInputActionValue& Value);

	/** Called for looking input */
	void Look(const FInputActionValue& Value);

public:

	/** Handles move inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoMove(float Right, float Forward);

	/** Handles look inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoLook(float Yaw, float Pitch);

	/** The old jump press, from controls or UI interfaces: crouches or stands, as the crouch key does */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpStart();

	/** The old jump release. Does nothing: the crouch is a toggle. */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpEnd();

	/** Duck down if standing, stand back up if ducked down. Seated, it does nothing. */
	UFUNCTION(BlueprintCallable, Category="Input")
	void ToggleCrouch();

	/** True while the player has chosen to stay ducked down */
	UFUNCTION(BlueprintPure, Category="Input")
	bool IsCrouchHeld() const { return bCrouchHeld; }

	/** A low passage letting go of the player only stands them up if they did not duck down themselves */
	virtual void UnCrouch(bool bClientSimulation = false) override;

	/** Raised whenever the frequency moves, however it moved. Hook it up in the blueprint. */
	UPROPERTY(BlueprintAssignable, Category="Analyzer")
	FAnalyzerFrequencyChanged OnFrequencyChanged;

	/** Raises the analyzer if it is lowered, lowers it if it is raised */
	UFUNCTION(BlueprintCallable, Category="Analyzer")
	void ToggleAnalyzer();

	/** True while the analyzer screen is on show */
	UFUNCTION(BlueprintPure, Category="Analyzer")
	bool IsAnalyzerRaised() const;

	/**
	 *  Press the analyzer's left button, the screen's. Held in hand, the thumb goes and presses it and
	 *  the screen goes on or off as it lands.
	 */
	UFUNCTION(BlueprintCallable, Category="Analyzer")
	void ToggleAnalyzerScreen();

	/** Press the analyzer's right button, the lamp's, the same way */
	UFUNCTION(BlueprintCallable, Category="Analyzer")
	void ToggleAnalyzerLight();

	/** The master frequency as the screen is currently reading it */
	UFUNCTION(BlueprintPure, Category="Analyzer")
	float GetFrequency() const { return Frequency; }

	/** Move the master frequency, and update the screen if it is raised */
	UFUNCTION(BlueprintCallable, Category="Analyzer")
	void SetFrequency(float NewFrequency);

	/** The analyzer being carried, or null if the mount has no analyzer on it */
	UFUNCTION(BlueprintPure, Category="Analyzer")
	AAnalyzerDevice* GetAnalyzer() const { return Analyzer; }

	/**
	 *  Sit in a seat, the way a passenger rides in a car: bolted to it with the body in Pose, the arms let
	 *  ArmsDown of the way down off the wheel the pose holds, unable to walk, and the view at the head.
	 *  Looking round still works, and turns with the seat, so the view keeps facing up the road through
	 *  a bend. The analyzer stays in hand.
	 */
	UFUNCTION(BlueprintCallable, Category="Seat")
	void SitIn(USceneComponent* Seat, UAnimSequenceBase* Pose, float ArmsDown);

	/** Get out of the seat and stand at Where, walking again */
	UFUNCTION(BlueprintCallable, Category="Seat")
	void StandUp(const FTransform& Where);

	UFUNCTION(BlueprintPure, Category="Seat")
	bool IsSeated() const { return SeatedIn.IsValid(); }

	/** The visible body the player sees of themselves: the one the analyzer is held in */
	USkeletalMeshComponent* GetBodyMesh() const { return HoldingBody.IsValid() ? HoldingBody.Get() : GetMesh(); }

	/** Where the view sits from the head bone while seated, in the body's frame: forward, right, up */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Seat")
	FVector SeatedEyeOffset = FVector(8.0f, 0.0f, 3.0f);

	/** Furthest the view may turn from the way the seat faces, in degrees either side */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Seat", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float SeatedLookLimit = 120.0f;

protected:

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;

private:

	/** Where the camera sits on the capsule when standing, taken at begin play so the blueprint's value wins */
	FVector CameraRestLocation = FVector::ZeroVector;

	/** Height the camera is currently held above its rest, easing towards CrouchEyeTarget */
	float CrouchEyeOffset = 0.0f;

	/** Height the camera should settle at above its rest: zero standing, the part of the drop not taken when crouched */
	float CrouchEyeTarget = 0.0f;

	/** How far the capsule dropped on the last crouch, so the eye's dip below standing can be worked out */
	float CrouchHeightAdjust = 0.0f;

	/** The player pressed to duck down and has not pressed to stand up again */
	bool bCrouchHeld = false;

	/** The walking paces the blueprint gave, before any stair slows them */
	float BaseWalkSpeed = 0.0f;
	float BaseCrouchSpeed = 0.0f;

	/** Ground covered and height changed over the last moment, fading, to tell a stair from a floor */
	float RecentRun = 0.0f;
	float RecentRise = 0.0f;
	FVector LastStepLocation = FVector::ZeroVector;

	/** 0 on the flat, 1 on a stair; eased, so the pace does not jolt on the first and last step */
	float StairBlend = 0.0f;
	bool bOnStair = false;

	/** Slow the walk on stairs */
	void UpdateStairPace(float DeltaSeconds);

	/** How far below standing the eye is right now, in centimetres */
	float GetCrouchDip() const;

	/** The body holding the analyzer, once it has been handed over; empty while it hangs off the view */
	TWeakObjectPtr<USkeletalMeshComponent> HoldingBody;

	/** Centimetres a second the body's walk clip covers at its own pace, measured off its root */
	float BodyWalkClipSpeed = 0.0f;

	/** How far up the analyzer is: 0 down, 1 in front of the face */
	float AnalyzerRaise = 0.0f;

	/** Where the analyzer is headed: up or down */
	bool bAnalyzerWanted = false;

	/** The button the thumb is pressing, if any */
	EAnalyzerButton PressingButton = EAnalyzerButton::None;

	/** A press asked for while the thumb was busy with another: it goes next, so a quick double tap counts twice */
	EAnalyzerButton NextButton = EAnalyzerButton::None;

	/** Seconds into the press under way */
	float PressClock = 0.0f;

	/** Whether the thumb has landed on the button yet in the press under way, and so whether the button has worked */
	bool bPressLanded = false;

	/** The seat being sat in; empty when standing */
	TWeakObjectPtr<USceneComponent> SeatedIn;

	/** The seat's heading last frame, so the view can be turned with it */
	float LastSeatYaw = 0.0f;

	/** Keep the view at the head and turned with the seat */
	void UpdateSeated();

	/** Give the body its walk and stand, and move the analyzer from the view into its right hand */
	void SetUpHeldAnalyzer();

	/** Walk the legs at the pace the capsule is going, and bend the right arm onto the analyzer's hold */
	void UpdateHeldAnalyzer(float DeltaSeconds);

	/** Send the thumb to a button, or work the button straight away if no hand is holding the device */
	void PressAnalyzerButton(EAnalyzerButton Button);

	/** Move the thumb on through the press under way, working the button as it lands. Leaves the thumb's pose this frame. */
	void UpdateAnalyzerPress(float DeltaSeconds, FRotator& OutThumbTurn, FVector2D& OutThumbCurl);

	/** What a button does: the screen's switches the screen, the lamp's the lamp */
	void WorkAnalyzerButton(EAnalyzerButton Button);

public:

	/** Returns FirstPersonCamera subobject **/
	FORCEINLINE class UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }
};

