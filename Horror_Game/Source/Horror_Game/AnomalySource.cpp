// Copyright Epic Games, Inc. All Rights Reserved.

#include "AnomalySource.h"
#include "AnalyzerDevice.h"
#include "Camera/CameraComponent.h"
#include "Components/SphereComponent.h"
#include "DialogueSequence.h"
#include "Horror_Game.h"
#include "Horror_GameCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace
{
	/** A sphere that is only there to be seen while placing the source */
	USphereComponent* MakeRangeSphere(AActor* Owner, const TCHAR* Name, const FColor& Color)
	{
		USphereComponent* Sphere = Owner->CreateDefaultSubobject<USphereComponent>(Name);
		Sphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Sphere->SetGenerateOverlapEvents(false);
		Sphere->SetCanEverAffectNavigation(false);
		Sphere->SetHiddenInGame(true);
		Sphere->ShapeColor = Color;
		return Sphere;
	}
}

AAnomalySource::AAnomalySource()
{
	// Asleep until armed; a source nobody is looking for yet costs nothing
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	FindSphere = MakeRangeSphere(this, TEXT("FindRange"), FColor(255, 80, 60));
	FindSphere->SetupAttachment(Root);

	DetectSphere = MakeRangeSphere(this, TEXT("DetectRange"), FColor(255, 200, 60));
	DetectSphere->SetupAttachment(Root);
}

void AAnomalySource::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	FindSphere->SetSphereRadius(FindRange);
	DetectSphere->SetSphereRadius(DetectRange);
}

void AAnomalySource::BeginPlay()
{
	Super::BeginPlay();

	if (ArmAfter)
	{
		ArmAfter->OnDialogueFinished.AddDynamic(this, &AAnomalySource::OnArmAfterFinished);
	}

	if (bStartArmed)
	{
		Arm();
	}
}

void AAnomalySource::OnArmAfterFinished()
{
	Arm();
}

void AAnomalySource::Arm()
{
	if (bFound || bArmed)
	{
		return;
	}

	bArmed = true;
	ArmedFor = 0.0f;
	Lock = 0.0f;
	SetActorTickEnabled(true);
	UE_LOG(LogHorror_Game, Log, TEXT("Anomaly '%s' is listening."), *GetNameSafe(this));

	if (PromptDialogue)
	{
		PromptDialogue->Play();
	}
}

void AAnomalySource::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bArmed || bFound)
	{
		return;
	}

	ArmedFor += DeltaSeconds;

	AHorror_GameCharacter* Player = Cast<AHorror_GameCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	AAnalyzerDevice* Device = Player ? Player->GetAnalyzer() : nullptr;
	if (!Device)
	{
		return;
	}

	// Measured from the eyes along the view, which is where a raised device is pointing
	const UCameraComponent* Camera = Player->GetFirstPersonCamera();
	const FVector Eye = Camera ? Camera->GetComponentLocation() : Player->GetPawnViewLocation();
	const FVector Forward = Camera ? Camera->GetForwardVector() : Player->GetControlRotation().Vector();

	const FVector ToSource = GetActorLocation() - Eye;
	const float Distance = ToSource.Size();
	const float Facing = FVector::DotProduct(Forward, ToSource.GetSafeNormal());

	// Nearness does most of the work and facing the rest, so turning on the spot sweeps the signal
	// up and down: that is how the player gets a direction out of a single number
	const float Near = 1.0f - FMath::Clamp((Distance - FindRange) / FMath::Max(DetectRange - FindRange, 1.0f), 0.0f, 1.0f);
	const bool bListening = Device->IsScanning();
	Signal = bListening ? FMath::Pow(Near, 1.5f) * (0.35f + 0.65f * FMath::Square(FMath::Max(Facing, 0.0f))) : 0.0f;

	// Settling on it takes the device up and pointed at it from close by. Held at the side it can
	// still be heard, which is how the player gets near; it cannot be pinned down that way.
	const bool bOnTarget = bListening && Player->IsAnalyzerRaised() && Distance <= FindRange
		&& Facing >= FMath::Cos(FMath::DegreesToRadians(FindAngle));

	const float Rate = 1.0f / FMath::Max(HoldTime, 0.1f);
	Lock = bOnTarget ? Lock + DeltaSeconds * Rate : FMath::Max(Lock - DeltaSeconds * Rate * 2.0f, 0.0f);

	Device->ReportAnomaly(Signal, FMath::Min(Lock, 1.0f));

	if (Lock >= 1.0f)
	{
		Find();
		return;
	}

	// Somebody says something if the player has been at it a while, once
	if (!bHinted && HintDialogue && HintDelay > 0.0f && ArmedFor >= HintDelay && !HintDialogue->IsPlaying()
		&& !(PromptDialogue && PromptDialogue->IsPlaying()))
	{
		bHinted = true;
		HintDialogue->Play();
	}
}

void AAnomalySource::Find()
{
	if (bFound)
	{
		return;
	}

	bFound = true;
	bArmed = false;
	Lock = 1.0f;
	SetActorTickEnabled(false);
	UE_LOG(LogHorror_Game, Log, TEXT("Anomaly '%s' found."), *GetNameSafe(this));

	AHorror_GameCharacter* Player = Cast<AHorror_GameCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (Player)
	{
		if (AAnalyzerDevice* Device = Player->GetAnalyzer())
		{
			Device->AnnounceAnomalyFound();
		}

		if (FoundFrequency > 0.0f)
		{
			Player->SetFrequency(FoundFrequency);
		}
	}

	if (FoundSound)
	{
		UGameplayStatics::PlaySound2D(this, FoundSound);
	}

	// The prompt and the nudge are moot now, and two conversations at once is one too many
	for (ADialogueSequence* Aside : { PromptDialogue.Get(), HintDialogue.Get() })
	{
		if (Aside && Aside->IsPlaying())
		{
			Aside->Stop();
		}
	}

	if (FoundDialogue)
	{
		FoundDialogue->Play();
	}

	OnFound.Broadcast();
}
