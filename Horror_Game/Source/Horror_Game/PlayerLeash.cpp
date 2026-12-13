// Copyright Epic Games, Inc. All Rights Reserved.

#include "PlayerLeash.h"
#include "DialogueSequence.h"
#include "FaceExpressionComponent.h"
#include "Horror_Game.h"
#include "Horror_GameCharacter.h"
#include "SplineFollower.h"
#include "SubtitleWidget.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"

APlayerLeash::APlayerLeash()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the walkers have moved and the scenes have counted down, so the hold is decided on this frame's positions
	PrimaryActorTick.TickGroup = TG_PostPhysics;

	SubtitleClass = USubtitleWidget::StaticClass();

	CallLines = {
		FText::FromString(TEXT("겁먹었어? 이리 와.")),
		FText::FromString(TEXT("야, 어디 가? 같이 다녀야지.")),
		FText::FromString(TEXT("혼자 돌아다니지 마. 이쪽으로 와.")),
		FText::FromString(TEXT("거기서 뭐 해? 빨리 와.")),
		FText::FromString(TEXT("떨어지지 말고 붙어 있어.")),
	};
}

bool APlayerLeash::IsPlayerAwayIn(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return false;
	}
	for (TActorIterator<APlayerLeash> It(World); It; ++It)
	{
		if (It->IsPlayerAway())
		{
			return true;
		}
	}
	return false;
}

void APlayerLeash::BeginPlay()
{
	Super::BeginPlay();

	for (TActorIterator<ADialogueSequence> It(GetWorld()); It; ++It)
	{
		Scenes.Add(*It);
	}

	// Ready to call the moment the grace runs out
	SinceCall = CallEvery;

	if (Group.Num() == 0)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s' has no group to keep the player with, so it does nothing."), *GetNameSafe(this));
	}
}

void APlayerLeash::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearCall();
	Super::EndPlay(EndPlayReason);
}

bool APlayerLeash::AnySceneRunning() const
{
	for (const TWeakObjectPtr<ADialogueSequence>& Scene : Scenes)
	{
		if (Scene.IsValid() && Scene->IsPlaying())
		{
			return true;
		}
	}
	return false;
}

bool APlayerLeash::AnySceneSpeaking() const
{
	for (const TWeakObjectPtr<ADialogueSequence>& Scene : Scenes)
	{
		if (Scene.IsValid() && Scene->IsPlaying() && !Scene->IsHeldForPlayer())
		{
			return true;
		}
	}
	return false;
}

bool APlayerLeash::CanSee(const FVector& Eye, const AActor* Member, const AActor* Player) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerLeashSight), false);
	Params.AddIgnoredActor(Player);
	TArray<AActor*> Carried;
	Player->GetAttachedActors(Carried, true, true);
	Params.AddIgnoredActors(Carried);
	for (const TObjectPtr<AActor>& Other : Group)
	{
		if (Other)
		{
			Params.AddIgnoredActor(Other.Get());
		}
	}

	// The walkers stand on their feet; look for the head, and the chest in case a low beam is in the way
	const FVector Feet = Member->GetActorLocation();
	for (const float Up : { 160.0f, 120.0f })
	{
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Feet + FVector(0.0f, 0.0f, Up), ECC_Visibility, Params))
		{
			return true;
		}
	}
	return false;
}

