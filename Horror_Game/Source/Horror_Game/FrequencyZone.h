// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FrequencyZone.generated.h"

class UBoxComponent;
class ADialogueSequence;

/**
 *  A space that carries a frequency.
 *
 *  Walking in drops the player's analyzer to this zone's value, which is how the level itself
 *  drives the master frequency timeline: further in and further down means lower.
 */
UCLASS()
class HORROR_GAME_API AFrequencyZone : public AActor
{
	GENERATED_BODY()

public:

	AFrequencyZone();

	/**
	 *  Frequency the analyzer reads while the player is inside this zone.
	 *
	 *  This is all a zone says. What the reading is then called and what colour the screen turns is
	 *  the screen's own scale, so a zone cannot claim the house is calm while reading 20.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Frequency", meta = (ClampMin = "0.0"))
	float ZoneFrequency = 96.0f;

	/**
	 *  A conversation to start on entering, if the reading dropping here is something the group
	 *  should remark on. Set per instance, because which words go with which place is level writing.
	 *
	 *  Starting it here rather than on a timer is what keeps the line honest: they say the reading
	 *  fell because it just fell, in the spot where it falls.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Frequency")
	TObjectPtr<ADialogueSequence> StartDialogue;

	/** Fire only the first time. Walking back through a zone should not replay the scene. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Frequency")
	bool bOnce = true;

	/**
	 *  Whether the zone is listening from the start.
	 *
	 *  The route through a house doubles back: the foot of the stairs is walked past on the way up
	 *  long before it is the place everyone regroups at. A zone belonging to the later visit is left
	 *  asleep and woken by the scene before it, so the earlier pass through the same doorway is
	 *  simply not it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Frequency")
	bool bStartArmed = true;

	/** Start listening. Anyone already standing inside counts, so arming a zone underfoot works. */
	UFUNCTION(BlueprintCallable, Category="Frequency")
	void Arm();

	/** Stop listening, without forgetting whether it has already fired */
	UFUNCTION(BlueprintCallable, Category="Frequency")
	void Disarm() { bArmed = false; }

	UFUNCTION(BlueprintPure, Category="Frequency")
	bool IsArmed() const { return bArmed; }

protected:

	/** The volume the player has to enter */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UBoxComponent> Volume;

	virtual void BeginPlay() override;

	UFUNCTION()
	void OnPlayerEntered(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

private:

	/** Hand the reading to this actor, if it turns out to be the player */
	void Apply(AActor* Other);

	/** Pick up anyone who was already standing inside when play began */
	void CatchOccupants();

	/** Whether this zone has already had its moment */
	bool bFired = false;

	/** Whether it is listening at all */
	bool bArmed = true;
};
