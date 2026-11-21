// Copyright Epic Games, Inc. All Rights Reserved.

#include "HorrorGameUserSettings.h"
#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

UHorrorGameUserSettings* UHorrorGameUserSettings::Get()
{
	return GEngine ? Cast<UHorrorGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

float UHorrorGameUserSettings::GetMouseSensitivityOrDefault()
{
	const UHorrorGameUserSettings* Settings = Get();
	return Settings ? Settings->MouseSensitivity : 1.0f;
}

void UHorrorGameUserSettings::SetMasterVolume(float Value)
{
	MasterVolume = FMath::Clamp(Value, 0.0f, 1.0f);
}

void UHorrorGameUserSettings::SetMouseSensitivity(float Value)
{
	MouseSensitivity = FMath::Clamp(Value, MinMouseSensitivity, MaxMouseSensitivity);
}

void UHorrorGameUserSettings::ApplyAudio(const UObject* WorldContextObject) const
{
	if (!GEngine)
	{
		return;
	}

	FAudioDeviceHandle Device;

	if (const UWorld* World = WorldContextObject ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr)
	{
		Device = World->GetAudioDevice();
	}
	else if (!GIsEditor)
	{
		Device = GEngine->GetMainAudioDevice();
	}

	if (Device)
	{
		Device->SetTransientPrimaryVolume(MasterVolume);
	}
}

void UHorrorGameUserSettings::ApplyNonResolutionSettings()
{
	Super::ApplyNonResolutionSettings();

	ApplyAudio();
}

void UHorrorGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();

	MasterVolume = 1.0f;
	MouseSensitivity = 1.0f;
}
