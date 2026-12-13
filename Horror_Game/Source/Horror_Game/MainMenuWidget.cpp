// Copyright Epic Games, Inc. All Rights Reserved.

#include "MainMenuWidget.h"
#include "HorrorGameUserSettings.h"
#include "HorrorSaveGame.h"
#include "Horror_Game.h"
#include "Blueprint/WidgetTree.h"
#include "Components/AudioComponent.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"

/**
 *  Where everything sits, in the painting's 1920 by 1080 frame. Measured off the concept art, which
 *  is 1672 by 941, so a pixel there is 1.148 units here.
 */
namespace MainMenuLayout
{
	constexpr float StageWidth = 1920.0f;
	constexpr float StageHeight = 1080.0f;

	// Main items: where the letters start, and the centre line of the first item's letters
	constexpr float TextLeft = 169.0f;
	constexpr float FirstItemY = 566.0f;
	constexpr float ItemSpacing = 72.6f;

	// The chosen item pushes the ones below it down, making room for its underline, as in the art
	constexpr float SelectedGap = 9.5f;

	// The triangle sits a hair below the letters' centre line in the art
	constexpr float MarkerX = 135.5f;
	constexpr float MarkerBelow = 1.7f;
	constexpr float MarkerWidth = 16.0f;
	constexpr float MarkerHeight = 17.0f;

	constexpr float UnderlineLeft = 168.0f;
	constexpr float UnderlineWidth = 380.0f;
	constexpr float UnderlineHeight = 3.0f;
	constexpr float UnderlineBelow = 37.4f;

	constexpr float ItemHitLeft = 110.0f;
	constexpr float ItemHitRight = 560.0f;
	constexpr float ItemHitHalfHeight = 34.0f;

	// Settings page
	constexpr float SettingsTitleY = 506.0f;
	constexpr float FirstRowY = 574.0f;
	constexpr float RowSpacing = 52.0f;
	constexpr float BackGap = 22.0f;
	constexpr float ValueCentreX = 560.0f;
	constexpr float ArrowOffset = 128.0f;
	constexpr float ArrowWidth = 11.0f;
	constexpr float ArrowHeight = 12.0f;
	constexpr float ArrowHitHalfWidth = 34.0f;
	constexpr float RowHitLeft = 110.0f;
	constexpr float RowHitRight = 720.0f;
	constexpr float RowHitHalfHeight = 25.0f;
	constexpr float RowUnderlineWidth = 560.0f;
	constexpr float RowUnderlineBelow = 23.0f;
	constexpr float ShadeWidth = 1150.0f;
	constexpr float ShadeOpacity = 0.82f;

	// The key hint is placed from the screen's bottom left rather than in the painting, so a screen
	// wider than the art, which crops the painting top and bottom, never crops the hint
	constexpr float HintLeft = 68.0f;
	constexpr float HintFromBottom = 82.5f;

	// How quickly moving parts settle, per second
	constexpr float EaseRate = 16.0f;

	constexpr int32 QualityLevelCount = 5;
	constexpr float VolumeStep = 0.1f;
	constexpr float SensitivityStep = 0.1f;
}

UMainMenuWidget::UMainMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Keyboard and pad input reach the menu only while it holds focus
	SetIsFocusable(true);

	SelectedColor = FLinearColor::FromSRGBColor(FColor(250, 247, 238));
	NormalColor = FLinearColor::FromSRGBColor(FColor(186, 183, 178));
	DisabledColor = FLinearColor::FromSRGBColor(FColor(96, 94, 90));
	AccentColor = FLinearColor::FromSRGBColor(FColor(176, 191, 138));
	UnderlineColor = FLinearColor::FromSRGBColor(FColor(192, 206, 152));

	// The story runs Beginning -> Play -> Ending, handed on by ALevelTransitionZone
	NewGameLevel = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Maps/Beginning.Beginning")));
}

TSharedRef<SWidget> UMainMenuWidget::RebuildWidget()
{
	// A widget blueprint that laid the menu out by hand wins; only build when nothing is there
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}

	return Super::RebuildWidget();
}

FSlateFontInfo UMainMenuWidget::MakeFont(int32 Size) const
{
	FSlateFontInfo Font = MenuFont ? FSlateFontInfo(MenuFont.Get(), Size) : FCoreStyle::GetDefaultFontStyle("Regular", Size);
	Font.LetterSpacing = LetterSpacing;
	return Font;
}

UTextBlock* UMainMenuWidget::AddText(UCanvasPanel* Parent, const FString& Text, int32 Size, float X, float Y, const FVector2D& Alignment)
{
	UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Block->SetText(FText::FromString(Text));
	Block->SetFont(MakeFont(Size));
	Block->SetColorAndOpacity(FSlateColor(NormalColor));

	// A soft shadow keeps the letters off the fog without reading as an outline
	Block->SetShadowOffset(FVector2D(1.0f, 1.5f));
	Block->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.6f));

	if (UCanvasPanelSlot* CanvasSlot = Parent->AddChildToCanvas(Block))
	{
		CanvasSlot->SetAutoSize(true);
		CanvasSlot->SetAlignment(Alignment);
		CanvasSlot->SetPosition(FVector2D(X, Y));
	}

	return Block;
}

