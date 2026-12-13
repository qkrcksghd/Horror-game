// Copyright Epic Games, Inc. All Rights Reserved.

#include "FrequencyFadeComponent.h"
#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Horror_Game.h"
#include "Horror_GameCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SplineFollower.h"

/** Above this much showing it is drawn solid, in its own materials */
static constexpr float SolidAbove = 0.99f;

UFrequencyFadeComponent::UFrequencyFadeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

float UFrequencyFadeComponent::OpacityAt(float Frequency) const
{
	const float Span = FaintFrequency - SolidFrequency;
	const float Depth = Span > KINDA_SMALL_NUMBER
		? FMath::Clamp((FaintFrequency - Frequency) / Span, 0.0f, 1.0f)
		: (Frequency <= SolidFrequency ? 1.0f : 0.0f);
	return FMath::Lerp(FaintOpacity, 1.0f, FMath::Pow(Depth, Exponent));
}

void UFrequencyFadeComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	if ((!FadeMaterial && FadeMaterialFor.Num() == 0) || !Owner)
	{
		return;
	}

	// Seen only in mirrors: translucency is left out of reflections, so a faded one would not be seen at all
	if (const ASplineFollower* Apparition = Cast<ASplineFollower>(Owner); Apparition && Apparition->bOnlyInReflections)
	{
		return;
	}

	TMap<UMaterialInterface*, UMaterialInstanceDynamic*> InstanceOf;
	TInlineComponentArray<UMeshComponent*> Meshes(Owner);
	for (UMeshComponent* Mesh : Meshes)
	{
		for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
		{
			UMaterialInterface* Original = Mesh->GetMaterial(Index);
			const TObjectPtr<UMaterialInterface>* Listed = FadeMaterialFor.Find(Original);
			UMaterialInterface* StandIn = Listed ? Listed->Get() : FadeMaterial.Get();
			if (!StandIn)
			{
				continue;
			}

			UMaterialInstanceDynamic*& Instance = InstanceOf.FindOrAdd(StandIn);
			if (!Instance)
			{
				Instance = UMaterialInstanceDynamic::Create(StandIn, this);
				FadeInstances.Add(Instance);
			}

			SlotMeshes.Add(Mesh);
			SlotIndices.Add(Index);
			SlotOriginals.Add(Original);
			SlotFades.Add(Instance);
		}
	}

	if (SlotMeshes.Num() == 0)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s' has nothing to fade."), *GetNameSafe(Owner));
		return;
	}

	// The played character tends to arrive after the level's actors have begun: keep looking until it does
	if (!ListenToPlayer())
	{
		SetComponentTickEnabled(true);
	}
}

void UFrequencyFadeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AHorror_GameCharacter* Listened = Player.Get())
	{
		Listened->OnFrequencyChanged.RemoveDynamic(this, &UFrequencyFadeComponent::HandleFrequencyChanged);
	}
	Player.Reset();

	Super::EndPlay(EndPlayReason);
}

bool UFrequencyFadeComponent::ListenToPlayer()
{
	AHorror_GameCharacter* Character = Cast<AHorror_GameCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Character)
	{
		return false;
	}

	Player = Character;
	Character->OnFrequencyChanged.AddUniqueDynamic(this, &UFrequencyFadeComponent::HandleFrequencyChanged);

	// Start out as the reading already stands, rather than fading in from solid
	TargetOpacity = OpacityAt(Character->GetFrequency());
	Opacity = TargetOpacity;
	Apply();
	return true;
}

void UFrequencyFadeComponent::HandleFrequencyChanged(float NewFrequency, float OldFrequency)
{
	TargetOpacity = OpacityAt(NewFrequency);
	if (!FMath::IsNearlyEqual(TargetOpacity, Opacity))
	{
		SetComponentTickEnabled(true);
	}
}

void UFrequencyFadeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!Player.IsValid() && !ListenToPlayer())
	{
		return;
	}

	// Out of sight nobody sees it change, so there is no reason to keep the old look for the next sighting
	const AActor* Owner = GetOwner();
	Opacity = (Owner && Owner->IsHidden())
		? TargetOpacity
		: FMath::FInterpConstantTo(Opacity, TargetOpacity, DeltaTime, FollowRate);
	Apply();

	if (FMath::IsNearlyEqual(Opacity, TargetOpacity))
	{
		SetComponentTickEnabled(false);
	}
}

void UFrequencyFadeComponent::Apply()
{
	if (SlotMeshes.Num() == 0)
	{
		return;
	}

	const bool bWantFade = Opacity < SolidAbove;
	if (bWantFade != bWearingFade)
	{
		// Nanite draws only opaque and masked: a translucent material on a Nanite mesh falls back to the
		// plain mesh anyway, with a warning every time the proxy is rebuilt. Asking for the plain mesh
		// outright does the same without the warnings, and handing Nanite back once solid again.
		TSet<UStaticMeshComponent*> Statics;
		for (UMeshComponent* Mesh : SlotMeshes)
		{
			if (UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Mesh))
			{
				Statics.Add(Static);
			}
		}

		if (bWantFade)
		{
			for (UStaticMeshComponent* Static : Statics)
			{
				Static->SetForceDisableNanite(true);
			}
		}
		for (int32 Slot = 0; Slot < SlotMeshes.Num(); ++Slot)
		{
			if (UMeshComponent* Mesh = SlotMeshes[Slot])
			{
				Mesh->SetMaterial(SlotIndices[Slot], bWantFade ? static_cast<UMaterialInterface*>(SlotFades[Slot].Get()) : SlotOriginals[Slot].Get());
			}
		}
		if (!bWantFade)
		{
			for (UStaticMeshComponent* Static : Statics)
			{
				Static->SetForceDisableNanite(false);
			}
		}
		bWearingFade = bWantFade;
	}

	if (bWearingFade)
	{
		for (UMaterialInstanceDynamic* Instance : FadeInstances)
		{
			Instance->SetScalarParameterValue(OpacityParameter, Opacity);
		}
	}
}
