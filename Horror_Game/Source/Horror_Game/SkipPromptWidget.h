// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SkipPromptWidget.generated.h"

class UProgressBar;
class UTextBlock;

/**
 *  The note in the bottom right corner that something can be skipped: what to hold, and a bar that
 *  fills while it is held.
 *
 *  It builds its own layout, like the subtitle band, so it works with no widget blueprint behind it.
 *  It does not decide when it is shown or how full the bar is; whatever can be skipped does that.
 */
UCLASS()
class HORROR_GAME_API USkipPromptWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** What to say, such as which key to hold */
	UFUNCTION(BlueprintCallable, Category="Skip")
	void SetPrompt(const FText& Prompt);

	/** How full the bar is, 0 to 1 */
	UFUNCTION(BlueprintCallable, Category="Skip")
	void SetProgress(float Fraction);

	/** How much of it shows, 0 to 1. At 0 it is out of the way entirely. */
	UFUNCTION(BlueprintCallable, Category="Skip")
	void SetShown(float Alpha);

	/**
	 *  Where on the screen it sits, as a share of the way across and down: (1, 1) is the bottom right
	 *  corner, EdgeMargin in from it; (0.5, 0.6) just under the middle. Read once, when it is built.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skip|Look")
	FVector2D ScreenSpot = FVector2D(1.0f, 1.0f);

	/** The bar under the words that fills while a key is held. Off for a note that only needs a press. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skip|Look")
	bool bShowBar = true;

	/** Gap from the screen's edges, for a note sat against them */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skip|Look")
	FVector2D EdgeMargin = FVector2D(56.0f, 48.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skip|Look", meta = (ClampMin = "40.0"))
	float Width = 280.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skip|Look", meta = (ClampMin = "4"))
	int32 FontSize = 17;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skip|Look")
	FLinearColor TextColor = FLinearColor(0.88f, 0.88f, 0.84f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skip|Look")
	FLinearColor BarColor = FLinearColor(0.88f, 0.88f, 0.84f, 0.9f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skip|Look")
	FLinearColor BarBackColor = FLinearColor(1.0f, 1.0f, 1.0f, 0.15f);

protected:

	virtual void NativeConstruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PromptText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> HoldBar;

private:

	void BuildLayout();
};
