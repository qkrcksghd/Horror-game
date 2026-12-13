// Copyright Epic Games, Inc. All Rights Reserved.

#include "AnalyzerScreenWidget.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"

UAnalyzerScreenWidget::UAnalyzerScreenWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// The scale as authored. It runs from a clean signal down to an instrument that has given up,
	// and the colour is the part the player reads first: green means walk on, red means turn back.
	Bands = {
		{ 60.00f, TEXT("정상"),       FLinearColor(0.35f, 1.00f, 0.62f), 1 },
		{ 46.00f, TEXT("신호 감쇠"),  FLinearColor(1.00f, 0.86f, 0.25f), 1 },
		{ 37.00f, TEXT("간섭 감지"),  FLinearColor(1.00f, 0.70f, 0.20f), 1 },
		{ 28.00f, TEXT("불안정"),     FLinearColor(1.00f, 0.55f, 0.15f), 1 },
		{ 22.00f, TEXT("왜곡 감지"),  FLinearColor(1.00f, 0.28f, 0.20f), 1 },
		{ 19.50f, TEXT("위험"),       FLinearColor(1.00f, 0.14f, 0.12f), 1 },
		// The last readable step grabs for a second decimal and starts flashing: 18.98 is a reading
		// no meter should be giving, and this one has stopped pretending otherwise.
		{ 18.98f, TEXT("판독 불가"),  FLinearColor(1.00f, 0.05f, 0.05f), 2, 2.0f },
		{  0.00f, TEXT("에러"),       FLinearColor(0.58f, 0.60f, 0.58f), 1, 0.0f, false },
	};

	StandbyLabel = FText::FromString(TEXT("대기"));
	SignalLabel = FText::FromString(TEXT("이상 신호"));
	LockingLabel = FText::FromString(TEXT("신호 고정 중"));
	FoundLabel = FText::FromString(TEXT("이상 지점 확인"));
}

void UAnalyzerScreenWidget::SetAnomaly(float InSignal, float InLock)
{
	AnomalySignal = FMath::Clamp(InSignal, 0.0f, 1.0f);
	AnomalyLock = FMath::Clamp(InLock, 0.0f, 1.0f);

	if (GetAnomalyState() != AnomalyState)
	{
		RefreshReadout();
	}
}

void UAnalyzerScreenWidget::Ping()
{
	SincePing = 0.0f;
}

void UAnalyzerScreenWidget::ShowAnomalyFound()
{
	FoundLeft = FoundHold;
	AnomalySignal = 0.0f;
	AnomalyLock = 0.0f;
	RefreshReadout();
}

UAnalyzerScreenWidget::EAnomalyState UAnalyzerScreenWidget::GetAnomalyState() const
{
	// A screen that has stopped reading cannot claim to have found anything, so ERROR keeps the line
	if (!bScanning || !IsReadable())
	{
		return EAnomalyState::None;
	}
	if (FoundLeft > 0.0f)
	{
		return EAnomalyState::Found;
	}
	if (AnomalyLock > 0.01f)
	{
		return EAnomalyState::Locking;
	}
	if (AnomalySignal >= SignalThreshold)
	{
		return EAnomalyState::Signal;
	}
	return EAnomalyState::None;
}

void UAnalyzerScreenWidget::SetPowered(bool bOn)
{
	if (bPowered == bOn)
	{
		return;
	}

	bPowered = bOn;

	// Switching off drops the sweep with it; a dead screen is not quietly still scanning
	if (!bPowered)
	{
		bScanning = false;
		TimeDead = 0.0f;
	}

	RefreshReadout();
}

void UAnalyzerScreenWidget::SetScanning(bool bOn)
{
	// Nothing to scan with while the screen is dead
	const bool bWanted = bOn && bPowered;

	if (bScanning == bWanted)
	{
		return;
	}

	bScanning = bWanted;

	// The snow is a story about a scan that has failed, so its clock starts when a scan starts
	TimeDead = 0.0f;
	RefreshReadout();
}

void UAnalyzerScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// The screen is built before anything sets a frequency, so show the starting value straight away
	RefreshReadout();
}

void UAnalyzerScreenWidget::SetFrequency(float NewFrequency)
{
	DisplayedFrequency = NewFrequency;
	RefreshReadout();
}

void UAnalyzerScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	WaveTime += InDeltaTime;
	SincePing += InDeltaTime;

	if (FoundLeft > 0.0f)
	{
		FoundLeft -= InDeltaTime;
		if (FoundLeft <= 0.0f)
		{
			RefreshReadout();
		}
	}

	// The snow is on a clock of its own, started by a scan dying and stopped by one coming back
	TimeDead = (bScanning && !IsReadable()) ? TimeDead + InDeltaTime : 0.0f;

	// The text blocks are children of this widget, and UMG draws those above anything painted here,
	// so the snow cannot bury them however high a layer it asks for. They have to go out themselves,
	// which suits the moment anyway: the readout dims away as the snow comes up under it. The blink
	// rides the same dial, so a flashing band and the snow can never argue over who owns the screen.
	// Neither applies to a standby screen, which just sits there.
	const float Readout = bScanning ? (1.0f - GetSnowAmount()) * GetBlink() : 1.0f;
	if (FreqText) { FreqText->SetRenderOpacity(Readout); }
	if (UnitText) { UnitText->SetRenderOpacity(Readout); }
	if (StatusText) { StatusText->SetRenderOpacity(Readout); }
}

float UAnalyzerScreenWidget::GetBlink() const
{
	const FAnalyzerBand& Band = GetBand();
	if (Band.BlinkRate <= 0.0f)
	{
		return 1.0f;
	}

	// A square wave, not a fade: a warning light snaps on and off, it does not breathe
	const float Phase = FMath::Frac(WaveTime * Band.BlinkRate);
	return Phase < FMath::Clamp(BlinkDuty, 0.05f, 0.95f) ? 1.0f : FMath::Clamp(BlinkFloor, 0.0f, 1.0f);
}

float UAnalyzerScreenWidget::GetSnowAmount() const
{
	if (!bScanning || !SnowTexture || TimeDead <= SnowDelay)
	{
		return 0.0f;
	}

	return FMath::Clamp((TimeDead - SnowDelay) / FMath::Max(SnowFadeIn, KINDA_SMALL_NUMBER), 0.0f, 1.0f);
}

const FAnalyzerBand& UAnalyzerScreenWidget::GetBand() const
{
	static const FAnalyzerBand Fallback;

	// A reading belongs to the highest band it still reaches, whatever order the table is in
	const FAnalyzerBand* Best = nullptr;
	for (const FAnalyzerBand& Band : Bands)
	{
		if (DisplayedFrequency >= Band.Floor && (!Best || Band.Floor > Best->Floor))
		{
			Best = &Band;
		}
	}

	if (!Best)
	{
		// Below every band there is nothing left to say but whatever sits at the bottom of the table
		for (const FAnalyzerBand& Band : Bands)
		{
			if (!Best || Band.Floor < Best->Floor)
			{
				Best = &Band;
			}
		}
	}

	return Best ? *Best : Fallback;
}

float UAnalyzerScreenWidget::GetScaleFloor() const
{
	// The scale gives out where the last band that can still be read does
	float Floor = 0.0f;
	bool bFound = false;

	for (const FAnalyzerBand& Band : Bands)
	{
		if (Band.bReadable && (!bFound || Band.Floor < Floor))
		{
			Floor = Band.Floor;
			bFound = true;
		}
	}

	return Floor;
}

FText UAnalyzerScreenWidget::GetStatusLine() const
{
	return GetBand().Label;
}

FLinearColor UAnalyzerScreenWidget::GetReadoutColor() const
{
	return GetBand().Color;
}

bool UAnalyzerScreenWidget::IsReadable() const
{
	return GetBand().bReadable;
}

float UAnalyzerScreenWidget::GetAgitation() const
{
	const float Floor = GetScaleFloor();
	const float Span = FMath::Max(CalmFrequency - Floor, 1.0f);
	const float Calm = FMath::Clamp((DisplayedFrequency - Floor) / Span, 0.0f, 1.0f);
	return 1.0f - Calm;
}

