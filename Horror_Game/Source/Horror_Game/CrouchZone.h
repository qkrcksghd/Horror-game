// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CrouchZone.generated.h"

class UBoxComponent;

/**
 *  A low passage the player ducks through without being asked to.
 *
 *  Anywhere the headroom is less than a person — the hatch at the top of the attic stair — the player
 *  crouches on the way in and stands up again once there is room. There is no crouch button, so
 *  without one of these a low passage is simply a wall.
 */
UCLASS()
class HORROR_GAME_API ACrouchZone : public AActor
{
	GENERATED_BODY()

public:

	ACrouchZone();

protected:

	/** Where the ceiling is too low to stand. Cover the whole climb, not just the tight spot, so nobody stands up mid-stair. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UBoxComponent> Volume;

	virtual void BeginPlay() override;

	UFUNCTION()
	void OnEnter(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnLeave(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);
};
