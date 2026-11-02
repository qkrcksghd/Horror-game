// Copyright Epic Games, Inc. All Rights Reserved.

#include "DialogueSequence.h"
#include "FrequencyZone.h"
#include "SplineFollower.h"
#include "SubtitleWidget.h"
#include "Blueprint/UserWidget.h"
#include "Engine/World.h"
#include "Horror_Game.h"
#include "TimerManager.h"

namespace
{
	/**
	 *  How many beats a line takes to say.
	 *
	 *  Korean is counted in syllables, one character each, so the character count is the beat count.
	 *  Latin letters are not: those are counted at roughly three to a beat so that a stray English
	 *  word in the middle of a Korean line does not stretch it out of shape.
	 */
	float CountBeats(const FString& Text)
	{
		int32 Hangul = 0;
		int32 Other = 0;

		for (const TCHAR Ch : Text)
		{
			if (Ch >= 0xAC00 && Ch <= 0xD7A3)
			{
				++Hangul;
			}
			else if (FChar::IsAlnum(Ch))
			{
				++Other;
			}
		}

		return Hangul + Other / 3.0f;
	}
}

ADialogueSequence::ADialogueSequence()
{
	PrimaryActorTick.bCanEverTick = true;

	// Works with nothing set up. Point this at a blueprint of the band to lay it out by hand instead.
	SubtitleClass = USubtitleWidget::StaticClass();
}

void ADialogueSequence::BeginPlay()
{
	Super::BeginPlay();

	if (!Script)
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s' has no script to read. Point it at a data table of dialogue lines."), *GetNameSafe(this));
		SetActorTickEnabled(false);
		return;
	}

	Script->GetAllRows<FDialogueLine>(TEXT("DialogueSequence"), Lines);

	if (SubtitleClass)
	{
		Subtitle = CreateWidget<USubtitleWidget>(GetWorld(), SubtitleClass);

		if (Subtitle)
		{
			Subtitle->AddToViewport();
			Subtitle->Clear();
		}
	}
	else
	{
		UE_LOG(LogHorror_Game, Warning, TEXT("'%s' has no subtitle widget, so its lines have nowhere to appear."), *GetNameSafe(this));
	}

	if (bAutoStart)
	{
		Play();
	}
}

float ADialogueSequence::HoldFor(const FDialogueLine& Line) const
{
	// A row can say exactly how long it wants; otherwise the words decide
	if (Line.HoldSeconds > 0.0f)
	{
		return Line.HoldSeconds;
	}

	const float Beats = CountBeats(Line.Line.ToString());
	return FMath::Max(Beats / FMath::Max(SyllablesPerSecond, 1.0f), MinimumHold);
}

float ADialogueSequence::GetTotalDuration() const
{
	if (!Script)
	{
		return 0.0f;
	}

	TArray<FDialogueLine*> All;
	Script->GetAllRows<FDialogueLine>(TEXT("DialogueSequence"), All);

	float Total = StartDelay;

	for (const FDialogueLine* Line : All)
	{
		if (Line)
		{
			Total += HoldFor(*Line) + Line->PauseAfter + GapBetweenLines;
		}
	}

	return Total;
}

void ADialogueSequence::Play()
{
	if (Lines.Num() == 0)
	{
		return;
	}

	bPlaying = true;
	LineIndex = -1;
	TimeLeft = StartDelay;

	if (Subtitle)
	{
		Subtitle->Clear();
	}

	// Whoever is meant to be walking through this conversation sets off now, not at the end of it
	RunMoves(MoveOnStart);

	// With no lead-in there is nothing to wait for, so the first line goes up this frame
	if (TimeLeft <= 0.0f)
	{
		Advance();
	}
}

void ADialogueSequence::Stop()
{
	bPlaying = false;
	TimeLeft = 0.0f;

	if (Subtitle)
	{
		Subtitle->Clear();
	}
}

void ADialogueSequence::Skip()
{
	if (bPlaying)
	{
		TimeLeft = 0.0f;
	}
}

void ADialogueSequence::RunMoves(const TArray<FScriptedMove>& Moves)
{
	for (const FScriptedMove& Move : Moves)
	{
		if (!Move.Walker)
		{
			continue;
		}

		if (Move.Delay > 0.0f)
		{
			FTimerHandle Unused;
			ASplineFollower* Walker = Move.Walker;
			AActor* Leg = Move.Path;
			GetWorldTimerManager().SetTimer(Unused, [Walker, Leg]()
				{
					if (Walker) { Leg ? Walker->SetPath(Leg) : Walker->StartMoving(); }
				}, Move.Delay, false);
		}
		else
		{
			Move.Path ? Move.Walker->SetPath(Move.Path) : Move.Walker->StartMoving();
		}
	}
}

void ADialogueSequence::RunCues(int32 LineNumber)
{
	for (const FScriptedCue& Cue : Cues)
	{
		if (!Cue.Actor || Cue.OnLine != LineNumber)
		{
			continue;
		}

		AActor* Who = Cue.Actor;
		AActor* Where = Cue.PlaceAt;
		AActor* Route = Cue.Path;
		const bool bShow = Cue.bVisible;
		const float Pace = Cue.Speed;

		auto Fire = [Who, Where, Route, bShow, Pace]()
			{
				if (!Who)
				{
					return;
				}

				// Put it in place before it is seen, never after
				if (bShow && Where)
				{
					Who->SetActorTransform(Where->GetActorTransform());
				}

				Who->SetActorHiddenInGame(!bShow);

				if (ASplineFollower* Walker = Cast<ASplineFollower>(Who))
				{
					if (bShow && Route)
					{
						if (Pace > 0.0f)
						{
							Walker->Speed = Pace;
						}

						Walker->SetPath(Route);
					}
					else if (!bShow)
					{
						Walker->StopMoving();
					}
				}
			};

		if (Cue.Delay > 0.0f)
		{
			FTimerHandle Unused;
			GetWorldTimerManager().SetTimer(Unused, Fire, Cue.Delay, false);
		}
		else
		{
			Fire();
		}
	}
}

void ADialogueSequence::Advance()
{
	++LineIndex;

	if (!Lines.IsValidIndex(LineIndex))
	{
		bPlaying = false;

		if (Subtitle)
		{
			Subtitle->Clear();
		}

		// The scene is over, so whoever was waiting on it walks on to the next one
		RunMoves(MoveOnFinish);

		// And wherever they went is now live, so arriving there starts the next conversation
		for (AFrequencyZone* Zone : ArmOnFinish)
		{
			if (Zone)
			{
				Zone->Arm();
			}
		}

		OnDialogueFinished.Broadcast();
		return;
	}

	const FDialogueLine* Line = Lines[LineIndex];

	if (!Line)
	{
		// A hole in the table is not worth stopping for
		Advance();
		return;
	}

	if (Subtitle)
	{
		Subtitle->ShowLine(Line->Speaker, Line->Line);
	}

	RunCues(LineIndex + 1);

	TimeLeft = HoldFor(*Line) + Line->PauseAfter + GapBetweenLines;
	OnLineShown.Broadcast(*Line, LineIndex);
}

void ADialogueSequence::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bPlaying)
	{
		return;
	}

	TimeLeft -= DeltaSeconds;

	if (TimeLeft <= 0.0f)
	{
		Advance();
	}
}
