// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MainMenuGameMode.generated.h"

class UMainMenuWidget;

/**
 *  Game mode for the title screen level. Nobody to walk around as: it puts the menu up, and the menu
 *  does the rest, including leaving.
 */
UCLASS()
class HORROR_GAME_API AMainMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:

	AMainMenuGameMode();

protected:

	/** The menu to show. Meant to be a widget blueprint of UMainMenuWidget, which carries the art and the font. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Main Menu")
	TSubclassOf<UMainMenuWidget> MenuWidgetClass;

	virtual void BeginPlay() override;

private:

	UPROPERTY(Transient)
	TObjectPtr<UMainMenuWidget> MenuWidget;
};
