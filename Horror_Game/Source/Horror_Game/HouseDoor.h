// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "DialogueSequence.h"
#include "HouseDoor.generated.h"

class UBoxComponent;
class USkipPromptWidget;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FHouseDoorEvent);

/**
 *  A door of the house that swings on its hinge instead of being walked through.
 *
 *  The leaves are the door meshes already standing in the doorway; this turns them about the hinge edge
 *  it finds from their bounds, so the house keeps its own art. The player opens and shuts it with the use
 *  key while facing it; the group open it on their way through; and a scene can open or shut it on a
 *  line, for whatever goes through a door that is not one of them.
 *
 *  A door can also hold a beat of the story: kept shut to the player until a scene has had its say, and
 *  playing the next scene the moment it is opened. That is how "let me open the door" waits for the
 *  player to actually open it.
 */
UCLASS()
class HORROR_GAME_API AHouseDoor : public AActor
{
	GENERATED_BODY()

public:

	AHouseDoor();

	/** The door meshes in the doorway: one, or two for a pair. Anything attached to them turns with them. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Door")
	TArray<TObjectPtr<AActor>> Leaves;

	/** Knobs and the like that are separate actors: carried round with the leaf they sit on */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Door")
	TArray<TObjectPtr<AActor>> Fittings;

	/**
	 *  Hinge on the other edge. A pair hinges on its outer edges; a single leaf on the edge nearest its
	 *  pivot, which is wrong for a mesh whose pivot sits in its middle or on the knob side.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
	bool bFlipHinge = false;

	/** How far it swings open, in degrees */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door", meta = (ClampMin = "10.0", ClampMax = "170.0"))
	float OpenAngle = 95.0f;

	/** Seconds to swing open, and to swing shut */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door", meta = (ClampMin = "0.05"))
	float OpenTime = 1.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door", meta = (ClampMin = "0.05"))
	float CloseTime = 0.7f;

	/**
	 *  Swing away from whoever opens it, the way a door is pushed. Off: always the way SwingSign says,
	 *  for a door that only opens into its room.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
	bool bSwingAwayFromOpener = true;

	/**
	 *  Which side it swings to when nobody in particular opens it (a scene cue), or always with
	 *  bSwingAwayFromOpener off: 1 to the side DoorwayNormal points to, -1 to the other.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
	float SwingSign = 1.0f;

	/** Start out open, as some doors of an abandoned house are */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
	bool bStartOpen = false;

	/** Keep the player from walking through it while it is shut, if the leaves do not already */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
	bool bBlockWhenShut = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Sound")
	TObjectPtr<USoundBase> OpenSound;

	/** Played as it comes to, at the end of the swing */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Sound")
	TObjectPtr<USoundBase> CloseSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Sound", meta = (ClampMin = "0.0"))
	float OpenVolume = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Sound", meta = (ClampMin = "0.1"))
	float OpenPitch = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Sound", meta = (ClampMin = "0.0"))
	float CloseVolume = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Sound", meta = (ClampMin = "0.1"))
	float ClosePitch = 1.7f;

	/** How near the player's eyes must be to what they are looking at in the doorway, in centimetres */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Use", meta = (ClampMin = "10.0"))
	float UseRange = 220.0f;

	/** How squarely they must be looking at it, in degrees off the doorway */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Use", meta = (ClampMin = "1.0", ClampMax = "90.0"))
	float UseAngle = 30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Use")
	TArray<FKey> UseKeys;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Use")
	FText OpenPrompt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Use")
	FText ClosePrompt;

	/** The group open it as they come through: a walker whose heading crosses the doorway within this many centimetres. Zero: never. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Use", meta = (ClampMin = "0.0"))
	float WalkerOpenRadius = 350.0f;

	/** Kept shut to the player and to the group until this scene has had its say. A scene cue still opens it. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Door|Story")
	TObjectPtr<ADialogueSequence> UnlockAfter;

	/**
	 *  Give way as UnlockAfter's last line goes up, rather than once its time is out: when that line is
	 *  "let me open it", the player reaches for the key as they read it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Story")
	bool bUnlockOnLastLine = true;

	/** Played the first time it is opened once unlocked: the scene on the other side of it */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Door|Story")
	TObjectPtr<ADialogueSequence> PlayWhenOpened;

	/** Raised each time it starts to open */
	UPROPERTY(BlueprintAssignable, Category="Door")
	FHouseDoorEvent OnOpened;

