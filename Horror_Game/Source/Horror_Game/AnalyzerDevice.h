// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AnalyzerDevice.generated.h"

class UStaticMeshComponent;
class USoundBase;
class UWidgetComponent;
class USpotLightComponent;
class UAnalyzerScreenWidget;

/**
 *  The environment analyzer: the one tool the player has to read the world with.
 *
 *  It is an actor rather than a set of components on the character so that everything about the
 *  device — its mesh, its screen, its readout — lives in one blueprint, and so it can exist in the
 *  world on its own: sat on a desk, carried by another member of the club, put down. Where it sits
 *  while carried is the carrier's business, not the device's.
 */
UCLASS(Blueprintable)
class HORROR_GAME_API AAnalyzerDevice : public AActor
{
	GENERATED_BODY()

public:

	AAnalyzerDevice();

	/**
	 *  Bring the device up to be read, or take it down again. Its buttons and its lamp only work up.
	 *  Whether a lowered device also disappears is bHideWhenLowered's business.
	 */
	UFUNCTION(BlueprintCallable, Category="Analyzer")
	void SetRaised(bool bRaised);

	/**
	 *  Put the device out of sight when it is lowered, as if pocketed.
	 *
	 *  Right for a device that pops up in front of the view and nowhere else. A carrier that keeps it
	 *  in hand clears this, because then lowering it is a matter of where the hand is, not whether
	 *  the device exists.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer")
	bool bHideWhenLowered = true;

	UFUNCTION(BlueprintPure, Category="Analyzer")
	bool IsRaised() const;

	/** Put a frequency on the screen. The screen works out what to call it and what colour to be. */
	UFUNCTION(BlueprintCallable, Category="Analyzer")
	void ShowFrequency(float NewFrequency);

	/**
	 *  The left button: the screen. Off, it is dead glass; the device still exists and can still be
	 *  raised and lowered, it simply has nothing to say. On, it reads — there is no separate sweep to
	 *  start, because a meter that has to be asked twice is a meter nobody switches on in time.
	 */
	UFUNCTION(BlueprintCallable, Category="Analyzer|Power")
	void SetPowered(bool bOn);

	UFUNCTION(BlueprintCallable, Category="Analyzer|Power")
	void TogglePower();

	UFUNCTION(BlueprintPure, Category="Analyzer|Power")
	bool IsPowered() const { return bPowered; }

	/**
	 *  The right button: the lamp. The house has no power and nobody brought a torch, so the light
	 *  built into the analyzer is the only one there is. It has its own switch — the screen can be
	 *  dark with the lamp on, and lit with the lamp off — and it goes out with the device lowered.
	 */
	UFUNCTION(BlueprintCallable, Category="Analyzer|Power")
	void SetLight(bool bOn);

	UFUNCTION(BlueprintCallable, Category="Analyzer|Power")
	void ToggleLight();

	UFUNCTION(BlueprintPure, Category="Analyzer|Power")
	bool IsLightOn() const { return bLightOn; }

	/**
	 *  Whether the readout is live. It follows the screen switch, so this exists for a blueprint
	 *  that wants to freeze the sweep without putting the glass out.
	 */
	UFUNCTION(BlueprintCallable, Category="Analyzer|Power")
	void SetScanning(bool bOn);

	UFUNCTION(BlueprintCallable, Category="Analyzer|Power")
	void ToggleScan();

	UFUNCTION(BlueprintPure, Category="Analyzer|Power")
	bool IsScanning() const { return bScanning; }

	/**
	 *  The source mesh is a metre tall, so it needs taking down to something hand sized. This is a
	 *  correction to the mesh, not a choice, which is why it stays here while the hold does not.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Body", meta = (ClampMin = "0.01"))
	float BodyScale = 0.125f;

	/**
	 *  Where the readout sits, in the mesh's own unscaled space. The mesh is a metre tall with its
	 *  pivot on the bottom and its face on +Y, and the LCD recess in it runs X -10.8..18.2,
	 *  Z 62.5..82.3 — hence the off-centre X, which is where the panel's own centre line is.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Screen")
	FVector ScreenOffset = FVector(3.7f, 11.9f, 72.4f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Screen")
	FRotator ScreenRotation = FRotator(0.0f, 90.0f, 0.0f);

	/** Readout size in mesh-space centimetres: the LCD recess, filled edge to edge */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Screen")
	FVector2D ScreenSize = FVector2D(29.0f, 19.8f);

