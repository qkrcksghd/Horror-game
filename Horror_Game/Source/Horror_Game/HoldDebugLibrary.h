// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HoldDebugLibrary.generated.h"

class USkinnedMeshComponent;

/**
 *  Tools for checking by numbers how a hand sits on what it holds, rather than by eye from one angle.
 *
 *  A hand that goes through the analyzer is easy to see and hard to measure: the bones say where the
 *  fingers are, not where their skin is. These skin the mesh on the CPU as it is posed this frame and
 *  report the actual surface. Editor only — a packaged game keeps no CPU copy of the vertices.
 */
UCLASS()
class HORROR_GAME_API UHoldDebugLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:

	/**
	 *  Write every vertex of Mesh, as posed this frame, that lies within Margin of a box to a CSV file:
	 *  its position in the box's frame (x, y, z), the bone that moves it most, and the mesh's name.
	 *
	 *  BoxFrame is the box's frame in the world, BoxMin and BoxMax its corners in that frame. Appends
	 *  when bAppend, so several meshes (a body and its sleeves) can go in one file.
	 *
	 *  @return how many vertices were written, or -1 when the mesh has no CPU data to read.
	 */
	UFUNCTION(BlueprintCallable, Category="Debug|Hold")
	static int32 ExportSkinNearBox(USkinnedMeshComponent* Mesh, const FTransform& BoxFrame, FVector BoxMin, FVector BoxMax,
		float Margin, const FString& FilePath, bool bAppend);
};