void UMainMenuWidget::BuildLayout()
{
	using namespace MainMenuLayout;

	auto FillOverlay = [](UOverlaySlot* OverlaySlot)
	{
		if (OverlaySlot)
		{
			OverlaySlot->SetHorizontalAlignment(HAlign_Fill);
			OverlaySlot->SetVerticalAlignment(VAlign_Fill);
		}
	};

	auto FillCanvas = [](UWidget* Widget)
	{
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			CanvasSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
			CanvasSlot->SetOffsets(FMargin(0.0f));
		}
	};

	auto PlaceInCanvas = [](UWidget* Widget, const FVector2D& Position, const FVector2D& Size, const FVector2D& Alignment)
	{
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			CanvasSlot->SetAlignment(Alignment);
			CanvasSlot->SetPosition(Position);
			CanvasSlot->SetSize(Size);
		}
	};

	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	// The painting's frame, scaled to cover the screen and cropped along whichever side is too long
	UScaleBox* StageScale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("StageScale"));
	StageScale->SetStretch(EStretch::ScaleToFill);
	FillOverlay(Root->AddChildToOverlay(StageScale));

	USizeBox* StageSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("StageSize"));
	StageSize->SetWidthOverride(StageWidth);
	StageSize->SetHeightOverride(StageHeight);
	StageScale->SetContent(StageSize);

	Stage = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Stage"));
	StageSize->SetContent(Stage);

	UImage* Background = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Background"));
	Stage->AddChildToCanvas(Background);
	FillCanvas(Background);

	if (BackgroundTexture)
	{
		Background->SetBrushFromTexture(BackgroundTexture, false);
	}
	else
	{
		Background->SetColorAndOpacity(FLinearColor::Black);
	}

	Shade = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Shade"));
	Stage->AddChildToCanvas(Shade);
	PlaceInCanvas(Shade, FVector2D::ZeroVector, FVector2D(ShadeWidth, StageHeight), FVector2D::ZeroVector);

	if (ShadeTexture)
	{
		Shade->SetBrushFromTexture(ShadeTexture, false);
	}

	Shade->SetColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, ShadeOpacity));
	Shade->SetVisibility(ESlateVisibility::Collapsed);

	// Main page
	MainPage = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MainPage"));
	Stage->AddChildToCanvas(MainPage);
	FillCanvas(MainPage);

	static const TCHAR* ItemNames[Item_Count] = { TEXT("새로 시작"), TEXT("이어하기"), TEXT("설정"), TEXT("종료") };

	ItemTexts.Reset();
	ItemY.Reset();

	for (int32 Item = 0; Item < Item_Count; ++Item)
	{
		ItemY.Add(ItemTargetY(Item));
		ItemTexts.Add(AddText(MainPage, ItemNames[Item], ItemFontSize, TextLeft, ItemY[Item], FVector2D(0.0f, 0.5f)));
	}

	// Settings page
	SettingsPage = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("SettingsPage"));
	Stage->AddChildToCanvas(SettingsPage);
	FillCanvas(SettingsPage);
	SettingsPage->SetVisibility(ESlateVisibility::Collapsed);

	UTextBlock* SettingsTitle = AddText(SettingsPage, TEXT("설정"), ItemFontSize, TextLeft, SettingsTitleY, FVector2D(0.0f, 0.5f));
	SettingsTitle->SetColorAndOpacity(FSlateColor(SelectedColor));

	static const TCHAR* RowNames[Row_Count] = { TEXT("화면 모드"), TEXT("해상도"), TEXT("그래픽 품질"), TEXT("수직 동기화"), TEXT("전체 음량"), TEXT("마우스 감도"), TEXT("뒤로") };

	RowLabels.Reset();
	RowValues.Reset();
	RowLeftArrows.Reset();
	RowRightArrows.Reset();

	for (int32 Row = 0; Row < Row_Count; ++Row)
	{
		RowLabels.Add(AddText(SettingsPage, RowNames[Row], SettingFontSize, TextLeft, RowY(Row), FVector2D(0.0f, 0.5f)));

		if (Row == Row_Back)
		{
			RowValues.Add(nullptr);
			RowLeftArrows.Add(nullptr);
			RowRightArrows.Add(nullptr);
			continue;
		}

		UTextBlock* Value = AddText(SettingsPage, FString(), SettingFontSize, ValueCentreX, RowY(Row), FVector2D(0.5f, 0.5f));
		Value->SetJustification(ETextJustify::Center);
		RowValues.Add(Value);

		// The marker serves as both arrows; the left one is it mirrored
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			UImage* Arrow = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			SettingsPage->AddChildToCanvas(Arrow);
			PlaceInCanvas(Arrow, FVector2D(ValueCentreX + Side * ArrowOffset, RowY(Row)), FVector2D(ArrowWidth, ArrowHeight), FVector2D(0.5f, 0.5f));

			if (MarkerTexture)
			{
				Arrow->SetBrushFromTexture(MarkerTexture, false);
			}

			Arrow->SetColorAndOpacity(AccentColor);
			Arrow->SetRenderScale(FVector2D(static_cast<float>(Side), 1.0f));
			Arrow->SetVisibility(ESlateVisibility::Hidden);

			(Side < 0 ? RowLeftArrows : RowRightArrows).Add(Arrow);
		}
	}

	// The marker and underline belong to whichever page is up, so they sit above both
	Underline = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Underline"));
	Stage->AddChildToCanvas(Underline);
	PlaceInCanvas(Underline, FVector2D(UnderlineLeft, ItemY[Item_NewGame] + UnderlineBelow), FVector2D(UnderlineWidth, UnderlineHeight), FVector2D(0.0f, 0.5f));

	if (UnderlineTexture)
	{
		Underline->SetBrushFromTexture(UnderlineTexture, false);
	}

	Underline->SetColorAndOpacity(UnderlineColor);

	Marker = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Marker"));
	Stage->AddChildToCanvas(Marker);
	PlaceInCanvas(Marker, FVector2D(MarkerX, ItemY[Item_NewGame]), FVector2D(MarkerWidth, MarkerHeight), FVector2D(0.5f, 0.5f));

	if (MarkerTexture)
	{
		Marker->SetBrushFromTexture(MarkerTexture, false);
	}

	Marker->SetColorAndOpacity(AccentColor);

	// Key hint, in screen space
	UCanvasPanel* Screen = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Screen"));
	FillOverlay(Root->AddChildToOverlay(Screen));

	UHorizontalBox* Hint = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Hint"));

	if (UCanvasPanelSlot* HintSlot = Screen->AddChildToCanvas(Hint))
	{
		HintSlot->SetAnchors(FAnchors(0.0f, 1.0f));
		HintSlot->SetAlignment(FVector2D(0.0f, 0.5f));
		HintSlot->SetAutoSize(true);
		HintSlot->SetPosition(FVector2D(HintLeft, -HintFromBottom));
	}

	UBorder* KeyCap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("HintKeyCap"));

	FLinearColor CapOutline = NormalColor;
	CapOutline.A = 0.9f;

	FSlateBrush CapBrush;
	CapBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	CapBrush.TintColor = FSlateColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.12f));
	CapBrush.OutlineSettings = FSlateBrushOutlineSettings(4.0f, FSlateColor(CapOutline), 1.0f);
	KeyCap->SetBrush(CapBrush);
	KeyCap->SetPadding(FMargin(13.5f, 3.2f, 13.5f, 4.1f));

	HintKeyText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HintKey"));
	HintKeyText->SetFont(MakeFont(HintKeyFontSize));
	HintKeyText->SetColorAndOpacity(FSlateColor(NormalColor));
	KeyCap->SetContent(HintKeyText);

	if (UHorizontalBoxSlot* CapSlot = Hint->AddChildToHorizontalBox(KeyCap))
	{
		CapSlot->SetVerticalAlignment(VAlign_Center);
	}

	HintActionText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HintAction"));
	HintActionText->SetFont(MakeFont(HintFontSize));
	HintActionText->SetColorAndOpacity(FSlateColor(NormalColor));
	HintActionText->SetShadowOffset(FVector2D(1.0f, 1.5f));
	HintActionText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.6f));

	if (UHorizontalBoxSlot* ActionSlot = Hint->AddChildToHorizontalBox(HintActionText))
	{
		ActionSlot->SetVerticalAlignment(VAlign_Center);
		ActionSlot->SetPadding(FMargin(16.5f, 0.0f, 0.0f, 0.0f));
	}

	// Black over everything, for coming in and going out
	FadeOverlay = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Fade"));
	FillOverlay(Root->AddChildToOverlay(FadeOverlay));
	FadeOverlay->SetColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, FadeAlpha));
	FadeOverlay->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (IsDesignTime())
	{
		return;
	}

	// The whole screen takes the mouse, so clicks and movement anywhere reach the menu
	SetVisibility(ESlateVisibility::Visible);

	bContinueAvailable = false;
	ContinueLevel.Reset();

	if (UGameplayStatics::DoesSaveGameExist(UHorrorSaveGame::GetSlotName(), UHorrorSaveGame::UserIndex))
	{
		if (const UHorrorSaveGame* Save = Cast<UHorrorSaveGame>(UGameplayStatics::LoadGameFromSlot(UHorrorSaveGame::GetSlotName(), UHorrorSaveGame::UserIndex)))
		{
			ContinueLevel = Save->LevelName;
			// A save made before the maps moved to /Game/Maps names a level that is gone
			bContinueAvailable = !ContinueLevel.IsEmpty() && FPackageName::DoesPackageExist(ContinueLevel);
		}
	}

	Page = EPage::Main;
	SelectedItem = Item_NewGame;
	SelectedRow = Row_WindowMode;
	Pending = EPending::None;
	PendingElapsed = 0.0f;
	bLeft = false;
	FadeAlpha = FadeInTime > 0.0f ? 1.0f : 0.0f;
	bSnapLayout = true;

	if (MainPage)
	{
		MainPage->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	if (SettingsPage)
	{
		SettingsPage->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (Shade)
	{
		Shade->SetVisibility(ESlateVisibility::Collapsed);
	}

	SetHint(TEXT("ENTER"), TEXT("시작"));
	RefreshMain();

	// The menu is the first thing a player sees, so it is where the saved volume first takes hold
	if (const UHorrorGameUserSettings* Settings = UHorrorGameUserSettings::Get())
	{
		Settings->ApplyAudio(this);
	}

	if (APlayerController* PlayerController = GetOwningPlayer())
	{
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(TakeWidget());
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PlayerController->SetInputMode(InputMode);
		PlayerController->SetShowMouseCursor(true);
	}

	if (AmbienceSound && !AmbienceComponent)
	{
		AmbienceComponent = UGameplayStatics::CreateSound2D(this, AmbienceSound, AmbienceVolume, 1.0f, 0.0f, nullptr, false, false);

		if (AmbienceComponent)
		{
			AmbienceComponent->OnAudioFinished.AddDynamic(this, &UMainMenuWidget::HandleAmbienceFinished);
			AmbienceComponent->FadeIn(FMath::Max(FadeInTime, 0.05f), 1.0f);
		}
	}
}

void UMainMenuWidget::NativeDestruct()
{
	if (AmbienceComponent)
	{
		// Unhook first, or stopping it would ask for it to be started again
		AmbienceComponent->OnAudioFinished.RemoveDynamic(this, &UMainMenuWidget::HandleAmbienceFinished);
		AmbienceComponent->Stop();
		AmbienceComponent = nullptr;
	}

	Super::NativeDestruct();
}

void UMainMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	using namespace MainMenuLayout;

	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!Stage)
	{
		return;
	}

	const float Blend = bSnapLayout ? 1.0f : 1.0f - FMath::Exp(-EaseRate * InDeltaTime);
	bSnapLayout = false;

	for (int32 Item = 0; Item < ItemTexts.Num() && Item < ItemY.Num(); ++Item)
	{
		ItemY[Item] = FMath::Lerp(ItemY[Item], ItemTargetY(Item), Blend);

		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(ItemTexts[Item]->Slot))
		{
			CanvasSlot->SetPosition(FVector2D(TextLeft, ItemY[Item]));
		}
	}

	const bool bMainPage = Page == EPage::Main;
	const float ChosenY = bMainPage ? (ItemY.IsValidIndex(SelectedItem) ? ItemY[SelectedItem] : ItemTargetY(SelectedItem)) : RowY(SelectedRow);

	MarkerY = FMath::Lerp(MarkerY, ChosenY, Blend);
	UnderlineY = FMath::Lerp(UnderlineY, ChosenY + (bMainPage ? UnderlineBelow : RowUnderlineBelow), Blend);

	if (UCanvasPanelSlot* MarkerSlot = Marker ? Cast<UCanvasPanelSlot>(Marker->Slot) : nullptr)
	{
		MarkerSlot->SetPosition(FVector2D(MarkerX, MarkerY + MarkerBelow));
	}

	if (UCanvasPanelSlot* UnderlineSlot = Underline ? Cast<UCanvasPanelSlot>(Underline->Slot) : nullptr)
	{
		UnderlineSlot->SetPosition(FVector2D(UnderlineLeft, UnderlineY));
		UnderlineSlot->SetSize(FVector2D(bMainPage ? UnderlineWidth : RowUnderlineWidth, UnderlineHeight));
	}

	if (Pending == EPending::None)
	{
		if (FadeAlpha > 0.0f)
		{
			FadeAlpha = FadeInTime > 0.0f ? FMath::Max(0.0f, FadeAlpha - InDeltaTime / FadeInTime) : 0.0f;
		}
	}
	else
	{
		PendingElapsed += InDeltaTime;

		// Going out starts from wherever coming in had got to, so a quick click never flashes
		const float Progress = FadeOutTime > 0.0f ? FMath::Clamp(PendingElapsed / FadeOutTime, 0.0f, 1.0f) : 1.0f;
		FadeAlpha = FMath::Max(FadeAlpha, Progress);
	}

	if (FadeOverlay)
	{
		FadeOverlay->SetColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, FadeAlpha));
	}

	if (Pending != EPending::None && FadeAlpha >= 1.0f && !bLeft)
	{
		bLeft = true;
		FinishLeave();
	}
}

