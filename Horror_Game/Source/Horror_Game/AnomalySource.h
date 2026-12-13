// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AnomalySource.generated.h"

class ADialogueSequence;
class USoundBase;
class USphereComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FAnomalyFound);

/**
 *  Something in a room the analyzer can pick up, and the player has to find.
 *
 *  Arriving somewhere used to be enough to move the story on. Where one of these sits, the group
 *  arrives and stops, and it is the player who has to go looking: with the screen on, the device
 *  starts pinging as the source comes into range, faster the closer it is and the more squarely it
 *  is faced. Brought up and held on the spot, it settles, the source counts as found, and the scene
 *  that was waiting on it plays.
 *
 *  Nothing is shown in the world. The source is only ever a reading, which is the point: the room
 *  looks like a room, and only the instrument says otherwise.
 */
UCLASS()
class HORROR_GAME_API AAnomalySource : public AActor
{
	GENERATED_BODY()

public:

	AAnomalySource();

	/** How far off the device starts to hear it, in centimetres */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anomaly", meta = (ClampMin = "100.0"))
	float DetectRange = 900.0f;

	/** How close the device has to be held for it to settle on the source, from the player's eyes */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anomaly", meta = (ClampMin = "30.0"))
	float FindRange = 230.0f;

	/** How squarely it has to be faced to settle, in degrees off the line of sight */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anomaly", meta = (ClampMin = "5.0", ClampMax = "90.0"))
	float FindAngle = 25.0f;

	/** Seconds of holding the device on it before it counts as found. Looking away loses it again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anomaly", meta = (ClampMin = "0.1"))
	float HoldTime = 1.5f;

	/** Listening from the start. Usually left off and woken by the scene that arrives in the room. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anomaly")
	bool bStartArmed = false;

	/**
	 *  Start listening once this scene has had its last line: the group walks in, says something is
	 *  here, and from then on it is the player's to find. Waiting for the scene keeps the search from
	 *  being over before anyone has said there is anything to look for.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Anomaly")
	TObjectPtr<ADialogueSequence> ArmAfter;

	/** Played as it starts listening: someone telling the player to get the device out and look */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Anomaly")
	TObjectPtr<ADialogueSequence> PromptDialogue;

	/** The scene to play once it is found */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Anomaly")
	TObjectPtr<ADialogueSequence> FoundDialogue;

	/**
	 *  A nudge, played once if the player has been looking for HintDelay seconds without finding it.
	 *  Optional: a companion pointing at the screen, or at the right corner of the room.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Anomaly")
	TObjectPtr<ADialogueSequence> HintDialogue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anomaly", meta = (ClampMin = "0.0"))
	float HintDelay = 40.0f;

	/** Played as it is found, on top of the device's own response. Optional. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anomaly")
	TObjectPtr<USoundBase> FoundSound;

	/** A reading the analyzer drops to as it is found. Zero leaves the reading where the room put it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anomaly", meta = (ClampMin = "0.0"))
	float FoundFrequency = 0.0f;

	/** Start listening. Has no effect once found. */
	UFUNCTION(BlueprintCallable, Category="Anomaly")
	void Arm();

	UFUNCTION(BlueprintPure, Category="Anomaly")
	bool IsArmed() const { return bArmed; }

	UFUNCTION(BlueprintPure, Category="Anomaly")
	bool IsFound() const { return bFound; }

	/** How strongly it read on the last tick, 0 to 1 */
	UFUNCTION(BlueprintPure, Category="Anomaly")
	float GetSignal() const { return Signal; }

	/** How far the device had settled on it on the last tick, 0 to 1 */
	UFUNCTION(BlueprintPure, Category="Anomaly")
	float GetLock() const { return Lock; }

	/** Count it as found now, as if the player had pinned it down */
	UFUNCTION(BlueprintCallable, Category="Anomaly")
	void Find();

	UPROPERTY(BlueprintAssignable, Category="Anomaly")
	FAnomalyFound OnFound;

protected:

	/** Where the source is. The spheres only show its two ranges while placing it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USphereComponent> FindSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USphereComponent> DetectSphere;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION()
	void OnArmAfterFinished();

private:

	bool bArmed = false;
	bool bFound = false;
	bool bHinted = false;
	float Signal = 0.0f;
	float Lock = 0.0f;
	float ArmedFor = 0.0f;
};
