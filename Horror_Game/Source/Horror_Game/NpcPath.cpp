// Copyright Epic Games, Inc. All Rights Reserved.

#include "NpcPath.h"
#include "Components/SplineComponent.h"

ANpcPath::ANpcPath()
{
	PrimaryActorTick.bCanEverTick = false;

	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	SetRootComponent(Spline);

	// A walk on a floor is a walk on a floor: curving the height between points would sink people
	// through the boards on the way from one to the next.
	Spline->SetClosedLoop(false);
}
