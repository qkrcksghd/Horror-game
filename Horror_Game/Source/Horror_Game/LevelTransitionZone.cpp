// Copyright Epic Games, Inc. All Rights Reserved.

#include "LevelTransitionZone.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Horror_Game.h"
#include "HorrorSaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "SplineFollower.h"
#include "TimerManager.h"

namespace
{
	/** The player's own pawn, or null for anything else passing through */
	APawn* PlayerPawnOf(AActor* Actor)
	{
		APawn* Pawn = Cast<APawn>(Actor);
		return (Pawn && Pawn->IsPlayerControlled()) ? Pawn : nullptr;
	}

	void SetUpTransitionArea(UBoxComponent* Box)
	{
		Box->SetCollisionProfileName(TEXT("Trigger"));
		Box->SetGenerateOverlapEvents(true);
		Box->SetCanEverAffectNavigation(false);
		Box->SetHiddenInGame(true);
		Box->ShapeColor = FColor(80, 200, 255);
	}
}

ALevelTransitionZone::ALevelTransitionZone()
{
	PrimaryActorTick.bCanEverTick = false;

	Volume = CreateDefaultSubobject<UBoxComponent>(TEXT("Volume"));
	Volume->SetBoxExtent(FVector(300.0f, 300.0f, 300.0f));
	SetUpTransitionArea(Volume);
	SetRootComponent(Volume);
}

void ALevelTransitionZone::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// So the whole area can be seen while placing it
	BuildExtraAreas();
}

void ALevelTransitionZone::BuildExtraAreas()
{
	for (UBoxComponent* Old : ExtraBoxes)
	{
		if (IsValid(Old))
		{
			Old->DestroyComponent();
		}
	}
	ExtraBoxes.Reset();

	for (const FBox& Area : ExtraAreas)
	{
		if (!Area.IsValid)
		{
			continue;
		}

		// Transient: rebuilt from ExtraAreas whenever the actor is built or starts play, never saved
		UBoxComponent* Box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
		Box->SetupAttachment(Volume);
		Box->SetRelativeLocation(Area.GetCenter());
		Box->SetBoxExtent(Area.GetExtent());
		SetUpTransitionArea(Box);
		Box->RegisterComponent();
		ExtraBoxes.Add(Box);
	}
}

void ALevelTransitionZone::BeginPlay()
{
	Super::BeginPlay();

	BuildExtraAreas();

	// Something may have armed it already, before play reached this actor
	bArmed = bArmed || bStartArmed;

	// Starting the level already inside brings no "enter". For a zone to be left that still counts as
	// being inside; a zone to be walked into waits for the player to step out and come back in, since
	// starting somewhere is not arriving there. Read quietly, before anything is listening.
	UpdateOverlaps(false);
	if (APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (APawn* Pawn = Controller->GetPawn())
		{
			bPlayerInside = IsOverlappingActor(Pawn);
		}
	}

	OnActorBeginOverlap.AddDynamic(this, &ALevelTransitionZone::OnEnter);
	OnActorEndOverlap.AddDynamic(this, &ALevelTransitionZone::OnLeave);
}

void ALevelTransitionZone::OnEnter(AActor* OverlappedActor, AActor* OtherActor)
{
	if (!PlayerPawnOf(OtherActor))
	{
		return;
	}

	bPlayerInside = true;

	if (bArmed && Trigger == ELevelTransitionTrigger::Enter)
	{
		TryGo();
	}
}

void ALevelTransitionZone::OnLeave(AActor* OverlappedActor, AActor* OtherActor)
{
	// Only once the player is out of every part of the area: crossing from one box into the next
	// does not come here at all
	if (!PlayerPawnOf(OtherActor))
	{
		return;
	}

	const bool bWasInside = bPlayerInside;
	bPlayerInside = false;

	if (bArmed && Trigger == ELevelTransitionTrigger::Leave && bWasInside)
	{
		bLeftEarly = true;
		TryGo();
	}
}

void ALevelTransitionZone::Arm()
{
	if (bArmed)
	{
		return;
	}

	bArmed = true;
	UE_LOG(LogHorror_Game, Log, TEXT("'%s' armed (player %s)."), *GetNameSafe(this), bPlayerInside ? TEXT("inside") : TEXT("outside"));

	// A way out the player is already standing in would never see them arrive
	if (Trigger == ELevelTransitionTrigger::Enter && bPlayerInside)
	{
		TryGo();
	}
}

