// Copyright Epic Games, Inc. All Rights Reserved.

#include "MainMenuGameMode.h"
#include "MainMenuWidget.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Horror_Game.h"

AMainMenuGameMode::AMainMenuGameMode()
{
	// The screen is a painting with a menu on it; there is nothing to possess
	DefaultPawnClass = nullptr;
	bStartPlayersAsSpectators = true;
	PlayerControllerClass = APlayerController::StaticClass();

	MenuWidgetClass = UMainMenuWidget::StaticClass();
}

void AMainMenuGameMode::BeginPlay()
{
	Super::BeginPlay();

	APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();

	if (!PlayerController || !MenuWidgetClass)
	{
		UE_LOG(LogHorror_Game, Error, TEXT("Main menu: no local player controller or no menu widget class, so no menu."));
		return;
	}

	MenuWidget = CreateWidget<UMainMenuWidget>(PlayerController, MenuWidgetClass);

	if (MenuWidget)
	{
		MenuWidget->AddToViewport(0);
	}
}