	/** Swing it open, away from Opener if given. Opens even a locked door, for a scene cue; the lock stays. */
	UFUNCTION(BlueprintCallable, Category="Door")
	void Open(AActor* Opener = nullptr);

	UFUNCTION(BlueprintCallable, Category="Door")
	void Close();

	/**
	 *  What pressing the use key does when it is this door the player is facing: open it, shut it, or
	 *  rattle it if it is locked. False, doing nothing, when they are not facing it from near enough.
	 */
	UFUNCTION(BlueprintCallable, Category="Door|Use")
	bool PlayerUse();

	/** Open or on its way open */
	UFUNCTION(BlueprintPure, Category="Door")
	bool IsOpen() const { return bWantOpen; }

	/** 0 shut to 1 fully open */
	UFUNCTION(BlueprintPure, Category="Door")
	float GetOpenness() const { return Openness; }

	UFUNCTION(BlueprintPure, Category="Door")
	bool IsLocked() const { return bLocked; }

	UFUNCTION(BlueprintCallable, Category="Door")
	void Unlock();

	/**
	 *  Kept as it is while a scene plays behind it: the player can neither shut it on the group nor open
	 *  it to walk off. Counted, so two scenes holding it both have to let go. A scene cue still swings it.
	 */
	UFUNCTION(BlueprintCallable, Category="Door|Story")
	void HoldForScene(bool bHold);

	UFUNCTION(BlueprintPure, Category="Door|Story")
	bool IsHeldForScene() const { return SceneHolds > 0; }

	/** Whether the player could use it from where they stand and where they are looking */
	UFUNCTION(BlueprintPure, Category="Door|Use")
	bool IsPlayerFacing() const;

	/** The middle of the doorway as it stands shut */
	UFUNCTION(BlueprintPure, Category="Door")
	FVector GetDoorwayCenter() const { return DoorwayCenter; }

	/** Square to the doorway: across the threshold, flat */
	UFUNCTION(BlueprintPure, Category="Door")
	FVector GetDoorwayNormal() const { return DoorwayNormal; }

	virtual void Tick(float DeltaSeconds) override;

protected:

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	struct FLeaf
	{
		TWeakObjectPtr<AActor> Actor;
		FVector ShutLocation = FVector::ZeroVector;
		FQuat ShutRotation = FQuat::Identity;
		FVector Hinge = FVector::ZeroVector;
		FVector Middle = FVector::ZeroVector;

		/** Which way of turning about the up axis carries it to the DoorwayNormal side */
		float Sign = 1.0f;

		/** Hinge to the far edge, flat */
		float Width = 80.0f;
	};

	TArray<FLeaf> LeafStates;
	bool bSetUp = false;

	/** The group, gathered once everything has begun play, and where each was last frame */
	TArray<TWeakObjectPtr<class ASplineFollower>> Walkers;
	TArray<FVector> WalkerLast;
	bool bWalkersFound = false;

	FVector DoorwayCenter = FVector::ZeroVector;
	FVector DoorwayNormal = FVector::ForwardVector;
	FVector DoorwayAcross = FVector::RightVector;
	float DoorwayHalfWidth = 50.0f;
	float DoorwayBottom = 0.0f;
	float DoorwayTop = 200.0f;

	/** 0 shut, 1 open; where it is going, and to which side */
	float Openness = 0.0f;
	bool bWantOpen = false;
	float Side = 1.0f;

	bool bLocked = false;
	bool bStoryPlayed = false;
	int32 SceneHolds = 0;
	float RattleLeft = 0.0f;
	bool bUseKeyWasDown = false;

	UPROPERTY(Transient)
	TObjectPtr<USkipPromptWidget> UseNote;

	float UseNoteAlpha = 0.0f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoxComponent>> AddedBlockers;

	void SetUpLeaves();
	void PoseLeaves();
	void ChooseSide(const AActor* Opener);

	/**
	 *  How far off the player's view the doorway is, in degrees with distance as a tie-break, if they are
	 *  near enough and nothing stands between; negative if they cannot use it.
	 */
	float PlayerFocusScore() const;

	/** This is the door the player is facing, of all of them */
	bool IsPlayersChoice() const;

	/** The player is standing in the doorway, where a shutting leaf would go through them */
	bool IsPlayerInDoorway() const;

	void UpdatePlayer(float DeltaSeconds);
	void UpdateWalkers();
	void StartStory();

	UFUNCTION()
	void OnUnlockSceneFinished();

	UFUNCTION()
	void OnUnlockSceneLine(const FDialogueLine& Line, int32 Index);
};
