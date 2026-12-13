// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AnalyzerScreenWidget.generated.h"

class UTextBlock;
class UTexture2D;

/**
 *  One step on the analyzer's scale.
 *
 *  The instrument does not measure anything real, so what a reading means is authored rather than
 *  derived: the scale is a table, and a reading shows whichever band it falls into. Changing the
 *  wording, the colours or where the steps fall is a content change, not a code change.
 */
USTRUCT(BlueprintType)
struct FAnalyzerBand
{
	GENERATED_BODY()

	/** The lowest reading that still counts as this band */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer")
	float Floor = 0.0f;

	/** The line printed under the trace */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer")
	FText Label;

	/** Everything on the screen is drawn in this: the number, the unit, the line, the trace, the bar */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer")
	FLinearColor Color = FLinearColor(0.35f, 1.0f, 0.62f, 1.0f);

	/**
	 *  How many decimals the number is printed to in this band. The meter reaches for another digit
	 *  as it nears its floor, which is how an instrument looks when it is straining to hold a reading.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer", meta = (ClampMin = "0", ClampMax = "3"))
	int32 Decimals = 1;

	/**
	 *  Blinks a second. Zero holds the readout steady. Anything above makes the whole screen flash,
	 *  which is what an instrument does when it can no longer stand behind the number it is showing.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer", meta = (ClampMin = "0.0", ClampMax = "20.0"))
	float BlinkRate = 0.0f;

	/**
	 *  Clear this on the bottom band. The analyzer then has nothing left to report: the readout
	 *  gives up and prints ERROR instead of a number, and the trace stops being a signal at all.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer")
	bool bReadable = true;

	FAnalyzerBand() = default;

	FAnalyzerBand(float InFloor, const TCHAR* InLabel, const FLinearColor& InColor,
		int32 InDecimals = 1, float InBlinkRate = 0.0f, bool bInReadable = true)
		: Floor(InFloor)
		, Label(FText::FromString(InLabel))
		, Color(InColor)
		, Decimals(InDecimals)
		, BlinkRate(InBlinkRate)
		, bReadable(bInReadable)
	{
	}
};

/**
 *  The environment analyzer's screen.
 *
 *  The widget blueprint supplies the look; this class owns the readout, so the frequency can be
 *  driven from code without a blueprint binding. FreqText, UnitText and StatusText are bound by
 *  name, so the widget blueprint must keep text blocks called exactly that.
 */
UCLASS(abstract)
class HORROR_GAME_API UAnalyzerScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	UAnalyzerScreenWidget(const FObjectInitializer& ObjectInitializer);

protected:

	/** The large frequency readout */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FreqText;

	/** The small unit next to the readout, hidden when there is no reading to put a unit on */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> UnitText;

	/** The single status line under the waveform */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/**
	 *  The waveform and activity bar are drawn rather than laid out, because they have to react
	 *  continuously to the frequency: calm and regular up high, ragged in the middle, broken at the
	 *  bottom of the scale.
	 */
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

public:

	/**
	 *  The scale. A reading takes the highest band it still reaches, so the table can be written in
	 *  any order, but the band with the lowest floor is the one nothing can fall through and should
	 *  be the unreadable one.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Scale")
	TArray<FAnalyzerBand> Bands;

	/** How much of each blink the readout is lit for. The rest of the cycle it sits at BlinkFloor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Scale", meta = (ClampMin = "0.05", ClampMax = "0.95"))
	float BlinkDuty = 0.6f;

	/** How bright a blinking readout is on the dark half of its cycle. Zero blanks the screen outright. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Scale", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BlinkFloor = 0.0f;

	/** Vertical band the waveform occupies, as a fraction of the screen */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Waveform", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WaveTop = 0.47f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Waveform", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WaveBottom = 0.70f;

	/** Side margin, as a fraction of the screen width */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Waveform", meta = (ClampMin = "0.0", ClampMax = "0.4"))
	float WaveInset = 0.07f;

	/** Where the activity bar sits, as a fraction of the screen height. It has to clear the status line. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Waveform", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BarCenter = 0.755f;

	/** Frequency the scale is considered full at */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer")
	float CalmFrequency = 96.0f;

	/**
	 *  A sheet of snow. One frame shows a small window of it, so the sheet wants to be much larger
	 *  than the screen and should be left uncompressed and without mips, or it turns to grey mush.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Snow")
	TObjectPtr<UTexture2D> SnowTexture;

	/** How long the screen holds on ERROR before it gives up and goes to snow */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Snow", meta = (ClampMin = "0.0"))
	float SnowDelay = 5.0f;

	/** How long the snow takes to eat the picture once it starts */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Snow", meta = (ClampMin = "0.0"))
	float SnowFadeIn = 0.5f;

	/**
	 *  How often the snow is re-rolled. Analogue snow runs at the field rate, and much above thirty
	 *  a second stops reading as grain and starts reading as a flat grey haze.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Snow", meta = (ClampMin = "1.0", ClampMax = "120.0"))
	float SnowRate = 30.0f;

	/**
	 *  How much of the sheet one frame shows, as a fraction of it. The smaller the window, the more
	 *  distinct patches there are to cut between, which is what makes the snow boil rather than slide.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Snow", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float SnowWindow = 0.35f;

public:

	/** Frequency the screen is currently showing */
	UPROPERTY(BlueprintReadOnly, Category="Analyzer")
	float DisplayedFrequency = 96.0f;

