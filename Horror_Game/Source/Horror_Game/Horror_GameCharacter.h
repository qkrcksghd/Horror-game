// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "Horror_GameCharacter.generated.h"

class UCameraComponent;
class UChildActorComponent;
class UInputAction;
class AAnalyzerDevice;
struct FInputActionValue;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

/** Fired whenever the master frequency moves, so a blueprint can react to it without any code */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FAnalyzerFrequencyChanged, float, NewFrequency, float, OldFrequency);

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
	 *  It hangs off the camera so it stays in view however the body happens to be animating. Once
	 *  there is a hold pose it can move to a hand socket instead; only the attachment changes.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UChildActorComponent> AnalyzerMount;

	/** The analyzer being carried: the mount's child actor, picked up at begin play */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Analyzer", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AAnalyzerDevice> Analyzer;

protected:

	/** Jump Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* JumpAction;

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
	float MaxCrouchDip = 12.0f;

	/** How quickly the view settles after ducking or standing up. Higher is snappier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta = (ClampMin = "0.1"))
	float CrouchEaseSpeed = 6.0f;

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

	/** Handles jump pressed inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpStart();

	/** Handles jump pressed inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpEnd();

	/** Raised whenever the frequency moves, however it moved. Hook it up in the blueprint. */
	UPROPERTY(BlueprintAssignable, Category="Analyzer")
	FAnalyzerFrequencyChanged OnFrequencyChanged;

	/** Raises the analyzer if it is lowered, lowers it if it is raised */
	UFUNCTION(BlueprintCallable, Category="Analyzer")
	void ToggleAnalyzer();

	/** True while the analyzer screen is on show */
	UFUNCTION(BlueprintPure, Category="Analyzer")
	bool IsAnalyzerRaised() const;

	/** Press the analyzer's left button: the screen */
	UFUNCTION(BlueprintCallable, Category="Analyzer")
	void ToggleAnalyzerScreen();

	/** Press the analyzer's right button: the lamp */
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

public:

	/** Returns FirstPersonCamera subobject **/
	FORCEINLINE class UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }
};

