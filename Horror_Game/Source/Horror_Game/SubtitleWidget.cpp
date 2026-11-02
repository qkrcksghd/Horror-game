// Copyright Epic Games, Inc. All Rights Reserved.

#include "SubtitleWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"

namespace
{
	/** Pin a canvas child to a rectangle given as fractions of its parent */
	void AnchorTo(UWidget* Child, const FVector4& Rect, const FMargin& Inset)
	{
		UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(Child->Slot);

		if (!Slot)
		{
			return;
		}

		Slot->SetAnchors(FAnchors(Rect.X, Rect.Y, Rect.Z, Rect.W));
		Slot->SetOffsets(Inset);
		Slot->SetAlignment(FVector2D(0.0f, 0.0f));
	}
}

TSharedRef<SWidget> USubtitleWidget::RebuildWidget()
{
	// A widget blueprint, if there is one, has already filled the tree in. Only build when it has not.
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}

	return Super::RebuildWidget();
}

void USubtitleWidget::BuildLayout()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = Root;

	// The band itself: a fixed size pinned to the bottom middle, so it sits the same on any screen
	UCanvasPanel* Band = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Frame"));
	Frame = Band;

	if (UCanvasPanelSlot* BandSlot = Root->AddChildToCanvas(Band))
	{
		BandSlot->SetAnchors(FAnchors(0.5f, 1.0f, 0.5f, 1.0f));
		BandSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		BandSlot->SetSize(FVector2D(BandWidth, BandWidth * BandAspect));
		BandSlot->SetPosition(FVector2D(0.0f, -BottomMargin));
	}

	UImage* Art = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("FrameImage"));
	Band->AddChildToCanvas(Art);
	AnchorTo(Art, FVector4(0.0f, 0.0f, 1.0f, 1.0f), FMargin(0.0f));

	if (FrameTexture)
	{
		Art->SetBrushFromTexture(FrameTexture, false);
	}

	SpeakerText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SpeakerText"));
	Band->AddChildToCanvas(SpeakerText);
	AnchorTo(SpeakerText, SpeakerPlateRect, FMargin(0.0f));
	SpeakerText->SetJustification(ETextJustify::Center);
	SpeakerText->SetColorAndOpacity(FSlateColor(SpeakerColor));

	{
		FSlateFontInfo Font = SpeakerText->GetFont();
		Font.Size = SpeakerFontSize;
		SpeakerText->SetFont(Font);
	}

	LineText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LineText"));
	Band->AddChildToCanvas(LineText);
	// A little breathing room inside the wide plate, so letters do not touch its border
	AnchorTo(LineText, LinePlateRect, FMargin(26.0f, 14.0f, -26.0f, -14.0f));
	LineText->SetAutoWrapText(true);
	LineText->SetColorAndOpacity(FSlateColor(LineColor));

	{
		FSlateFontInfo Font = LineText->GetFont();
		Font.Size = LineFontSize;
		LineText->SetFont(Font);
	}
}

void USubtitleWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Start out of the way. A subtitle band with nothing in it is just a bar across the screen.
	Clear();
}

void USubtitleWidget::ShowLine(const FText& Speaker, const FText& Line)
{
	bShowing = true;

	if (Frame)
	{
		Frame->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (SpeakerText)
	{
		SpeakerText->SetText(Speaker);
	}

	// Narration has no name plate to fill, so the plate goes rather than sitting there empty
	if (SpeakerPlate)
	{
		SpeakerPlate->SetVisibility(Speaker.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (LineText)
	{
		LineText->SetText(Line);
	}
}

void USubtitleWidget::Clear()
{
	bShowing = false;

	if (Frame)
	{
		Frame->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (SpeakerText)
	{
		SpeakerText->SetText(FText::GetEmpty());
	}

	if (LineText)
	{
		LineText->SetText(FText::GetEmpty());
	}
}