	/** Whether the device is switched on at all. Off, the screen is dead glass. */
	UPROPERTY(BlueprintReadOnly, Category="Analyzer|Power")
	bool bPowered = false;

	/** Whether it is actually sweeping. Powered but idle, it shows a standby line and nothing else. */
	UPROPERTY(BlueprintReadOnly, Category="Analyzer|Power")
	bool bScanning = false;

	/** The line shown while powered but not scanning */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Power")
	FText StandbyLabel;

	/** The colour the standby screen is drawn in */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Power")
	FLinearColor StandbyColor = FLinearColor(0.35f, 1.0f, 0.62f, 1.0f);

	/**
	 *  How much of the lit glass is left showing once the device is switched off.
	 *
	 *  Blanking the text is not enough to switch a screen off: the glass behind it goes on glowing its
	 *  own colour, and in a house lit only by this device that leaves a panel of light hanging in the
	 *  dark with nothing printed on it. Knocking the whole widget down instead leaves the sheen a dead
	 *  screen has and nothing more. Zero puts it out completely.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Power", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DeadGlassTint = 0.1f;

	/** Status line while something nearby is giving off a signal */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Anomaly")
	FText SignalLabel;

	/** Status line while the device is held on the source and settling on it */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Anomaly")
	FText LockingLabel;

	/** Status line for a moment once the source has been pinned down */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Anomaly")
	FText FoundLabel;

	/** How long FoundLabel stays up */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Anomaly", meta = (ClampMin = "0.1"))
	float FoundHold = 2.5f;

	/** Below this the signal is too faint to mention: the screen goes on reading the room as usual */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analyzer|Anomaly", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SignalThreshold = 0.04f;

	/**
	 *  How strong a hidden source reads from where the device is, 0 to 1, and how far the device has
	 *  settled on it, 0 to 1. Sent every frame something is in range; the bar under the trace shows
	 *  them in place of the room's own agitation.
	 */
	UFUNCTION(BlueprintCallable, Category="Analyzer|Anomaly")
	void SetAnomaly(float InSignal, float InLock);

	/** Kick the trace, in time with the ping the device makes */
	UFUNCTION(BlueprintCallable, Category="Analyzer|Anomaly")
	void Ping();

	/** The source has been pinned down: say so for a moment */
	UFUNCTION(BlueprintCallable, Category="Analyzer|Anomaly")
	void ShowAnomalyFound();

	UFUNCTION(BlueprintPure, Category="Analyzer|Anomaly")
	float GetAnomalySignal() const { return AnomalySignal; }

	/** Switch the glass on or off */
	UFUNCTION(BlueprintCallable, Category="Analyzer|Power")
	void SetPowered(bool bOn);

	/** Start or stop sweeping. Asking a dead screen to scan does nothing. */
	UFUNCTION(BlueprintCallable, Category="Analyzer|Power")
	void SetScanning(bool bOn);

	/** Show a frequency. Past the bottom of the scale the readout reads ERROR instead of a number. */
	UFUNCTION(BlueprintCallable, Category="Analyzer")
	void SetFrequency(float NewFrequency);

	/** The line the screen is currently printing under the trace */
	UFUNCTION(BlueprintPure, Category="Analyzer")
	FText GetStatusLine() const;

	/** The colour the whole readout is currently drawn in */
	UFUNCTION(BlueprintPure, Category="Analyzer")
	FLinearColor GetReadoutColor() const;

	/** False once the reading is past the bottom of the scale */
	UFUNCTION(BlueprintPure, Category="Analyzer")
	bool IsReadable() const;

	/** How long the screen has been unreadable. Resets the moment a reading comes back. */
	UFUNCTION(BlueprintPure, Category="Analyzer|Snow")
	float GetTimeDead() const { return TimeDead; }

	/** 0 while the picture holds, 1 once the snow has taken the screen */
	UFUNCTION(BlueprintPure, Category="Analyzer|Snow")
	float GetSnowAmount() const;

	/** 1 while the readout is lit, BlinkFloor while it is not. Always 1 in a band that does not blink. */
	UFUNCTION(BlueprintPure, Category="Analyzer")
	float GetBlink() const;

private:

	/** The band the current reading falls into, or a plain default if the table is empty */
	const FAnalyzerBand& GetBand() const;

	/** Where the scale gives out: the floor of the lowest band that can still be read */
	float GetScaleFloor() const;

	/** Push DisplayedFrequency and its band into the text blocks */
	void RefreshReadout();

	/** 0 when the analyzer is calm, 1 when it is at the bottom of the scale */
	float GetAgitation() const;

	/** Runs the waveform along; kept off the game clock so it never freezes mid-pause */
	float WaveTime = 0.0f;

	/** Counts up only while the reading is past the bottom of the scale */
	float TimeDead = 0.0f;

	/** What the status line is showing about a source, so it is only rewritten when that changes */
	enum class EAnomalyState : uint8 { None, Signal, Locking, Found };
	EAnomalyState AnomalyState = EAnomalyState::None;
	EAnomalyState GetAnomalyState() const;

	float AnomalySignal = 0.0f;
	float AnomalyLock = 0.0f;
	float FoundLeft = 0.0f;
	float SincePing = 10.0f;
};