FReply UMainMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();

	const bool bUp = Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up;
	const bool bDown = Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down;
	const bool bLeftKey = Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftStick_Left;
	const bool bRightKey = Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_LeftStick_Right;
	const bool bConfirm = Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom;
	const bool bBack = Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right;

	if (!(bUp || bDown || bLeftKey || bRightKey || bConfirm || bBack))
	{
		return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	}

	if (Pending != EPending::None)
	{
		return FReply::Handled();
	}

	// Holding a key keeps moving, but acting on something takes a fresh press
	if (InKeyEvent.IsRepeat() && (bConfirm || bBack))
	{
		return FReply::Handled();
	}

	if (Page == EPage::Main)
	{
		if (bUp)
		{
			StepItem(-1);
		}
		else if (bDown)
		{
			StepItem(1);
		}
		else if (bConfirm)
		{
			ActivateItem(SelectedItem);
		}
		else
		{
			// Nothing to go back to from here; let the key carry on to whoever wants it
			return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
		}

		return FReply::Handled();
	}

	if (bUp)
	{
		StepRow(-1);
	}
	else if (bDown)
	{
		StepRow(1);
	}
	else if (bLeftKey)
	{
		ChangeSetting(SelectedRow, -1);
	}
	else if (bRightKey)
	{
		ChangeSetting(SelectedRow, 1);
	}
	else if (bConfirm)
	{
		if (SelectedRow == Row_Back)
		{
			CloseSettings();
		}
		else
		{
			ChangeSetting(SelectedRow, 1);
		}
	}
	else if (bBack)
	{
		CloseSettings();
	}

	return FReply::Handled();
}

