// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "HorrorSaveGame.generated.h"

/**
 *  Where the player got to. The main menu only offers "continue" while this slot exists, and then
 *  reopens LevelName.
 *
 *  Nothing writes it yet, because there are no checkpoints. Whatever adds them saves one of these
 *  to GetSlotName() and the menu needs no change.
 */
UCLASS()
class HORROR_GAME_API UHorrorSaveGame : public USaveGame
{
	GENERATED_BODY()

public:

	static FString GetSlotName() { return TEXT("Checkpoint"); }

	static constexpr int32 UserIndex = 0;

	/** Long package name of the level to reopen, such as /Game/Fab/Victorian_House/Maps/GB_Map */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category="Save")
	FString LevelName;

	/** When it was written */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category="Save")
	FDateTime SavedAt;
};
