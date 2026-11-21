// Copyright Epic Games, Inc. All Rights Reserved.

#include "AnalyzerDevice.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "AnalyzerScreenWidget.h"

AAnalyzerDevice::AAnalyzerDevice()
{
	PrimaryActorTick.bCanEverTick = false;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCastShadow(false);
	SetRootComponent(Body);

	Screen = CreateDefaultSubobject<UWidgetComponent>(TEXT("Screen"));
	Screen->SetupAttachment(Body);
	Screen->SetWidgetSpace(EWidgetSpace::World);
	Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Screen->SetCastShadow(false);
	Screen->SetTwoSided(true);
	// The screen draws unlit, so a tint above 1 makes it glow like a backlit LCD.
	// At 1 it was barely readable in the dark house.
	Screen->SetTintColorAndOpacity(FLinearColor(5.0f, 5.0f, 5.0f, 1.0f));

	Labels = CreateDefaultSubobject<UWidgetComponent>(TEXT("Labels"));
	Labels->SetupAttachment(Body);
	Labels->SetWidgetSpace(EWidgetSpace::World);
	Labels->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Labels->SetCastShadow(false);
	Labels->SetTwoSided(true);

	Glow = CreateDefaultSubobject<USpotLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Body);
	Glow->SetMobility(EComponentMobility::Movable);
	// Candelas rather than the unitless scale, so widening the cone spreads the light it already has
	// instead of quietly making more of it, and so the number in the header means something
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	// The one light the player carries is worth its shadows: what it does not reach stays unlit
	Glow->SetCastShadows(true);
	Glow->SetVisibility(false);
}

void AAnalyzerDevice::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	ApplyLayout();
}

void AAnalyzerDevice::BeginPlay()
{
	Super::BeginPlay();

	// Lowered until a carrier raises it. This is a fact about play rather than about the device,
	// so it is not in the constructor: the editor has to show the thing in order to place it.
	SetRaised(false);

	// The screen is built lazily, so its state has to be pushed once it exists rather than assumed
	PushPowerState();
}

void AAnalyzerDevice::ApplyLayout()
{
	Body->SetRelativeScale3D(FVector(BodyScale));

	// The offset is authored against the unscaled mesh, so it rides the mesh's own scale
	Screen->SetRelativeLocation(ScreenOffset);
	Screen->SetRelativeRotation(ScreenRotation);

	// Draw size is in widget pixels, so ask for ten per centimetre and scale the plane back down
	Screen->SetDrawSize(ScreenSize * 10.0f);
	Screen->SetRelativeScale3D(FVector(0.1f));

	Labels->SetRelativeLocation(LabelsOffset);
	Labels->SetRelativeRotation(LabelsRotation);
	Labels->SetDrawSize(LabelsSize * 10.0f);
	Labels->SetRelativeScale3D(FVector(0.1f));

	// The glow is authored in mesh space like everything else, but its reach is a distance in the
	// world, so it has to be divided back out of the mesh's own scale to mean what it says
	Glow->SetRelativeLocation(GlowOffset);
	Glow->SetRelativeRotation(GlowRotation);
	Glow->SetAttenuationRadius(GlowReach / FMath::Max(BodyScale, KINDA_SMALL_NUMBER));
	// Re-stated here because a blueprint built on this class carries its own copy of the component,
	// and one saved before the switch to candelas would otherwise keep reading the number the old way
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetIntensity(GlowIntensity);
	Glow->SetLightColor(GlowColor);
	Glow->SetOuterConeAngle(GlowAngle);
	Glow->SetInnerConeAngle(GlowAngle * 0.35f);
}

void AAnalyzerDevice::SetRaised(bool bRaised)
{
	bIsRaised = bRaised;
	SetActorHiddenInGame(bHideWhenLowered && !bRaised);

	// Hiding the actor stops the mesh drawing but a light goes on lighting, so it is put out here
	// rather than left to shine out of a device that is supposedly in somebody's pocket — or, held,
	// out of one that is down at the carrier's side
	PushPowerState();
}

bool AAnalyzerDevice::IsRaised() const
{
	return bIsRaised;
}

UAnalyzerScreenWidget* AAnalyzerDevice::GetScreen() const
{
	return Cast<UAnalyzerScreenWidget>(Screen->GetUserWidgetObject());
}

void AAnalyzerDevice::ShowFrequency(float NewFrequency)
{
	if (UAnalyzerScreenWidget* Readout = GetScreen())
	{
		Readout->SetFrequency(NewFrequency);
	}
}

void AAnalyzerDevice::PushPowerState()
{
	if (UAnalyzerScreenWidget* Readout = GetScreen())
	{
		Readout->SetPowered(bPowered);
		Readout->SetScanning(bScanning);
	}

	// The lamp has its own switch, but a device in a pocket lights nothing: lowering it takes the
	// light away with it, which is the cost of putting the thing away to run.
	if (Glow)
	{
		Glow->SetVisibility(bLightOn && IsRaised());
	}
}

void AAnalyzerDevice::SetPowered(bool bOn)
{
	bPowered = bOn;

	// The screen reads the moment it is on and stops the moment it is off: one button, one state
	bScanning = bPowered;

	PushPowerState();
}

void AAnalyzerDevice::TogglePower()
{
	SetPowered(!bPowered);
}

void AAnalyzerDevice::SetLight(bool bOn)
{
	bLightOn = bOn;
	PushPowerState();
}

void AAnalyzerDevice::ToggleLight()
{
	SetLight(!bLightOn);
}

void AAnalyzerDevice::SetScanning(bool bOn)
{
	bScanning = bOn && bPowered;
	PushPowerState();
}

void AAnalyzerDevice::ToggleScan()
{
	SetScanning(!bScanning);
}