FReply UMainMenuWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	FVector2D StagePosition;

	if (Pending == EPending::None && ToStage(InGeometry, InMouseEvent, StagePosition))
	{
		if (Page == EPage::Main)
		{
			const int32 Item = ItemAt(StagePosition);

			if (Item != INDEX_NONE)
			{
				SelectItem(Item, true);
			}
		}
		else
		{
			const int32 Row = RowAt(StagePosition);

			if (Row != INDEX_NONE)
			{
				SelectRow(Row, true);
			}
		}
	}

	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

FReply UMainMenuWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return KeepFocus(HandleClick(InGeometry, InMouseEvent));
}

FReply UMainMenuWidget::NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// A quick second click arrives as a double click; treat it as the click it is, so values can be clicked through fast
	return KeepFocus(HandleClick(InGeometry, InMouseEvent));
}

FReply UMainMenuWidget::KeepFocus(FReply Reply)
{
	return Reply.SetUserFocus(TakeWidget(), EFocusCause::Mouse);
}

FReply UMainMenuWidget::HandleClick(const FGeometry& WidgetGeometry, const FPointerEvent& MouseEvent)
{
	using namespace MainMenuLayout;

	if (Pending != EPending::None)
	{
		return FReply::Handled();
	}

	const FKey Button = MouseEvent.GetEffectingButton();

	if (Page == EPage::Settings && Button == EKeys::RightMouseButton)
	{
		CloseSettings();
		return FReply::Handled();
	}

	FVector2D StagePosition;
	const bool bOnStage = ToStage(WidgetGeometry, MouseEvent, StagePosition);

	UE_LOG(LogHorror_Game, Verbose, TEXT("Main menu click: %s at stage (%.0f, %.0f), item %d, row %d"),
		*Button.ToString(), StagePosition.X, StagePosition.Y, bOnStage ? ItemAt(StagePosition) : INDEX_NONE, bOnStage ? RowAt(StagePosition) : INDEX_NONE);

	if (Button != EKeys::LeftMouseButton || !bOnStage)
	{
		return FReply::Handled();
	}

	if (Page == EPage::Main)
	{
		const int32 Item = ItemAt(StagePosition);

		if (Item != INDEX_NONE)
		{
			SelectItem(Item, false);
			ActivateItem(Item);
		}

		return FReply::Handled();
	}

	const int32 Row = RowAt(StagePosition);

	if (Row == INDEX_NONE || !IsRowEnabled(Row))
	{
		return FReply::Handled();
	}

	SelectRow(Row, false);

	if (Row == Row_Back)
	{
		CloseSettings();
	}
	else
	{
		// The left arrow steps back; anywhere else on the row steps forward
		const bool bOnLeftArrow = FMath::Abs(StagePosition.X - (ValueCentreX - ArrowOffset)) <= ArrowHitHalfWidth;
		ChangeSetting(Row, bOnLeftArrow ? -1 : 1);
	}

	return FReply::Handled();
}

