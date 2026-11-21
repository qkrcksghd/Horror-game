// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MainMenuWidget.generated.h"

class UAudioComponent;
class UCanvasPanel;
class UFont;
class UImage;
class USoundBase;
class UTextBlock;
class UTexture2D;
class UWorld;

/**
 *  The title screen: the painted house, and the menu down its left side.
 *
 *  The painting already carries the title, so this lays out only what can be acted on: the four
 *  items, the marker and underline on the chosen one, the key hint, and a settings page that takes
 *  the menu's place. All of it is placed in the painting's own 1920 by 1080 frame and scaled with
 *  it, so the menu stays where the art expects it whatever the screen's shape.
 *
 *  Mouse, keyboard and pad all work. Hover or the arrow keys choose, a click or Enter acts, and
 *  Esc, Backspace or a right click goes back from the settings.
 *
 *  Like the subtitle band it builds its own layout. A widget blueprint of it supplies the art, the
 *  font and the sounds.
 */
UCLASS()
class HORROR_GAME_API UMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	UMainMenuWidget(const FObjectInitializer& ObjectInitializer);

	/** The painted scene, title included, with the menu painted out */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look")
	TObjectPtr<UTexture2D> BackgroundTexture;

	/** White, solid on the left and fading out to the right. Tinted for the line under the chosen item. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look")
	TObjectPtr<UTexture2D> UnderlineTexture;

	/** White, solid and then fading. Tinted dark behind the settings so their text reads over the trees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look")
	TObjectPtr<UTexture2D> ShadeTexture;

	/** The small triangle beside the chosen item. Mirrored, it is also the left arrow on a setting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look")
	TObjectPtr<UTexture2D> MarkerTexture;

	/** Everything on screen is set in this. Without it the engine font is used, which has no serif Hangul. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look")
	TObjectPtr<UFont> MenuFont;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look", meta=(ClampMin="4"))
	int32 ItemFontSize = 28;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look", meta=(ClampMin="4"))
	int32 SettingFontSize = 19;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look", meta=(ClampMin="4"))
	int32 HintKeyFontSize = 13;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look", meta=(ClampMin="4"))
	int32 HintFontSize = 18;

	/** Extra space between letters, in thousandths of the font's size */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look")
	int32 LetterSpacing = 80;

	/** The chosen item. These colours are measured off the concept art. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look")
	FLinearColor SelectedColor;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look")
	FLinearColor NormalColor;

	/** An item that cannot be chosen right now, such as continue with nothing saved */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look")
	FLinearColor DisabledColor;

	/** The marker and the arrows */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look")
	FLinearColor AccentColor;

	/** The line under the chosen item: the accent, a little brighter, since it is only a pixel or two thick */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Look")
	FLinearColor UnderlineColor;

	/** Where a new game starts */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Flow")
	TSoftObjectPtr<UWorld> NewGameLevel;

	/** Seconds to come up out of black when the menu opens */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Flow", meta=(ClampMin="0.0"))
	float FadeInTime = 1.5f;

	/** Seconds to go to black before leaving for a level or quitting */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Flow", meta=(ClampMin="0.0"))
	float FadeOutTime = 1.0f;

	/** Played on a loop under the menu. Optional. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Sound")
	TObjectPtr<USoundBase> AmbienceSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Sound", meta=(ClampMin="0.0"))
	float AmbienceVolume = 0.5f;

	/** When the chosen item or setting changes. Optional. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Sound")
	TObjectPtr<USoundBase> MoveSound;

	/** When an item is acted on. Optional. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main Menu|Sound")
	TObjectPtr<USoundBase> ConfirmSound;

protected:

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:

	enum class EPage : uint8 { Main, Settings };
	enum class EPending : uint8 { None, OpenLevel, Quit };

	/** Main page items, top to bottom */
	enum EItem : int32 { Item_NewGame, Item_Continue, Item_Settings, Item_Quit, Item_Count };

	/** Settings page rows, top to bottom */
	enum ERow : int32 { Row_WindowMode, Row_Resolution, Row_Quality, Row_VSync, Row_Volume, Row_Sensitivity, Row_Back, Row_Count };

	void BuildLayout();
	UTextBlock* AddText(UCanvasPanel* Parent, const FString& Text, int32 Size, float X, float Y, const FVector2D& Alignment);
	FSlateFontInfo MakeFont(int32 Size) const;

	// Main page
	bool IsItemEnabled(int32 Item) const;
	void SelectItem(int32 Item, bool bPlaySound);
	void StepItem(int32 Direction);
	void ActivateItem(int32 Item);
	void RefreshMain();
	float ItemTargetY(int32 Item) const;

	// Settings page
	void OpenSettings();
	void CloseSettings();
	bool IsRowEnabled(int32 Row) const;
	void SelectRow(int32 Row, bool bPlaySound);
	void StepRow(int32 Direction);
	void ChangeSetting(int32 Row, int32 Direction);
	void RefreshSettings();
	void GatherResolutions();
	FString DescribeSetting(int32 Row) const;
	static float RowY(int32 Row);

	// Leaving
	void BeginLeave(EPending Action);
	void FinishLeave();
	void RestoreGameInput();

	void PlayUISound(USoundBase* Sound) const;
	void SetHint(const FString& Key, const FString& Action);

	/** The mouse in the painting's 1920 by 1080 frame, given the menu's own geometry. False before it has a size. */
	bool ToStage(const FGeometry& WidgetGeometry, const FPointerEvent& MouseEvent, FVector2D& OutStage) const;
	int32 ItemAt(const FVector2D& StagePosition) const;
	int32 RowAt(const FVector2D& StagePosition) const;
	FReply HandleClick(const FGeometry& WidgetGeometry, const FPointerEvent& MouseEvent);

	/** Clicks hand keyboard focus back to the menu, so the arrow keys keep working after the mouse */
	FReply KeepFocus(FReply Reply);

	UFUNCTION()
	void HandleAmbienceFinished();

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> Stage;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> MainPage;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> SettingsPage;

	UPROPERTY(Transient)
	TObjectPtr<UImage> Shade;

	UPROPERTY(Transient)
	TObjectPtr<UImage> Marker;

	UPROPERTY(Transient)
	TObjectPtr<UImage> Underline;

	UPROPERTY(Transient)
	TObjectPtr<UImage> FadeOverlay;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> HintKeyText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> HintActionText;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> ItemTexts;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> RowLabels;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> RowValues;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UImage>> RowLeftArrows;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UImage>> RowRightArrows;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> AmbienceComponent;

	EPage Page = EPage::Main;
	int32 SelectedItem = Item_NewGame;
	int32 SelectedRow = Row_WindowMode;

	bool bContinueAvailable = false;
	FString ContinueLevel;

	/** Screen sizes the settings step through, smallest first */
	TArray<FIntPoint> Resolutions;

	/** Items ease toward where the selection wants them; these are where they are this frame */
	TArray<float> ItemY;
	float MarkerY = 0.0f;
	float UnderlineY = 0.0f;
	bool bSnapLayout = true;

	float FadeAlpha = 1.0f;
	EPending Pending = EPending::None;
	FString PendingLevel;
	float PendingElapsed = 0.0f;
	bool bLeft = false;
};