int32 UAnalyzerScreenWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 BaseLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const FVector2D Size = AllottedGeometry.GetLocalSize();

	// The trace and the bar are what a scan looks like. With nothing being scanned there is nothing
	// for them to draw, whether the screen is dark or merely waiting.
	if (!bScanning || Size.X <= 1.0f || Size.Y <= 1.0f)
	{
		return BaseLayer;
	}

	const FAnalyzerBand& Band = GetBand();
	// The trace and the bar are painted here while the text blocks fade themselves, so the blink has
	// to be applied in both places or half the screen would flash and the other half would not
	const float Blink = GetBlink();
	const FLinearColor TraceColor = Band.Color.CopyWithNewOpacity(Band.Color.A * Blink);
	const bool bBroken = !Band.bReadable;
	const float Agitation = GetAgitation();

	const float Left = Size.X * WaveInset;
	const float Right = Size.X * (1.0f - WaveInset);
	const float Mid = Size.Y * (WaveTop + WaveBottom) * 0.5f;
	const float HalfHeight = Size.Y * (WaveBottom - WaveTop) * 0.5f;

	// Further down the scale the trace tightens up, thrashes harder and runs faster
	const int32 Steps = 96;
	const float Cycles = FMath::Lerp(5.0f, 13.0f, Agitation);
	const float Speed = FMath::Lerp(1.6f, 5.0f, Agitation);

	// A source in range roughs the carrier up on top of whatever the room is doing, and each ping
	// kicks it: the trace jumps in time with the sound, harder the closer the source is
	const EAnomalyState Anomaly = GetAnomalyState();
	const bool bSensing = Anomaly == EAnomalyState::Signal || Anomaly == EAnomalyState::Locking;
	const float Kick = bSensing ? FMath::Clamp(1.0f - SincePing / 0.22f, 0.0f, 1.0f) * FMath::Lerp(0.4f, 1.0f, AnomalySignal) : 0.0f;
	const float Noise = FMath::Lerp(0.04f, 0.55f, Agitation) + (bSensing ? AnomalySignal * 0.35f : 0.0f) + Kick * 0.9f;
	const FPaintGeometry Paint = AllottedGeometry.ToPaintGeometry();

	TArray<FVector2D> Run;
	Run.Reserve(Steps + 1);

	auto FlushRun = [&]()
	{
		if (Run.Num() >= 2)
		{
			FSlateDrawElement::MakeLines(OutDrawElements, BaseLayer + 1, Paint, Run, ESlateDrawEffect::None, TraceColor, true, 1.6f);
		}
		Run.Reset();
	};

	for (int32 i = 0; i <= Steps; ++i)
	{
		const float T = static_cast<float>(i) / Steps;
		const float X = FMath::Lerp(Left, Right, T);

		// A clean carrier, roughed up more and more as the frequency falls
		float Sample = FMath::Sin(T * Cycles * 2.0f * PI + WaveTime * Speed);
		Sample += Noise * FMath::PerlinNoise1D(T * 17.0f + WaveTime * Speed * 0.7f);
		Sample = FMath::Clamp(Sample, -1.0f, 1.0f);

		// Once it is past the bottom of the scale the trace stops being a signal at all: it drops
		// to a flat line broken by fragments, which is what ERROR should look like.
		if (bBroken)
		{
			const float Fragment = FMath::PerlinNoise1D(T * 9.0f + FMath::FloorToFloat(WaveTime * 6.0f));
			if (Fragment < 0.1f)
			{
				FlushRun();
				continue;
			}
			Sample = (FMath::Frac(T * 23.0f + WaveTime) > 0.5f ? 0.35f : -0.35f) * Fragment;
		}

		Run.Add(FVector2D(X, Mid - Sample * HalfHeight));
	}
	FlushRun();

	// The activity bar below: full while calm, eaten away as the frequency falls. While a source is
	// in range it becomes the signal meter instead — how strong, and once held on it, how settled —
	// because that is the one thing the player is reading the screen for just then.
	const float BarY = Size.Y * BarCenter;
	float Meter = 1.0f - Agitation;
	float Thickness = 3.0f;
	FLinearColor MeterColor = TraceColor;

	if (Anomaly == EAnomalyState::Locking)
	{
		Meter = AnomalyLock;
		Thickness = 5.0f;
		// Settling flickers, so the bar cannot be mistaken for the plain signal meter
		MeterColor = TraceColor.CopyWithNewOpacity(TraceColor.A * (FMath::Frac(WaveTime * 8.0f) < 0.5f ? 1.0f : 0.45f));
	}
	else if (Anomaly == EAnomalyState::Signal)
	{
		Meter = AnomalySignal;
		Thickness = 3.0f + Kick * 2.0f;
	}
	else if (Anomaly == EAnomalyState::Found)
	{
		Meter = 1.0f;
		Thickness = 5.0f;
	}

	const float Filled = FMath::Lerp(Left, Right, FMath::Clamp(Meter, 0.0f, 1.0f));

	TArray<FVector2D> BarTrack = { FVector2D(Left, BarY), FVector2D(Right, BarY) };
	FSlateDrawElement::MakeLines(OutDrawElements, BaseLayer + 1, Paint, BarTrack, ESlateDrawEffect::None,
		TraceColor.CopyWithNewOpacity(TraceColor.A * 0.25f), true, 1.0f);

	if (Filled > Left + 1.0f)
	{
		TArray<FVector2D> BarFill = { FVector2D(Left, BarY), FVector2D(Filled, BarY) };
		FSlateDrawElement::MakeLines(OutDrawElements, BaseLayer + 2, Paint, BarFill, ESlateDrawEffect::None, MeterColor, true, Thickness);
	}

	// Once the analyzer has been dead a while the picture goes, and snow comes in over everything
	const float Snow = GetSnowAmount();
	if (Snow <= 0.0f)
	{
		return BaseLayer + 2;
	}

	// A different patch of the sheet each frame. Cutting between patches is what real snow does;
	// sliding one patch around would read as a moving pattern, which is the thing to avoid.
	const int32 Frame = FMath::FloorToInt(TimeDead * SnowRate);
	const float Window = FMath::Clamp(SnowWindow, 0.05f, 1.0f);
	const float Span = 1.0f - Window;
	const float U = FMath::Frac(FMath::Sin(Frame * 12.9898f) * 43758.5453f) * Span;
	const float V = FMath::Frac(FMath::Sin(Frame * 78.233f + 4.1414f) * 43758.5453f) * Span;

	FSlateBrush SnowBrush;
	SnowBrush.SetResourceObject(SnowTexture);
	SnowBrush.ImageSize = Size;
	SnowBrush.SetUVRegion(FBox2f(FVector2f(U, V), FVector2f(U + Window, V + Window)));

	// Clear of the text blocks. UMG lays the widget's own children out above whatever this function
	// returns, so the snow has to jump well past them or ERROR shows straight through it.
	const int32 SnowLayer = BaseLayer + 50;

	FSlateDrawElement::MakeBox(OutDrawElements, SnowLayer, Paint, &SnowBrush, ESlateDrawEffect::None,
		FLinearColor(1.0f, 1.0f, 1.0f, Snow));

	return SnowLayer;
}