bool UMainMenuWidget::ToStage(const FGeometry& WidgetGeometry, const FPointerEvent& MouseEvent, FVector2D& OutStage) const
{
	using namespace MainMenuLayout;

	// Worked out from the menu's own geometry, which every mouse event carries, rather than from
	// the stage's cached geometry, which is only as fresh as the last paint. The stage is the
	// painting scaled to cover the menu and centred on it, exactly as the scale box lays it out.
	const FVector2D Size = WidgetGeometry.GetLocalSize();

	if (Size.X <= 0.0f || Size.Y <= 0.0f)
	{
		return false;
	}

	const float Scale = FMath::Max(Size.X / StageWidth, Size.Y / StageHeight);
	const FVector2D Offset = (Size - FVector2D(StageWidth, StageHeight) * Scale) * 0.5f;
	const FVector2D Local = WidgetGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());

	OutStage = (Local - Offset) / Scale;
	return true;
}

int32 UMainMenuWidget::ItemAt(const FVector2D& StagePosition) const
{
	using namespace MainMenuLayout;

	if (StagePosition.X < ItemHitLeft || StagePosition.X > ItemHitRight)
	{
		return INDEX_NONE;
	}

	for (int32 Item = 0; Item < ItemY.Num(); ++Item)
	{
		if (IsItemEnabled(Item) && FMath::Abs(StagePosition.Y - ItemY[Item]) <= ItemHitHalfHeight)
		{
			return Item;
		}
	}

	return INDEX_NONE;
}

