// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "HorrorGameUserSettings.generated.h"

/**
 *  The engine's settings object, plus the two things it has no slot for: how loud the game is, and
 *  how fast the mouse turns the head.
 *
 *  Kept in GameUserSettings.ini next to resolution and quality, so the one SaveSettings the settings
 *  screen already calls covers these as well.
 *
 *  The engine only makes one of these when DefaultEngine.ini names it (GameUserSettingsClassName).
 *  Without that line Get() comes back null, and everything that reads it falls back to defaults.
 */
UCLASS(config = GameUserSettings, configdonotcheckdefaults)
class HORROR_GAME_API UHorrorGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:

	/** The settings object, or null when the engine was not told to make this class */
	static UHorrorGameUserSettings* Get();

	/** What look input is multiplied by. 1 when there is no settings object, so the camera never stops. */
	static float GetMouseSensitivityOrDefault();

	/** 0 to 1 */
	UFUNCTION(BlueprintPure, Category="Settings")
	float GetMasterVolume() const { return MasterVolume; }

	/** Takes effect on the next ApplyAudio */
	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetMasterVolume(float Value);

	UFUNCTION(BlueprintPure, Category="Settings")
	float GetMouseSensitivity() const { return MouseSensitivity; }

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetMouseSensitivity(float Value);

	/**
	 *  Push the volume to the audio device the given world plays through.
	 *
	 *  With no world it goes to the main device, except in the editor: there the main device is the
	 *  editor's own, and turning that down would outlive the play session.
	 */
	void ApplyAudio(const UObject* WorldContextObject = nullptr) const;

	virtual void ApplyNonResolutionSettings() override;
	virtual void SetToDefaults() override;

	static constexpr float MinMouseSensitivity = 0.2f;
	static constexpr float MaxMouseSensitivity = 3.0f;

protected:

	UPROPERTY(config)
	float MasterVolume = 1.0f;

	UPROPERTY(config)
	float MouseSensitivity = 1.0f;
};
