// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "FaceExpressionAnimInstance.generated.h"

/** Hands the face its curves on the animation thread; everything about them is worked out on the game thread */
struct FFaceExpressionAnimInstanceProxy : public FAnimInstanceProxy
{
	FFaceExpressionAnimInstanceProxy() = default;
	explicit FFaceExpressionAnimInstanceProxy(UAnimInstance* InAnimInstance) : FAnimInstanceProxy(InAnimInstance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	TArray<TPair<FName, float>> Curves;
};

/**
 *  Drives a MetaHuman face from a set of control curves.
 *
 *  The face mesh's own post-process blueprint does the real work: it copies the body's pose onto the
 *  head and runs the face rig off the CTRL_expressions curves it is handed. This instance only supplies
 *  those curves — the reference pose, which the post-process replaces anyway, and a value for each
 *  curve the current expression sets. Changing expression eases from one set of values to the next
 *  rather than snapping, and the eyes blink now and then so a held expression does not turn to wax.
 */
UCLASS(Transient, NotBlueprintable)
class HORROR_GAME_API UFaceExpressionAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:

	/**
	 *  Ease towards these curve values over BlendSeconds. Curves left out of the new set ease back
	 *  to zero, so an empty set is the face at rest.
	 */
	void SetTargetCurves(const TMap<FName, float>& NewTarget, float BlendSeconds);

	/** Blink now and then */
	bool bBlink = true;

	/** The two curves a blink closes */
	FName BlinkLeft = TEXT("CTRL_expressions_eyeBlinkL");
	FName BlinkRight = TEXT("CTRL_expressions_eyeBlinkR");

	/** The values the face is showing this frame, after easing and blinking */
	const TMap<FName, float>& GetCurrentCurves() const { return Shown; }

protected:

	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

private:

	friend struct FFaceExpressionAnimInstanceProxy;

	TMap<FName, float> Target;
	TMap<FName, float> Current;
	TMap<FName, float> Shown;

	/** Units a second each curve moves at, set so the whole change takes the blend time asked for */
	float BlendRate = 3.0f;

	float UntilBlink = 3.0f;
	float BlinkAge = -1.0f;
};