bool ALevelTransitionZone::AreOthersThere() const
{
	for (const ASplineFollower* Other : WaitFor)
	{
		if (Other && !Other->HasArrived())
		{
			return false;
		}
	}
	return true;
}

void ALevelTransitionZone::TryGo()
{
	if (bGone)
	{
		return;
	}

	if (AreOthersThere())
	{
		GetWorldTimerManager().ClearTimer(WaitTimer);
		Go();
		return;
	}

	// Someone is still on the way. Look again every so often rather than tick for the rare case.
	if (WaitingSince < 0.0f)
	{
		WaitingSince = GetWorld()->GetTimeSeconds();
		UE_LOG(LogHorror_Game, Log, TEXT("'%s' crossed; waiting for the others to get there."), *GetNameSafe(this));
	}
	if (!GetWorldTimerManager().IsTimerActive(WaitTimer))
	{
		GetWorldTimerManager().SetTimer(WaitTimer, this, &ALevelTransitionZone::CheckWaiting, 0.2f, true);
	}
}

void ALevelTransitionZone::CheckWaiting()
{
	// Walked back out of a zone to be entered (or back into one to be left): nothing to go for now,
	// and crossing again starts the wait afresh
	const bool bStillWanted = bArmed && !bGone && (Trigger == ELevelTransitionTrigger::Enter ? bPlayerInside : (bLeftEarly && !bPlayerInside));
	if (!bStillWanted)
	{
		GetWorldTimerManager().ClearTimer(WaitTimer);
		WaitingSince = -1.0f;
		bLeftEarly = false;
		return;
	}

	const bool bTooLong = MaxWait > 0.0f && GetWorld()->GetTimeSeconds() - WaitingSince >= MaxWait;
	if (AreOthersThere() || bTooLong)
	{
		if (bTooLong)
		{
			UE_LOG(LogHorror_Game, Warning, TEXT("'%s' gave up waiting for the others after %.0f s."), *GetNameSafe(this), MaxWait);
		}
		GetWorldTimerManager().ClearTimer(WaitTimer);
		Go();
	}
}

void ALevelTransitionZone::Go()
{
	if (bGone)
	{
		return;
	}

	if (NextLevel.IsNull())
	{
		UE_LOG(LogHorror_Game, Error, TEXT("'%s' was crossed but has no NextLevel to open."), *GetNameSafe(this));
		return;
	}

	bGone = true;

	// Saved first, so quitting during the fade still lands the player on the far side
	if (bSaveCheckpoint)
	{
		if (UHorrorSaveGame* Save = Cast<UHorrorSaveGame>(UGameplayStatics::CreateSaveGameObject(UHorrorSaveGame::StaticClass())))
		{
			Save->LevelName = NextLevel.ToSoftObjectPath().GetLongPackageName();
			Save->SavedAt = FDateTime::Now();
			UGameplayStatics::SaveGameToSlot(Save, UHorrorSaveGame::GetSlotName(), UHorrorSaveGame::UserIndex);
		}
	}

	// The player stops where they are and the screen goes dark. Walking on through the fade would carry
	// them somewhere the next level does not start them.
	if (APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0))
	{
		Controller->SetIgnoreMoveInput(true);
		Controller->SetIgnoreLookInput(true);

		if (Controller->PlayerCameraManager && FadeTime > 0.0f)
		{
			Controller->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, FadeTime, FLinearColor::Black, false, true);
		}
	}

	if (FadeTime > 0.0f)
	{
		GetWorldTimerManager().SetTimer(OpenTimer, this, &ALevelTransitionZone::OpenNextLevel, FadeTime, false);
	}
	else
	{
		OpenNextLevel();
	}
}

void ALevelTransitionZone::OpenNextLevel()
{
	// The next level fades back in from the same black; the player controller reads this on arrival
	const FString Options = FadeTime > 0.0f ? FString::Printf(TEXT("FadeIn=%.2f"), FadeTime) : FString();
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, NextLevel, true, Options);
}