int32 UMainMenuWidget::RowAt(const FVector2D& StagePosition) const
{
	using namespace MainMenuLayout;

	if (StagePosition.X < RowHitLeft || StagePosition.X > RowHitRight)
	{
		return INDEX_NONE;
	}

	for (int32 Row = 0; Row < Row_Count; ++Row)
	{
		if (FMath::Abs(StagePosition.Y - RowY(Row)) <= RowHitHalfHeight)
		{
			return Row;
		}
	}

	return INDEX_NONE;
}

// ---------------------------------------------------------------------------------------------
// Main page

float UMainMenuWidget::ItemTargetY(int32 Item) const
{
	using namespace MainMenuLayout;

	return FirstItemY + Item * ItemSpacing + (Item > SelectedItem ? SelectedGap : 0.0f);
}

bool UMainMenuWidget::IsItemEnabled(int32 Item) const
{
	return Item == Item_Continue ? bContinueAvailable : (Item >= 0 && Item < Item_Count);
}

void UMainMenuWidget::SelectItem(int32 Item, bool bPlaySound)
{
	if (Item == SelectedItem || !IsItemEnabled(Item))
	{
		return;
	}

	SelectedItem = Item;

	if (bPlaySound)
	{
		PlayUISound(MoveSound);
	}

	RefreshMain();
}

void UMainMenuWidget::StepItem(int32 Direction)
{
	for (int32 Step = 1; Step < Item_Count; ++Step)
	{
		const int32 Candidate = (SelectedItem + Direction * Step + Item_Count * Step) % Item_Count;

		if (IsItemEnabled(Candidate))
		{
			SelectItem(Candidate, true);
			return;
		}
	}
}

void UMainMenuWidget::ActivateItem(int32 Item)
{
	if (Pending != EPending::None || !IsItemEnabled(Item))
	{
		return;
	}

	switch (Item)
	{
	case Item_NewGame:
		if (NewGameLevel.IsNull())
		{
			UE_LOG(LogHorror_Game, Error, TEXT("Main menu: no level is set for a new game."));
			return;
		}

		PendingLevel = NewGameLevel.ToSoftObjectPath().GetLongPackageName();

		// Starting over: the checkpoint from a run before this one is no longer where "continue" should go
		if (UGameplayStatics::DoesSaveGameExist(UHorrorSaveGame::GetSlotName(), UHorrorSaveGame::UserIndex))
		{
			UGameplayStatics::DeleteGameInSlot(UHorrorSaveGame::GetSlotName(), UHorrorSaveGame::UserIndex);
		}

		PlayUISound(ConfirmSound);
		BeginLeave(EPending::OpenLevel);
		break;

	case Item_Continue:
		PendingLevel = ContinueLevel;
		PlayUISound(ConfirmSound);
		BeginLeave(EPending::OpenLevel);
		break;

	case Item_Settings:
		PlayUISound(ConfirmSound);
		OpenSettings();
		break;

	case Item_Quit:
		PlayUISound(ConfirmSound);
		BeginLeave(EPending::Quit);
		break;

	default:
		break;
	}
}

