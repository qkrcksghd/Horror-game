// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LevelTransitionZone.generated.h"

class UBoxComponent;

/** What the player has to do to the zone to move the game on */
UENUM(BlueprintType)
enum class ELevelTransitionTrigger : uint8
{
	/** Step into it: arriving somewhere */
	Enter,

	/** Be inside it, then come out: leaving somewhere, such as the house */
	Leave,
};

/**
 *  Where one level of the story hands over to the next.
 *
 *  The game is played across separate levels — Beginning, Play, Ending — and the player crosses from one
 *  to the next by walking: up to the house, then back out of it. One of these sits on that line. When the
 *  player crosses it the screen fades to black, the next level becomes the checkpoint "continue" reopens,
 *  and the next level opens.
 *
 *  The area is the Volume box plus any ExtraAreas. A building is rarely one box: the house has a bay window
 *  standing out of its front wall, and a box big enough to take that in would also take in half the porch.
 *  The player counts as inside while in any of them, so walking from one into the next is not leaving.
 */
UCLASS()
class HORROR_GAME_API ALevelTransitionZone : public AActor
{
	GENERATED_BODY()

public:

	ALevelTransitionZone();

	/** The level to open */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition")
	TSoftObjectPtr<UWorld> NextLevel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition")
	ELevelTransitionTrigger Trigger = ELevelTransitionTrigger::Enter;

	/** Seconds to fade to black before the next level opens, and to fade back in once it has */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition", meta = (ClampMin = "0.0"))
	float FadeTime = 1.0f;

	/** Make the next level the one "continue" on the main menu reopens */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition")
	bool bSaveCheckpoint = true;

	/**
	 *  More of the area, as boxes in this actor's own space. The player is inside while in the Volume or in
	 *  any of these.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition")
	TArray<FBox> ExtraAreas;

	/**
	 *  Whether crossing the zone does anything from the start.
	 *
	 *  Off for a way out that only opens once the story there is over: stepping back out onto the porch
	 *  halfway through the house is just stepping out, not the ending. The scene that closes this part
	 *  of the story calls Arm (a dialogue sequence lists the zone under TransitionsOnFinish).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition")
	bool bStartArmed = true;

	/**
	 *  The others, who have to have got where they are walking before the game moves on. The next level
	 *  starts everyone where the walk ends — the friends at the porch — so going while they are still on
	 *  the way would have them jump there in the dark. Crossing early waits for the last of them to stop
	 *  at the end of their path, then goes, if the player is still across by then.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Transition")
	TArray<TObjectPtr<class ASplineFollower>> WaitFor;

	/**
	 *  Seconds the player is kept waiting on WaitFor at most, should one of them never get there,
	 *  rather than leave them stuck in front of the house.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition", meta = (ClampMin = "0.0"))
	float MaxWait = 30.0f;

	/** Let crossing the zone move the game on from now. Already inside a zone to be entered goes at once. */
	UFUNCTION(BlueprintCallable, Category="Transition")
	void Arm();

	UFUNCTION(BlueprintPure, Category="Transition")
	bool IsArmed() const { return bArmed; }

	/** Move the game on now, as if the player had crossed the zone */
	UFUNCTION(BlueprintCallable, Category="Transition")
	void Go();

	UFUNCTION(BlueprintPure, Category="Transition")
	bool HasGone() const { return bGone; }

protected:

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UBoxComponent> Volume;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnEnter(AActor* OverlappedActor, AActor* OtherActor);

	UFUNCTION()
	void OnLeave(AActor* OverlappedActor, AActor* OtherActor);

private:

	/** Give each of ExtraAreas a box of its own, so the overlaps take them in */
	void BuildExtraAreas();

	void OpenNextLevel();

	/** The player has done what moves the game on: go, or wait for WaitFor to get there first */
	void TryGo();

	/** Whether everyone in WaitFor is standing at the end of their path */
	bool AreOthersThere() const;

	/** While waiting on WaitFor: go once they are there, or stop waiting if the player has gone back */
	void CheckWaiting();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoxComponent>> ExtraBoxes;

	/** Kept up to date while disarmed too, so arming while the player is inside still knows it */
	bool bPlayerInside = false;
	bool bArmed = false;
	bool bGone = false;

	/** Left a zone to be left while WaitFor were still on their way: goes once they arrive */
	bool bLeftEarly = false;

	/** Game time the player first had to wait on WaitFor, or below zero while not waiting */
	float WaitingSince = -1.0f;

	FTimerHandle OpenTimer;
	FTimerHandle WaitTimer;
};
