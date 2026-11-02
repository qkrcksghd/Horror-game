// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SubtitleWidget.generated.h"

class UTextBlock;
class UImage;
class UWidget;
class UTexture2D;

/**
 *  The band along the bottom of the screen: who is speaking, and what they said.
 *
 *  It knows nothing about any particular conversation. Something else decides what goes in it and
 *  for how long, which is what keeps a script that changes weekly out of the code.
 *
 *  It builds its own layout, so it works as a plain class with no widget blueprint behind it. Make
 *  a blueprint of it later and lay the parts out by hand and that wins instead: anything bound by
 *  name is left alone, and only the parts a blueprint did not supply get built here.
 */
UCLASS()
class HORROR_GAME_API USubtitleWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** Put a line up. An empty speaker hides the name plate, for narration or a voice off. */
	UFUNCTION(BlueprintCallable, Category="Subtitle")
	void ShowLine(const FText& Speaker, const FText& Line);

	/** Clear the band. The frame goes with it, so nothing is left hanging over the shot. */
	UFUNCTION(BlueprintCallable, Category="Subtitle")
	void Clear();

	/** True while a line is up */
	UFUNCTION(BlueprintPure, Category="Subtitle")
	bool IsShowing() const { return bShowing; }

	/** The frame art. Two plates: a small one for the name, a wide one for the line. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Subtitle|Look")
	TObjectPtr<UTexture2D> FrameTexture;

	/** How wide the band is drawn, in UI units before DPI scaling */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Subtitle|Look", meta = (ClampMin = "100.0"))
	float BandWidth = 1100.0f;

	/** The frame art's height over its width. The supplied art is 2048 by 768. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Subtitle|Look", meta = (ClampMin = "0.05"))
	float BandAspect = 0.375f;

	/** Gap between the bottom of the band and the bottom of the screen */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Subtitle|Look")
	float BottomMargin = 16.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Subtitle|Look", meta = (ClampMin = "4"))
	int32 SpeakerFontSize = 24;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Subtitle|Look", meta = (ClampMin = "4"))
	int32 LineFontSize = 30;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Subtitle|Look")
	FLinearColor SpeakerColor = FLinearColor(0.85f, 0.87f, 0.78f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Subtitle|Look")
	FLinearColor LineColor = FLinearColor(0.93f, 0.93f, 0.90f, 1.0f);

	/**
	 *  Where each plate's inside sits within the frame art, as fractions of it. Measured off the
	 *  supplied image; change the art and these are what need remeasuring.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Subtitle|Look")
	FVector4 SpeakerPlateRect = FVector4(0.0361f, 0.3281f, 0.3115f, 0.4531f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Subtitle|Look")
	FVector4 LinePlateRect = FVector4(0.0215f, 0.4818f, 0.9775f, 0.9141f);

protected:

	virtual void NativeConstruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** The speaker's name, in the small plate */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SpeakerText;

	/** The line itself, in the wide plate */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LineText;

	/**
	 *  Everything that should disappear between lines: the frame art as well as the text. Bound by
	 *  name so a widget blueprint can decide what counts as the frame.
	 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Frame;

	/** The small plate, hidden on its own when a line has no speaker */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> SpeakerPlate;

private:

	/** Lay the band out from scratch, for when no widget blueprint has done it already */
	void BuildLayout();

	bool bShowing = false;
};
