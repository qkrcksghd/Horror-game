// Copyright Epic Games, Inc. All Rights Reserved.

#include "FrequencyZone.h"
#include "Components/BoxComponent.h"
#include "DialogueSequence.h"
#include "Engine/World.h"
#include "Horror_GameCharacter.h"
#include "TimerManager.h"

AFrequencyZone::AFrequencyZone()
{
	PrimaryActorTick.bCanEverTick = false;

	Volume = CreateDefaultSubobject<UBoxComponent>(TEXT("Volume"));
	Volume->SetBoxExtent(FVector(400.0f, 400.0f, 250.0f));
	Volume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Volume->SetCollisionObjectType(ECC_WorldStatic);
	Volume->SetCollisionResponseToAllChannels(ECR_Ignore);
	Volume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	SetRootComponent(Volume);
}

void AFrequencyZone::BeginPlay()
{
	Super::BeginPlay();

	Volume->OnComponentBeginOverlap.AddDynamic(this, &AFrequencyZone::OnPlayerEntered);
	bArmed = bStartArmed;

	// Entering only fires on crossing the edge, so someone who starts the level already inside a
	// zone would never be told. Checking has to wait a tick, because the player is spawned by the
	// game mode and does not exist yet while the level's own actors are beginning play.
	GetWorldTimerManager().SetTimerForNextTick(this, &AFrequencyZone::CatchOccupants);
}

void AFrequencyZone::Arm()
{
	bArmed = true;

	// Waking a zone the player is already standing in is the normal case, not the odd one: the group
	// regroups at the foot of the stairs, and the scene before it ends with them standing there.
	CatchOccupants();
}

void AFrequencyZone::CatchOccupants()
{
	TArray<AActor*> Inside;
	Volume->GetOverlappingActors(Inside, AHorror_GameCharacter::StaticClass());

	for (AActor* Occupant : Inside)
	{
		Apply(Occupant);
	}
}

void AFrequencyZone::Apply(AActor* Other)
{
	AHorror_GameCharacter* Character = Cast<AHorror_GameCharacter>(Other);
	if (!Character || !Character->IsPlayerControlled())
	{
		return;
	}

	if (!bArmed || (bOnce && bFired))
	{
		return;
	}
	bFired = true;

	// The reading moves first, so anything the conversation then says about it is already true
	Character->SetFrequency(ZoneFrequency);

	if (StartDialogue)
	{
		StartDialogue->Play();
	}
}

void AFrequencyZone::OnPlayerEntered(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	Apply(OtherActor);
}
