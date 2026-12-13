// Copyright Epic Games, Inc. All Rights Reserved.

#include "FaceExpressionAnimInstance.h"
#include "Animation/AnimNodeBase.h"

namespace
{
	/** How long a blink takes, closed and open again */
	constexpr float BlinkLength = 0.16f;
}

FAnimInstanceProxy* UFaceExpressionAnimInstance::CreateAnimInstanceProxy()
{
	return new FFaceExpressionAnimInstanceProxy(this);
}

void UFaceExpressionAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}

void UFaceExpressionAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	// Not everyone blinks on the same beat
	UntilBlink = FMath::FRandRange(1.0f, 4.0f);
}

void UFaceExpressionAnimInstance::SetTargetCurves(const TMap<FName, float>& NewTarget, float BlendSeconds)
{
	Target = NewTarget;

	// Everything the face currently shows and the new set does not mention goes back to rest
	for (const TPair<FName, float>& Showing : Current)
	{
		Target.FindOrAdd(Showing.Key, 0.0f);
	}

	// The full swing of a curve is 0 to 1, so this is the rate that gets there in the time asked
	BlendRate = 1.0f / FMath::Max(BlendSeconds, 0.01f);
}

void UFaceExpressionAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	// Ease every curve towards where it is going, at the same rate, so the face moves as one
	for (TPair<FName, float>& Goal : Target)
	{
		float& Value = Current.FindOrAdd(Goal.Key, 0.0f);
		Value = FMath::FInterpConstantTo(Value, Goal.Value, DeltaSeconds, BlendRate);
	}

	// Once a curve has come back to rest there is no need to keep saying so
	for (auto It = Target.CreateIterator(); It; ++It)
	{
		if (It.Value() == 0.0f && FMath::IsNearlyZero(Current.FindRef(It.Key()), 0.001f))
		{
			Current.Remove(It.Key());
			It.RemoveCurrent();
		}
	}

	Shown = Current;

	if (!bBlink)
	{
		return;
	}

	if (BlinkAge < 0.0f)
	{
		UntilBlink -= DeltaSeconds;
		if (UntilBlink <= 0.0f)
		{
			BlinkAge = 0.0f;
		}
	}

	if (BlinkAge >= 0.0f)
	{
		BlinkAge += DeltaSeconds;

		// Down and back up: a triangle, slightly quicker to close than to open
		const float T = BlinkAge / BlinkLength;
		const float Closed = T < 0.4f ? T / 0.4f : FMath::Max(1.0f - (T - 0.4f) / 0.6f, 0.0f);

		float& Left = Shown.FindOrAdd(BlinkLeft, 0.0f);
		float& Right = Shown.FindOrAdd(BlinkRight, 0.0f);
		Left = FMath::Max(Left, Closed);
		Right = FMath::Max(Right, Closed);

		if (BlinkAge >= BlinkLength)
		{
			BlinkAge = -1.0f;
			// Every few seconds, and now and then twice in a row
			UntilBlink = FMath::FRand() < 0.15f ? 0.25f : FMath::FRandRange(2.5f, 6.0f);
		}
	}
}

void FFaceExpressionAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	Curves.Reset();
	if (const UFaceExpressionAnimInstance* Face = Cast<UFaceExpressionAnimInstance>(InAnimInstance))
	{
		for (const TPair<FName, float>& Curve : Face->GetCurrentCurves())
		{
			Curves.Emplace(Curve.Key, Curve.Value);
		}
	}
}

bool FFaceExpressionAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	// The bones are the post-process's business: it copies the body's pose onto the head
	Output.ResetToRefPose();

	for (const TPair<FName, float>& Curve : Curves)
	{
		Output.Curve.Set(Curve.Key, Curve.Value);
	}

	return true;
}