void APlayerLeash::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (CallLeft > 0.0f)
	{
		CallLeft -= DeltaSeconds;
		if (CallLeft <= 0.0f)
		{
			ClearCall();
		}
	}

	if (!bActive)
	{
		return;
	}

	for (const TObjectPtr<ADialogueSequence>& Scene : ReleaseWhenPlaying)
	{
		if (Scene && Scene->IsPlaying())
		{
			bActive = false;
			AwayFor = 0.0f;
			ClearCall();
			UE_LOG(LogHorror_Game, Log, TEXT("'%s': '%s' has started, the player is on their own from here."), *GetNameSafe(this), *GetNameSafe(Scene));
			return;
		}
	}

	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const AHorror_GameCharacter* Body = Cast<AHorror_GameCharacter>(Player);
	if (!Player || (Body && Body->IsSeated()))
	{
		AwayFor = 0.0f;
		return;
	}

	// The player's feet, to measure against the walkers' feet
	FVector PlayerFeet = Player->GetActorLocation();
	if (const ACharacter* Character = Cast<ACharacter>(Player))
	{
		PlayerFeet.Z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}
	const FVector Eye = Player->GetPawnViewLocation();

	AActor* Nearest = nullptr;
	float NearestDistance = TNumericLimits<float>::Max();
	bool bAllStill = true;
	bool bAnySeen = false;
	int32 Present = 0;

	for (const TObjectPtr<AActor>& Member : Group)
	{
		if (!Member || Member->IsHidden())
		{
			continue;
		}
		++Present;

		const FVector Gap = Member->GetActorLocation() - PlayerFeet;
		const float Distance = FMath::Sqrt(static_cast<float>(Gap.X * Gap.X + Gap.Y * Gap.Y) + FMath::Square(static_cast<float>(Gap.Z) * HeightWeight));
		if (Distance < NearestDistance)
		{
			NearestDistance = Distance;
			Nearest = Member;
		}

		if (const ASplineFollower* Walker = Cast<ASplineFollower>(Member))
		{
			bAllStill &= !Walker->IsMoving();
		}

		if (!bAnySeen && Distance <= Radius && CanSee(Eye, Member, Player))
		{
			bAnySeen = true;
		}
	}

	if (Present == 0)
	{
		AwayFor = 0.0f;
		return;
	}

	const bool bRunning = AnySceneRunning();
	const bool bStrict = bAllStill || bRunning;
	const bool bAway = NearestDistance > Radius || (bStrict && NearestDistance > SightRadius && !bAnySeen);

	const bool bWasAway = IsPlayerAway();
	AwayFor = bAway ? AwayFor + DeltaSeconds : 0.0f;

	if (bWasAway != IsPlayerAway())
	{
		UE_LOG(LogHorror_Game, Log, TEXT("'%s': the player is %s (%.0f cm from %s, %s)."), *GetNameSafe(this),
			IsPlayerAway() ? TEXT("away from the group") : TEXT("back with the group"),
			NearestDistance, *GetNameSafe(Nearest), bAnySeen ? TEXT("in sight") : TEXT("out of sight"));
	}

	if (!IsPlayerAway())
	{
		SinceCall = CallEvery;
		// Back again, the scene picks up where it waited: leave the band to it
		if (bRunning && CallLeft > 0.0f)
		{
			ClearCall();
		}
		return;
	}

	SinceCall += DeltaSeconds;
	if (SinceCall >= CallEvery && Nearest && !AnySceneSpeaking())
	{
		Call(Nearest);
		SinceCall = 0.0f;
	}
}

void APlayerLeash::Call(AActor* Member)
{
	if (CallLines.Num() == 0 || !SubtitleClass)
	{
		return;
	}

	if (!Subtitle)
	{
		Subtitle = CreateWidget<USubtitleWidget>(GetWorld(), SubtitleClass);
		if (!Subtitle)
		{
			return;
		}
		Subtitle->AddToViewport(1);
	}

	int32 Pick = FMath::RandRange(0, CallLines.Num() - 1);
	if (CallLines.Num() > 1 && Pick == LastCall)
	{
		Pick = (Pick + 1) % CallLines.Num();
	}
	LastCall = Pick;

	FString Speaker;
	if (const UFaceExpressionComponent* Face = Member->FindComponentByClass<UFaceExpressionComponent>())
	{
		Speaker = Face->SpeakerName;
	}

	Subtitle->ShowLine(FText::FromString(Speaker), CallLines[Pick]);
	CallLeft = CallHold;
	UE_LOG(LogHorror_Game, Log, TEXT("'%s': %s calls the player back: %s"), *GetNameSafe(this), *Speaker, *CallLines[Pick].ToString());
}

void APlayerLeash::ClearCall()
{
	CallLeft = 0.0f;
	if (Subtitle)
	{
		Subtitle->Clear();
	}
}