void UAnalyzerScreenWidget::RefreshReadout()
{
	// Remembered whatever happens below, so SetAnomaly only comes back here when it changes
	AnomalyState = GetAnomalyState();

	// The glass itself, whatever the blueprint drew it with. Hiding the text leaves the backing lit,
	// so the screen is taken down as a whole rather than emptied and left shining.
	SetColorAndOpacity(bPowered
		? FLinearColor::White
		: FLinearColor(DeadGlassTint, DeadGlassTint, DeadGlassTint, 1.0f));

	// Dead glass: nothing is printed on it at all
	if (!bPowered)
	{
		if (FreqText) { FreqText->SetVisibility(ESlateVisibility::Collapsed); }
		if (UnitText) { UnitText->SetVisibility(ESlateVisibility::Collapsed); }
		if (StatusText) { StatusText->SetVisibility(ESlateVisibility::Collapsed); }
		return;
	}

	// On, but nothing has been asked of it yet: one line saying so, and no reading to show
	if (!bScanning)
	{
		if (FreqText) { FreqText->SetVisibility(ESlateVisibility::Collapsed); }
		if (UnitText) { UnitText->SetVisibility(ESlateVisibility::Collapsed); }
		if (StatusText)
		{
			StatusText->SetVisibility(ESlateVisibility::Visible);
			StatusText->SetColorAndOpacity(FSlateColor(StandbyColor));
			StatusText->SetText(StandbyLabel);
		}
		return;
	}

	const FAnalyzerBand& Band = GetBand();
	const FSlateColor Tint(Band.Color);

	if (FreqText) { FreqText->SetVisibility(ESlateVisibility::Visible); }
	if (StatusText) { StatusText->SetVisibility(ESlateVisibility::Visible); }

	// The whole readout takes the band's colour, so the screen can be read at a glance
	if (FreqText)
	{
		FreqText->SetColorAndOpacity(Tint);
		FreqText->SetText(Band.bReadable
			? FText::FromString(FString::Printf(TEXT("%.*f"), FMath::Clamp(Band.Decimals, 0, 3), DisplayedFrequency))
			: FText::FromString(TEXT("ERROR")));
	}

	if (UnitText)
	{
		UnitText->SetColorAndOpacity(Tint);
		// ERROR is not a reading, so it does not take a unit
		UnitText->SetVisibility(Band.bReadable ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	// A source in range takes the status line over: it is what the player is looking for
	if (StatusText)
	{
		StatusText->SetColorAndOpacity(Tint);

		switch (AnomalyState)
		{
		case EAnomalyState::Signal:  StatusText->SetText(SignalLabel); break;
		case EAnomalyState::Locking: StatusText->SetText(LockingLabel); break;
		case EAnomalyState::Found:   StatusText->SetText(FoundLabel); break;
		default:                     StatusText->SetText(Band.Label); break;
		}
	}
}