void UMainMenuWidget::RefreshMain()
{
	for (int32 Item = 0; Item < ItemTexts.Num(); ++Item)
	{
		if (ItemTexts[Item])
		{
			const FLinearColor& Colour = !IsItemEnabled(Item) ? DisabledColor : (Item == SelectedItem ? SelectedColor : NormalColor);
			ItemTexts[Item]->SetColorAndOpacity(FSlateColor(Colour));
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Settings page

float UMainMenuWidget::RowY(int32 Row)
{
	using namespace MainMenuLayout;

	return FirstRowY + Row * RowSpacing + (Row == Row_Back ? BackGap : 0.0f);
}

void UMainMenuWidget::OpenSettings()
{
	Page = EPage::Settings;
	GatherResolutions();

	SelectedRow = Row_WindowMode;

	for (int32 Row = 0; Row < Row_Count; ++Row)
	{
		if (IsRowEnabled(Row))
		{
			SelectedRow = Row;
			break;
		}
	}

	if (MainPage)
	{
		MainPage->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (SettingsPage)
	{
		SettingsPage->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	if (Shade)
	{
		Shade->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	SetHint(TEXT("ESC"), TEXT("뒤로"));
	bSnapLayout = true;
	RefreshSettings();
}

void UMainMenuWidget::CloseSettings()
{
	if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		Settings->SaveSettings();
	}

	Page = EPage::Main;

	if (MainPage)
	{
		MainPage->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	if (SettingsPage)
	{
		SettingsPage->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (Shade)
	{
		Shade->SetVisibility(ESlateVisibility::Collapsed);
	}

	PlayUISound(ConfirmSound);
	SetHint(TEXT("ENTER"), TEXT("시작"));
	bSnapLayout = true;
	RefreshMain();
}

bool UMainMenuWidget::IsRowEnabled(int32 Row) const
{
	const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;

	switch (Row)
	{
	case Row_Back:
		return true;

	case Row_Resolution:
		// Borderless always runs at the desktop's size, so there is nothing to choose
		return Settings && Resolutions.Num() > 0 && Settings->GetFullscreenMode() != EWindowMode::WindowedFullscreen;

	case Row_Volume:
	case Row_Sensitivity:
		return UHorrorGameUserSettings::Get() != nullptr;

	default:
		return Settings != nullptr;
	}
}

void UMainMenuWidget::SelectRow(int32 Row, bool bPlaySound)
{
	if (Row == SelectedRow || !IsRowEnabled(Row))
	{
		return;
	}

	SelectedRow = Row;

	if (bPlaySound)
	{
		PlayUISound(MoveSound);
	}

	RefreshSettings();
}

void UMainMenuWidget::StepRow(int32 Direction)
{
	for (int32 Step = 1; Step < Row_Count; ++Step)
	{
		const int32 Candidate = (SelectedRow + Direction * Step + Row_Count * Step) % Row_Count;

		if (IsRowEnabled(Candidate))
		{
			SelectRow(Candidate, true);
			return;
		}
	}
}

void UMainMenuWidget::GatherResolutions()
{
	Resolutions.Reset();

	TArray<FIntPoint> Supported;
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Supported);

	for (const FIntPoint& Size : Supported)
	{
		if (Size.X >= 1024 && Size.Y >= 576)
		{
			Resolutions.AddUnique(Size);
		}
	}

	// Whatever the game runs at now is always on the list, even if the monitor did not offer it
	if (const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		const FIntPoint Current = Settings->GetScreenResolution();

		if (Current.X > 0 && Current.Y > 0)
		{
			Resolutions.AddUnique(Current);
		}
	}

	Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B)
	{
		return A.X != B.X ? A.X < B.X : A.Y < B.Y;
	});
}

FString UMainMenuWidget::DescribeSetting(int32 Row) const
{
	const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	const UHorrorGameUserSettings* HorrorSettings = UHorrorGameUserSettings::Get();

	switch (Row)
	{
	case Row_WindowMode:
		if (!Settings)
		{
			return FString();
		}

		switch (Settings->GetFullscreenMode())
		{
		case EWindowMode::Fullscreen:
			return TEXT("전체 화면");
		case EWindowMode::WindowedFullscreen:
			return TEXT("창 전체 화면");
		default:
			return TEXT("창 모드");
		}

	case Row_Resolution:
	{
		if (!Settings)
		{
			return FString();
		}

		const FIntPoint Size = Settings->GetFullscreenMode() == EWindowMode::WindowedFullscreen ? Settings->GetDesktopResolution() : Settings->GetScreenResolution();
		return FString::Printf(TEXT("%d × %d"), Size.X, Size.Y);
	}

	case Row_Quality:
	{
		static const TCHAR* LevelNames[MainMenuLayout::QualityLevelCount] = { TEXT("낮음"), TEXT("보통"), TEXT("높음"), TEXT("매우 높음"), TEXT("시네마틱") };
		const int32 Level = Settings ? Settings->GetOverallScalabilityLevel() : INDEX_NONE;

		// The engine reports -1 when the individual quality groups no longer agree on one level
		return (Level >= 0 && Level < MainMenuLayout::QualityLevelCount) ? LevelNames[Level] : TEXT("사용자 지정");
	}

	case Row_VSync:
		return Settings && Settings->IsVSyncEnabled() ? TEXT("켬") : TEXT("끔");

	case Row_Volume:
		return HorrorSettings ? FString::Printf(TEXT("%d%%"), FMath::RoundToInt(HorrorSettings->GetMasterVolume() * 100.0f)) : FString(TEXT("-"));

	case Row_Sensitivity:
		return HorrorSettings ? FString::Printf(TEXT("%.1f"), HorrorSettings->GetMouseSensitivity()) : FString(TEXT("-"));

	default:
		return FString();
	}
}

void UMainMenuWidget::ChangeSetting(int32 Row, int32 Direction)
{
	using namespace MainMenuLayout;

	UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	UHorrorGameUserSettings* HorrorSettings = UHorrorGameUserSettings::Get();

	if (!Settings || Row == Row_Back || !IsRowEnabled(Row))
	{
		return;
	}

	auto Wrap = [](int32 Value, int32 Count)
	{
		return ((Value % Count) + Count) % Count;
	};

	switch (Row)
	{
	case Row_WindowMode:
	{
		static const EWindowMode::Type Modes[] = { EWindowMode::Fullscreen, EWindowMode::WindowedFullscreen, EWindowMode::Windowed };
		constexpr int32 ModeCount = 3;

		int32 Index = 0;

		for (int32 Mode = 0; Mode < ModeCount; ++Mode)
		{
			if (Modes[Mode] == Settings->GetFullscreenMode())
			{
				Index = Mode;
			}
		}

		const EWindowMode::Type NewMode = Modes[Wrap(Index + Direction, ModeCount)];
		Settings->SetFullscreenMode(NewMode);

		if (NewMode == EWindowMode::WindowedFullscreen)
		{
			Settings->SetScreenResolution(Settings->GetDesktopResolution());
		}

		Settings->ApplyResolutionSettings(false);
		Settings->ConfirmVideoMode();
		Settings->SaveSettings();
		break;
	}

	case Row_Resolution:
	{
		int32 Index = Resolutions.IndexOfByKey(Settings->GetScreenResolution());

		if (Index == INDEX_NONE)
		{
			Index = 0;
		}

		Settings->SetScreenResolution(Resolutions[Wrap(Index + Direction, Resolutions.Num())]);
		Settings->ApplyResolutionSettings(false);
		Settings->ConfirmVideoMode();
		Settings->SaveSettings();
		break;
	}

	case Row_Quality:
	{
		const int32 Level = Settings->GetOverallScalabilityLevel();
		const int32 NewLevel = Level < 0 ? (Direction > 0 ? 0 : QualityLevelCount - 1) : Wrap(Level + Direction, QualityLevelCount);
		Settings->SetOverallScalabilityLevel(NewLevel);
		Settings->ApplyNonResolutionSettings();
		Settings->SaveSettings();
		break;
	}

	case Row_VSync:
		Settings->SetVSyncEnabled(!Settings->IsVSyncEnabled());
		Settings->ApplyNonResolutionSettings();
		Settings->SaveSettings();
		break;

	case Row_Volume:
		if (HorrorSettings)
		{
			// Rounded to the step, so repeated steps never drift to 69% or 101%
			HorrorSettings->SetMasterVolume(FMath::RoundToFloat((HorrorSettings->GetMasterVolume() + VolumeStep * Direction) / VolumeStep) * VolumeStep);
			HorrorSettings->ApplyAudio(this);
			HorrorSettings->SaveSettings();
		}
		break;

	case Row_Sensitivity:
		if (HorrorSettings)
		{
			HorrorSettings->SetMouseSensitivity(FMath::RoundToFloat((HorrorSettings->GetMouseSensitivity() + SensitivityStep * Direction) / SensitivityStep) * SensitivityStep);
			HorrorSettings->SaveSettings();
		}
		break;

	default:
		break;
	}

	PlayUISound(MoveSound);
	RefreshSettings();
}

void UMainMenuWidget::RefreshSettings()
{
	for (int32 Row = 0; Row < Row_Count; ++Row)
	{
		const bool bEnabled = IsRowEnabled(Row);
		const bool bSelected = Row == SelectedRow;
		const FLinearColor& Colour = !bEnabled ? DisabledColor : (bSelected ? SelectedColor : NormalColor);

		if (RowLabels.IsValidIndex(Row) && RowLabels[Row])
		{
			RowLabels[Row]->SetColorAndOpacity(FSlateColor(Colour));
		}

		if (RowValues.IsValidIndex(Row) && RowValues[Row])
		{
			RowValues[Row]->SetText(FText::FromString(DescribeSetting(Row)));
			RowValues[Row]->SetColorAndOpacity(FSlateColor(Colour));
		}

		// Arrows only on the row being changed, so the page reads as a list rather than a wall of controls
		const ESlateVisibility ArrowVisibility = (bSelected && bEnabled) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;

		if (RowLeftArrows.IsValidIndex(Row) && RowLeftArrows[Row])
		{
			RowLeftArrows[Row]->SetVisibility(ArrowVisibility);
		}

		if (RowRightArrows.IsValidIndex(Row) && RowRightArrows[Row])
		{
			RowRightArrows[Row]->SetVisibility(ArrowVisibility);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Leaving

void UMainMenuWidget::BeginLeave(EPending Action)
{
	Pending = Action;
	PendingElapsed = 0.0f;

	if (AmbienceComponent)
	{
		AmbienceComponent->FadeOut(FMath::Max(FadeOutTime, 0.05f), 0.0f);
	}
}

void UMainMenuWidget::FinishLeave()
{
	if (Pending == EPending::OpenLevel)
	{
		RestoreGameInput();
		UGameplayStatics::OpenLevel(this, FName(*PendingLevel));
	}
	else if (Pending == EPending::Quit)
	{
		UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
	}
}

void UMainMenuWidget::RestoreGameInput()
{
	// The viewport keeps its input mode across a level change, so the next level would otherwise
	// start with the mouse free and the look keys dead
	if (APlayerController* PlayerController = GetOwningPlayer())
	{
		PlayerController->SetInputMode(FInputModeGameOnly());
		PlayerController->SetShowMouseCursor(false);
	}
}

void UMainMenuWidget::HandleAmbienceFinished()
{
	// The drone may not be a looping asset; start it again until the menu is on its way out
	if (Pending == EPending::None && AmbienceComponent)
	{
		AmbienceComponent->Play();
	}
}

void UMainMenuWidget::PlayUISound(USoundBase* Sound) const
{
	if (Sound)
	{
		UGameplayStatics::PlaySound2D(this, Sound);
	}
}

void UMainMenuWidget::SetHint(const FString& Key, const FString& Action)
{
	if (HintKeyText)
	{
		HintKeyText->SetText(FText::FromString(Key));
	}

	if (HintActionText)
	{
		HintActionText->SetText(FText::FromString(Action));
	}
}
