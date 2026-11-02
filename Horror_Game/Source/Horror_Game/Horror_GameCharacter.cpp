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
#include "AnalyzerDevice.h"
#include "Horror_Game.h"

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
}

void AHorror_GameCharacter::BeginPlay()
{
	Super::BeginPlay();

	CameraRestLocation = FirstPersonCamera->GetRelativeLocation();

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
}

void AHorror_GameCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);

	// The capsule, and the camera with it, has just dropped by ScaledHalfHeightAdjust. Hold the view
	// where it was and let it sink only as far as a duck of the head.
	CrouchEyeOffset += ScaledHalfHeightAdjust;
	CrouchEyeTarget = FMath::Max(ScaledHalfHeightAdjust - MaxCrouchDip, 0.0f);
}

void AHorror_GameCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);

	// Standing back up lifts the capsule; hold the view down and let it rise
	CrouchEyeOffset -= ScaledHalfHeightAdjust;
	CrouchEyeTarget = 0.0f;
}

void AHorror_GameCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!FMath::IsNearlyEqual(CrouchEyeOffset, CrouchEyeTarget, 0.01f))
	{
		CrouchEyeOffset = FMath::FInterpTo(CrouchEyeOffset, CrouchEyeTarget, DeltaSeconds, CrouchEaseSpeed);
		FirstPersonCamera->SetRelativeLocation(CameraRestLocation + FVector(0.0f, 0.0f, CrouchEyeOffset));
	}
}

void AHorror_GameCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent)) {
		
		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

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
		// add yaw and pitch input to controller
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void AHorror_GameCharacter::DoJumpStart()
{
	// signal the character to jump
	Jump();
}

void AHorror_GameCharacter::DoJumpEnd()
{
	// signal the character to stop jumping
	StopJumping();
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

	if (bRaise)
	{
		// The frequency kept running while the analyzer was lowered, so open on the current value
		Analyzer->ShowFrequency(Frequency);
	}
}

void AHorror_GameCharacter::ToggleAnalyzerScreen()
{
	// The buttons are on the front of the device, so they are only in reach while it is up
	if (Analyzer && Analyzer->IsRaised())
	{
		Analyzer->TogglePower();
	}
}

void AHorror_GameCharacter::ToggleAnalyzerLight()
{
	if (Analyzer && Analyzer->IsRaised())
	{
		Analyzer->ToggleLight();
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
