// Copyright Epic Games, Inc. All Rights Reserved.

#include "SkipPromptWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

TSharedRef<SWidget> USkipPromptWidget::RebuildWidget()
{
	// A widget blueprint, if there is one, has already filled the tree in. Only build when it has not.
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}

	return Super::RebuildWidget();
}

void USkipPromptWidget::BuildLayout()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = Root;

	// By default out in the corner, clear of the subtitle band along the bottom middle. Pinned by the
	// same point of itself as of the screen, so it stays on screen wherever it is put; against an edge
	// it keeps EdgeMargin off it.
	const FVector2D Spot(FMath::Clamp(ScreenSpot.X, 0.0, 1.0), FMath::Clamp(ScreenSpot.Y, 0.0, 1.0));
	auto OffEdge = [](double At, double Margin)
	{
		return At >= 1.0 ? -Margin : (At <= 0.0 ? Margin : 0.0);
	};
	UVerticalBox* Stack = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Stack"));
	if (UCanvasPanelSlot* StackSlot = Root->AddChildToCanvas(Stack))
	{
		StackSlot->SetAnchors(FAnchors(Spot.X, Spot.Y, Spot.X, Spot.Y));
		StackSlot->SetAlignment(Spot);
		StackSlot->SetAutoSize(true);
		StackSlot->SetPosition(FVector2D(OffEdge(Spot.X, EdgeMargin.X), OffEdge(Spot.Y, EdgeMargin.Y)));
	}

	// Lined up on the side it is pinned by
	const ETextJustify::Type Justify = Spot.X >= 1.0 ? ETextJustify::Right : (Spot.X <= 0.0 ? ETextJustify::Left : ETextJustify::Center);
	const EHorizontalAlignment Align = Spot.X >= 1.0 ? HAlign_Right : (Spot.X <= 0.0 ? HAlign_Left : HAlign_Center);

	PromptText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PromptText"));
	PromptText->SetJustification(Justify);
	PromptText->SetColorAndOpacity(FSlateColor(TextColor));
	PromptText->SetShadowOffset(FVector2D(1.0f, 1.0f));
	PromptText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	{
		FSlateFontInfo Font = PromptText->GetFont();
		Font.Size = FontSize;
		PromptText->SetFont(Font);
	}
	if (UVerticalBoxSlot* TextSlot = Stack->AddChildToVerticalBox(PromptText))
	{
		TextSlot->SetHorizontalAlignment(Align);
		TextSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, bShowBar ? 8.0f : 0.0f));
	}

	if (!bShowBar)
	{
		return;
	}

	// A thin flat bar, the width of the corner note, that fills from the left while the key is held
	USizeBox* BarBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BarBox"));
	BarBox->SetWidthOverride(Width);
	BarBox->SetHeightOverride(3.0f);
	if (UVerticalBoxSlot* BarSlot = Stack->AddChildToVerticalBox(BarBox))
	{
		BarSlot->SetHorizontalAlignment(Align);
	}

	HoldBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("HoldBar"));
	FProgressBarStyle Style = HoldBar->GetWidgetStyle();
	Style.BackgroundImage = FSlateColorBrush(BarBackColor);
	Style.FillImage = FSlateColorBrush(FLinearColor::White);
	HoldBar->SetWidgetStyle(Style);
	HoldBar->SetFillColorAndOpacity(BarColor);
	HoldBar->SetPercent(0.0f);
	BarBox->AddChild(HoldBar);
}

void USkipPromptWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Nothing to skip until whoever owns it says otherwise
	SetShown(0.0f);
}

void USkipPromptWidget::SetPrompt(const FText& Prompt)
{
	if (PromptText)
	{
		PromptText->SetText(Prompt);
	}
}

void USkipPromptWidget::SetProgress(float Fraction)
{
	if (HoldBar)
	{
		HoldBar->SetPercent(FMath::Clamp(Fraction, 0.0f, 1.0f));
	}
}

void USkipPromptWidget::SetShown(float Alpha)
{
	Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	SetRenderOpacity(Alpha);
	SetVisibility(Alpha > 0.0f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}