	/**
	 *  The button labels sit in the two recesses under the buttons. They are a widget rather than
	 *  part of the texture so they can be translated without reworking the mesh.
	 *
	 *  The recesses are centred on X -4.75 and 12.84 at Z 41.3, so the widget is centred between
	 *  them and made four half-cells wide: a two cell row then drops a label into each recess.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Labels")
	FVector LabelsOffset = FVector(4.0f, 11.9f, 41.3f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Labels")
	FRotator LabelsRotation = FRotator(0.0f, 90.0f, 0.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Labels")
	FVector2D LabelsSize = FVector2D(35.2f, 4.0f);

	/**
	 *  How far the lamp reaches, in centimetres.
	 *
	 *  Enough to make a room out and no more: at this range furniture becomes shapes and a doorway
	 *  becomes a doorway, while the corners stay somebody else's problem. It is a lamp bolted to an
	 *  instrument, not a torch anyone would choose, so it is cold and it is weak.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Glow", meta = (ClampMin = "50.0"))
	float GlowReach = 380.0f;

	/**
	 *  Candelas at the source. Raise it to see further into the room, not further down the hall.
	 *
	 *  Thirty is what a dark room takes to become a room: furniture reads as furniture and a doorway
	 *  reads as a doorway out to about three metres, and past that it is still the dark. It is a real
	 *  unit rather than the unitless scale, so it does not move when the cone angle does.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Glow", meta = (ClampMin = "0.0"))
	float GlowIntensity = 30.0f;

	/** How wide the beam is. Wide enough to light a room rather than a coin on its far wall. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Glow", meta = (ClampMin = "5.0", ClampMax = "80.0"))
	float GlowAngle = 52.0f;

	/**
	 *  Cold white with a shade of the moon in it, so what it lights sits inside the night outside
	 *  the windows rather than cutting a warm hole in it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Glow")
	FLinearColor GlowColor = FLinearColor(0.80f, 0.90f, 1.0f);

	/**
	 *  Where the lamp sits and which way it points, in the mesh's own unscaled space.
	 *
	 *  The screen faces the carrier, so the lamp has to face the other way — aimed at the carrier it
	 *  lights a face and leaves the room exactly as dark as it found it. It sits just off the back of
	 *  the case and looks slightly down, which is where a thing held at chest height points.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Glow")
	FVector GlowOffset = FVector(3.7f, -14.0f, 72.4f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Glow")
	FRotator GlowRotation = FRotator(-10.0f, -90.0f, 0.0f);

	/**
	 *  Something hidden nearby reporting how strongly it reads from here (0 to 1) and how far the
	 *  device has settled on it (0 to 1). Sources report every frame they are listening; the device
	 *  shows the strongest of them and pings for it, so two in range do not fight over the screen.
	 */
	UFUNCTION(BlueprintCallable, Category="Analyzer|Anomaly")
	void ReportAnomaly(float Signal, float Lock);

	/** A source has been pinned down: the screen says so and the pinging stops */
	UFUNCTION(BlueprintCallable, Category="Analyzer|Anomaly")
	void AnnounceAnomalyFound();

	/**
	 *  The ping a source in range makes, like a counter clicking. It comes faster the stronger the
	 *  signal, which is what lets the player find a source by ear with the device down at their side.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Anomaly")
	TObjectPtr<USoundBase> PingSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Anomaly", meta = (ClampMin = "0.0"))
	float PingVolume = 0.45f;

	/** Seconds between pings at the edge of a source's range */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Anomaly", meta = (ClampMin = "0.05"))
	float PingSlowest = 1.4f;

	/** Seconds between pings right on top of it */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Anomaly", meta = (ClampMin = "0.03"))
	float PingFastest = 0.11f;

	/** Re-seat the screen and labels on the mesh. Handy while dialling them in. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category="Analyzer")
	void ApplyLayout();

	/** The readout, or null before the screen has been built */
	UFUNCTION(BlueprintPure, Category="Analyzer")
	UAnalyzerScreenWidget* GetScreen() const;

protected:

	/** The device body */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> Body;

	/**
	 *  The readout. The mesh has a single material slot, so the screen cannot be one of its
	 *  materials; this plane is laid over the screen face instead.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UWidgetComponent> Screen;

	/** The printed labels under the two buttons */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UWidgetComponent> Labels;

	/**
	 *  The lamp on the back of the case.
	 *
	 *  The house has no power and nobody brought a torch, so this is the only light the player
	 *  carries. It has its own switch, the right button, and it goes out with the device lowered.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USpotLightComponent> Glow;

	/**
	 *  The device starts switched off, so the tutorial has something to switch on. This is the
	 *  device's own state rather than the screen's, because the buttons are on the device: the
	 *  screen only shows what the device is currently doing.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Analyzer|Power")
	bool bPowered = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Analyzer|Power")
	bool bScanning = false;

	/** The lamp's own switch, separate from the screen's */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Analyzer|Power")
	bool bLightOn = false;

	/** Up to be read, as opposed to merely visible: a device held at the hip is lowered but still there */
	bool bIsRaised = false;

	/** Send the current screen and lamp state to the screen and the lamp */
	void PushPowerState();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** The strongest report since the last tick, consumed and cleared there */
	float PendingSignal = 0.0f;
	float PendingLock = 0.0f;
	float UntilPing = 0.0f;

	/**
	 *  Lays the device out. This runs in the editor as well as on spawn, so the device draws itself
	 *  correctly in any viewport that previews it — which is what lets it be placed by eye from the
	 *  carrier's blueprint instead of by typing numbers.
	 */
	virtual void OnConstruction(const FTransform& Transform) override;
};
