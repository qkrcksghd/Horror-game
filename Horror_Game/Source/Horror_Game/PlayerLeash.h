// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PlayerLeash.generated.h"

class ADialogueSequence;
class USubtitleWidget;

/**
 *  Keeps the player with the group.
 *
 *  Wander off and the story waits: a scene that is playing holds before its next line until the player
 *  is back (see ADialogueSequence::bWaitForPlayer), and whoever of the group is nearest calls out —
 *  "scared? come over here" — every few seconds until they are.
 *
 *  What counts as wandered off depends on what the group is doing. Walking somewhere, they may be some
 *  way ahead round a corner, so only a long way off counts. Standing still — talking, or waiting at the
 *  next spot — the player is meant to be with them, so being out of sight of all of them a few steps
 *  away counts too: that is how shutting a door on a scene and walking off is caught.
 *
 *  One per level, in the levels where the group walks about. Without one nothing waits for anyone.
 */
UCLASS()
class HORROR_GAME_API APlayerLeash : public AActor
{
	GENERATED_BODY()

public:

	APlayerLeash();

	/** The people the player goes about with. One hidden by a scene does not count. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Leash")
	TArray<TObjectPtr<AActor>> Group;

	/** Further than this from every one of them, in centimetres, is always too far */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Leash", meta = (ClampMin = "100.0"))
	float Radius = 900.0f;

	/** While a scene plays or the group stands waiting: further than this with none of them in sight is too far */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Leash", meta = (ClampMin = "50.0"))
	float SightRadius = 380.0f;

	/** A difference in height counts this many times over: a floor up or down is further than it looks */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Leash", meta = (ClampMin = "1.0"))
	float HeightWeight = 2.0f;

	/** Seconds out of reach before the story waits, so a step out of a doorway and back is let go */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Leash", meta = (ClampMin = "0.0"))
	float Grace = 2.0f;

	/** Seconds between calls while the player stays away */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Leash", meta = (ClampMin = "1.0"))
	float CallEvery = 7.0f;

	/** Seconds a call stays up */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Leash", meta = (ClampMin = "0.5"))
	float CallHold = 2.6f;

	/** What the nearest of the group calls out, one picked at random each time */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Leash", meta = (MultiLine = "true"))
	TArray<FText> CallLines;

	/** Once any of these starts, the player is on their own for good: the chase out of the house */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Leash")
	TArray<TObjectPtr<ADialogueSequence>> ReleaseWhenPlaying;

	/** The band the calls are shown in, the same kind the scenes use */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Leash")
	TSubclassOf<USubtitleWidget> SubtitleClass;

	/** True once the player has been out of reach for longer than Grace */
	UFUNCTION(BlueprintPure, Category="Leash")
	bool IsPlayerAway() const { return bActive && AwayFor >= Grace; }

	/** Whether the leash in this world has the player wandered off. False in a world without one. */
	static bool IsPlayerAwayIn(const UObject* WorldContext);

protected:

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** Off for good once a ReleaseWhenPlaying scene starts */
	bool bActive = true;

	/** Seconds the player has been out of reach, back to zero the moment they are not */
	float AwayFor = 0.0f;

	/** Seconds since the last call */
	float SinceCall = 0.0f;

	/** Seconds the call on show has left */
	float CallLeft = 0.0f;

	int32 LastCall = INDEX_NONE;

	UPROPERTY(Transient)
	TObjectPtr<USubtitleWidget> Subtitle;

	/** Every scene in the level, to know whether one is talking or waiting */
	TArray<TWeakObjectPtr<ADialogueSequence>> Scenes;

	/** A scene is playing, talking or held */
	bool AnySceneRunning() const;

	/** A scene has a line up right now */
	bool AnySceneSpeaking() const;

	/** Whether a clear line runs from the eye to the member's head or chest */
	bool CanSee(const FVector& Eye, const AActor* Member, const AActor* Player) const;

	/** Have Member call the player over */
	void Call(AActor* Member);

	void ClearCall();
};
