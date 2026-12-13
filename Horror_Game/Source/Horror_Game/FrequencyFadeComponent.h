// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FrequencyFadeComponent.generated.h"

class AHorror_GameCharacter;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;

/**
 *  Shows more of whatever it is on the lower the analyzer reads.
 *
 *  The master frequency is how deep into the house the player has got, so a ghost glimpsed on the
 *  first floor is a smear and the one in the cellar is all there. While it is not all there, the
 *  actor's meshes are drawn in translucent stand-ins (FadeMaterial, or one per material in
 *  FadeMaterialFor), their opacity parameter following the frequency. Once it is, the meshes go back
 *  to their own materials and it is drawn solid, with depth and in reflections, neither of which
 *  translucency gets. Works on any actor: a blueprint, or a mesh placed straight into a level.
 *
 *  An actor that is only meant to be seen in mirrors is left alone: translucency does not reflect,
 *  so fading it would only make it vanish.
 */
UCLASS(ClassGroup=(Horror), meta=(BlueprintSpawnableComponent))
class HORROR_GAME_API UFrequencyFadeComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UFrequencyFadeComponent();

	/** Translucent stand-in for the actor's own materials, with a scalar opacity parameter, for every slot not listed in FadeMaterialFor */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fade")
	TObjectPtr<UMaterialInterface> FadeMaterial;

	/**
	 *  Stand-ins for particular materials, for a mesh whose slots each look different: listed against the
	 *  material it replaces, typically a translucent child instance of it, so it keeps its textures. A slot
	 *  whose material is in neither this nor FadeMaterial stays as it is.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fade")
	TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInterface>> FadeMaterialFor;

	/** The scalar parameter the stand-ins take their opacity from */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fade")
	FName OpacityParameter = TEXT("Opacity");

	/** At this frequency and above it is as faint as it gets */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fade", meta = (ClampMin = "0.0"))
	float FaintFrequency = 72.0f;

	/** At this frequency and below it is fully there */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fade", meta = (ClampMin = "0.0"))
	float SolidFrequency = 19.0f;

	/** How much of it shows at FaintFrequency, 0 to 1 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fade", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FaintOpacity = 0.1f;

	/**
	 *  The shape of the way from faint to solid. 1 is even all the way down; above 1 it stays faint for
	 *  longer and firms up late, which keeps the upper floors to glimpses.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fade", meta = (ClampMin = "0.1"))
	float Exponent = 1.5f;

	/** How quickly it follows a change of reading while on show, in opacity per second. Hidden, it changes at once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fade", meta = (ClampMin = "0.0"))
	float FollowRate = 0.5f;

	/** How much of it is showing now, 0 to 1 */
	UFUNCTION(BlueprintPure, Category="Fade")
	float GetOpacity() const { return Opacity; }

	/** How much of it a reading of this frequency shows */
	UFUNCTION(BlueprintPure, Category="Fade")
	float OpacityAt(float Frequency) const;

protected:

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:

	UFUNCTION()
	void HandleFrequencyChanged(float NewFrequency, float OldFrequency);

	/** Find the played character and start listening to it; false if there is none yet */
	bool ListenToPlayer();

	/** Put the right materials on and the current opacity into them */
	void Apply();

	TWeakObjectPtr<AHorror_GameCharacter> Player;

	/** One live instance per stand-in, shared by the slots that use it, since they all fade together */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> FadeInstances;

	/** Every material slot that fades, what was in it to begin with, and what it wears while faded */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMeshComponent>> SlotMeshes;

	TArray<int32> SlotIndices;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> SlotOriginals;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> SlotFades;

	float Opacity = 1.0f;
	float TargetOpacity = 1.0f;

	/** Whether the slots are wearing their stand-ins rather than their own materials */
	bool bWearingFade = false;
};
