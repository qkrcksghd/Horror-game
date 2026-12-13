// Copyright Epic Games, Inc. All Rights Reserved.

#include "FaceExpressionComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "FaceExpressionAnimInstance.h"
#include "GameFramework/Actor.h"
#include "Horror_Game.h"
#include "TimerManager.h"

namespace
{
	/** Every face in play, so a dialogue line can find its speaker without searching the level */
	TArray<TWeakObjectPtr<UFaceExpressionComponent>>& LiveFaces()
	{
		static TArray<TWeakObjectPtr<UFaceExpressionComponent>> Faces;
		return Faces;
	}
}

UFaceExpressionComponent::UFaceExpressionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UFaceExpressionComponent::BeginPlay()
{
	Super::BeginPlay();

	TArray<USkeletalMeshComponent*> Meshes;
	GetOwner()->GetComponents(Meshes);
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (Mesh && Mesh->GetFName() == FaceComponentName)
		{
			Face = Mesh;
			break;
		}
	}

	if (!Face)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s' has no '%s' mesh, so it has no face to make expressions with."),
			*GetNameSafe(GetOwner()), *FaceComponentName.ToString());
		return;
	}

	// The face mesh's post-process blueprint still runs after this; it reads the curves this supplies
	Face->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Face->SetAnimInstanceClass(UFaceExpressionAnimInstance::StaticClass());

	if (UFaceExpressionAnimInstance* Anim = GetFaceAnim())
	{
		Anim->bBlink = bBlink;

		// Start on the resting face straight away rather than easing into it in front of the player
		TMap<FName, float> Rest;
		CurvesFor(RestExpression, Rest);
		Anim->SetTargetCurves(Rest, 0.0f);
	}

	LiveFaces().Add(this);
}

bool UFaceExpressionComponent::CurvesFor(FName ExpressionName, TMap<FName, float>& OutCurves) const
{
	OutCurves.Reset();

	const FFaceExpression* Row = (Expressions && !ExpressionName.IsNone())
		? Expressions->FindRow<FFaceExpression>(ExpressionName, TEXT("FaceExpression"), false)
		: nullptr;

	if (!Row)
	{
		return false;
	}

	for (const TPair<FName, float>& Curve : Row->Curves)
	{
		OutCurves.Add(FName(CurvePrefix + Curve.Key.ToString()), Curve.Value);
	}
	return true;
}

void UFaceExpressionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	LiveFaces().RemoveAll([this](const TWeakObjectPtr<UFaceExpressionComponent>& Weak)
		{
			return !Weak.IsValid() || Weak.Get() == this;
		});

	Super::EndPlay(EndPlayReason);
}

UFaceExpressionAnimInstance* UFaceExpressionComponent::GetFaceAnim() const
{
	return Face ? Cast<UFaceExpressionAnimInstance>(Face->GetAnimInstance()) : nullptr;
}

UFaceExpressionComponent* UFaceExpressionComponent::FindSpeaker(const UObject* WorldContext, const FString& Speaker)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World || Speaker.IsEmpty())
	{
		return nullptr;
	}

	for (const TWeakObjectPtr<UFaceExpressionComponent>& Weak : LiveFaces())
	{
		UFaceExpressionComponent* Candidate = Weak.Get();
		if (Candidate && Candidate->GetWorld() == World
			&& (Candidate->SpeakerName == Speaker || Candidate->OtherNames.Contains(Speaker)))
		{
			return Candidate;
		}
	}

	return nullptr;
}

void UFaceExpressionComponent::SetExpression(FName ExpressionName)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RelaxTimer);
	}

	UFaceExpressionAnimInstance* Anim = GetFaceAnim();
	if (!Anim)
	{
		return;
	}

	TMap<FName, float> Curves;
	const bool bFound = CurvesFor(ExpressionName, Curves);

	if (!ExpressionName.IsNone() && !bFound)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s' was asked for an expression '%s' its table does not have."),
			*GetNameSafe(GetOwner()), *ExpressionName.ToString());
	}

	// Nothing named, or nothing by that name: back to the resting face
	if (!bFound)
	{
		CurvesFor(RestExpression, Curves);
	}

	Expression = bFound ? ExpressionName : NAME_None;
	Anim->SetTargetCurves(Curves, BlendTime);
}

void UFaceExpressionComponent::RelaxAfter(float Seconds)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (Seconds <= 0.0f)
	{
		Relax();
		return;
	}

	World->GetTimerManager().SetTimer(RelaxTimer, this, &UFaceExpressionComponent::Relax, Seconds, false);
}

void UFaceExpressionComponent::Relax()
{
	Expression = NAME_None;

	if (UFaceExpressionAnimInstance* Anim = GetFaceAnim())
	{
		TMap<FName, float> Rest;
		CurvesFor(RestExpression, Rest);
		Anim->SetTargetCurves(Rest, RelaxTime);
	}
}
