// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NpcPath.generated.h"

class USplineComponent;

/**
 *  One leg of a walk, and nothing else.
 *
 *  A scene in the house is a conversation followed by the group moving somewhere, and the somewhere
 *  is this: a spline standing on its own in the level, drawn along the floor of the route it covers.
 *  It is deliberately not a component of whoever walks it — a path carried by its own traveller
 *  moves whenever the traveller moves, so the traveller drags the route along and never arrives.
 *
 *  One per walker per leg. Two people crossing the same room want two paths, laid a stride apart,
 *  because a single shared spline would stand them inside one another.
 */
UCLASS()
class HORROR_GAME_API ANpcPath : public AActor
{
	GENERATED_BODY()

public:

	ANpcPath();

	/** The route. Its points are the walk; drag them in the viewport to change where the leg goes. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Path")
	TObjectPtr<USplineComponent> Spline;
};
