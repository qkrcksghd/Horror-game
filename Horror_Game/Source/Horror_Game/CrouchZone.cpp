// Copyright Epic Games, Inc. All Rights Reserved.

#include "CrouchZone.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Character.h"

namespace
{
	/** The player's own character, or null for anyone else walking through */
	ACharacter* AsPlayer(AActor* Actor)
	{
		ACharacter* Character = Cast<ACharacter>(Actor);
		return (Character && Character->IsPlayerControlled()) ? Character : nullptr;
	}
}

ACrouchZone::ACrouchZone()
{
	PrimaryActorTick.bCanEverTick = false;

	Volume = CreateDefaultSubobject<UBoxComponent>(TEXT("Volume"));
	Volume->SetBoxExtent(FVector(60.0f, 160.0f, 260.0f));
	Volume->SetCollisionProfileName(TEXT("Trigger"));
	Volume->SetGenerateOverlapEvents(true);
	SetRootComponent(Volume);
}

void ACrouchZone::BeginPlay()
{
	Super::BeginPlay();

	Volume->OnComponentBeginOverlap.AddDynamic(this, &ACrouchZone::OnEnter);
	Volume->OnComponentEndOverlap.AddDynamic(this, &ACrouchZone::OnLeave);

	// Anyone already standing in it at the start never gets an "enter"
	TArray<AActor*> Inside;
	Volume->GetOverlappingActors(Inside, ACharacter::StaticClass());
	for (AActor* Actor : Inside)
	{
		if (ACharacter* Player = AsPlayer(Actor))
		{
			Player->Crouch();
		}
	}
}

void ACrouchZone::OnEnter(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (ACharacter* Player = AsPlayer(OtherActor))
	{
		Player->Crouch();
	}
}

void ACrouchZone::OnLeave(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex)
{
	// Only asks to stand. Movement keeps them down until there is actually room overhead.
	if (ACharacter* Player = AsPlayer(OtherActor))
	{
		Player->UnCrouch();
	}
}
