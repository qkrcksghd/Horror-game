// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataTable.h"
#include "FaceExpressionComponent.generated.h"

class USkeletalMeshComponent;
class UFaceExpressionAnimInstance;

/**
 *  One named expression: how far to push each of the face's control curves.
 *
 *  The row name is the expression's name, which is what a dialogue line asks for. The curve names are
 *  the part after the rig's prefix (browDownL, jawOpen, ...), the same as the columns of
 *  face/표정값.csv, where these were dialled in against reference images.
 */
USTRUCT(BlueprintType)
struct FFaceExpression : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face")
	TMap<FName, float> Curves;
};

/**
 *  Gives a character's face expressions the dialogue can call for.
 *
 *  A line in a dialogue table can name an expression for whoever says it. The speaker is matched by
 *  name to the character carrying one of these, and that character's face eases into the expression
 *  as the line goes up. It holds until the same speaker's next line asks for something else, and once
 *  the scene is over the face settles back to rest.
 */
UCLASS(ClassGroup=(Horror), meta=(BlueprintSpawnableComponent))
class HORROR_GAME_API UFaceExpressionComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UFaceExpressionComponent();

	/** The name the dialogue tables use for this character, exactly as it appears in their Speaker column */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face")
	FString SpeakerName;

	/** Other names the same character goes by in some tables, such as a first name on its own in the car */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face")
	TArray<FString> OtherNames;

	/** The expressions this face knows, one row each */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face")
	TObjectPtr<UDataTable> Expressions;

	/**
	 *  The face worn when nothing else is asked for: between lines of nobody's, after a scene, from
	 *  the start. A face left on no curves at all is the sculpt's own, and some sculpts rest with the
	 *  lids half down — which reads as bored contempt rather than calm. None uses no curves.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face")
	FName RestExpression = TEXT("기본");

	/** The face mesh to drive, by component name */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face")
	FName FaceComponentName = TEXT("Face");

	/** Put in front of every curve name in the table to get the rig's own curve name */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face")
	FString CurvePrefix = TEXT("CTRL_expressions_");

	/** Seconds to ease from one expression into the next */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face", meta = (ClampMin = "0.0"))
	float BlendTime = 0.35f;

	/** Seconds the last expression holds after its scene is over, before the face settles back to rest */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face", meta = (ClampMin = "0.0"))
	float RelaxDelay = 3.0f;

	/** Seconds the face takes to settle back to rest */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face", meta = (ClampMin = "0.0"))
	float RelaxTime = 1.2f;

	/** Blink now and then, whatever the expression */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face")
	bool bBlink = true;

	/** Ease into a named expression. None, or a name the table does not have, settles the face to RestExpression. */
	UFUNCTION(BlueprintCallable, Category="Face")
	void SetExpression(FName ExpressionName);

	/** Settle back to rest after this many seconds, unless another expression comes along first */
	UFUNCTION(BlueprintCallable, Category="Face")
	void RelaxAfter(float Seconds);

	UFUNCTION(BlueprintPure, Category="Face")
	FName GetExpression() const { return Expression; }

	/** The face of whoever goes by this speaker name in the same world, or null */
	static UFaceExpressionComponent* FindSpeaker(const UObject* WorldContext, const FString& Speaker);

protected:

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	UFaceExpressionAnimInstance* GetFaceAnim() const;
	void Relax();

	/** The rig curves a row of the table sets, by their full names; false if there is no such row */
	bool CurvesFor(FName ExpressionName, TMap<FName, float>& OutCurves) const;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Face;

	FName Expression;
	FTimerHandle RelaxTimer;
};
