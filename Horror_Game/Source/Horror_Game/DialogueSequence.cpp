// Copyright Epic Games, Inc. All Rights Reserved.

#include "DialogueSequence.h"
#include "FaceExpressionComponent.h"
#include "FrequencyZone.h"
#include "HouseDoor.h"
#include "LevelTransitionZone.h"
#include "PlayerLeash.h"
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

	GatherLines(Lines);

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
	GatherLines(All);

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

float ADialogueSequence::GetTimeUntilLine(int32 Number) const
{
	if (!bPlaying || Number == 0)
	{
		return -1.0f;
	}

	const int32 Target = IndexOfLine(Number);
	if (!Lines.IsValidIndex(Target))
	{
		return -1.0f;
	}
	if (Target <= LineIndex)
	{
		return 0.0f;
	}

	// What is left of the line that is up (or of the lead-in before the first), then each line between
	return FMath::Max(TimeLeft, 0.0f) + TimeOfLines(LineIndex + 1, Target);
}

float ADialogueSequence::GetTimeFromLine(int32 Number) const
{
	const int32 First = IndexOfLine(Number);
	return Lines.IsValidIndex(First) ? TimeOfLines(First, Lines.Num()) : -1.0f;
}

float ADialogueSequence::GetTimeUntilEnd() const
{
	return bPlaying ? FMath::Max(TimeLeft, 0.0f) + TimeOfLines(LineIndex + 1, Lines.Num()) : -1.0f;
}

float ADialogueSequence::TimeOfLines(int32 First, int32 End) const
{
	float Time = 0.0f;
	for (int32 Index = FMath::Max(First, 0); Index < FMath::Min(End, Lines.Num()); ++Index)
	{
		// A hole in the table is passed over at once, as Advance does
		if (const FDialogueLine* Line = Lines[Index])
		{
			Time += HoldFor(*Line) + Line->PauseAfter + GapBetweenLines;
		}
	}
	return Time;
}

void ADialogueSequence::GatherLines(TArray<FDialogueLine*>& OutLines) const
{
	OutLines.Reset();

	if (!Script)
	{
		return;
	}

	TArray<FDialogueLine*> All;
	Script->GetAllRows<FDialogueLine>(TEXT("DialogueSequence"), All);

	const int32 First = FMath::Max(FirstLine, 1) - 1;
	const int32 Last = LastLine > 0 ? FMath::Min(LastLine, All.Num()) : All.Num();

	for (int32 Row = First; Row < Last; ++Row)
	{
		OutLines.Add(All[Row]);
	}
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
	bHeldForPlayer = false;
	HoldDoors(true);

	if (Subtitle)
	{
		Subtitle->Clear();
	}

	// Whoever is meant to be walking through this conversation sets off now, not at the end of it
	RunMoves(MoveOnStart);

	// And whatever happens in the lead-in, before anyone has said a word
	RunCues(0);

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
	bHeldForPlayer = false;
	HoldDoors(false);

	if (Subtitle)
	{
		Subtitle->Clear();
	}

	RelaxFaces();
}

void ADialogueSequence::ShowExpression(const FDialogueLine& Line)
{
	if (Line.Expression.IsNone())
	{
		return;
	}

	UFaceExpressionComponent* Face = UFaceExpressionComponent::FindSpeaker(this, Line.Speaker.ToString());
	if (!Face)
	{
		return;
	}

	Face->SetExpression(Line.Expression);

	for (TPair<TWeakObjectPtr<UFaceExpressionComponent>, FName>& Touched : TouchedFaces)
	{
		if (Touched.Key.Get() == Face)
		{
			Touched.Value = Face->GetExpression();
			return;
		}
	}
	TouchedFaces.Emplace(Face, Face->GetExpression());
}

void ADialogueSequence::RelaxFaces()
{
	for (const TPair<TWeakObjectPtr<UFaceExpressionComponent>, FName>& Touched : TouchedFaces)
	{
		// Only a face still wearing what this scene gave it; another scene may have moved it on since
		UFaceExpressionComponent* Face = Touched.Key.Get();
		if (Face && Face->GetExpression() == Touched.Value)
		{
			Face->RelaxAfter(Face->RelaxDelay);
		}
	}
	TouchedFaces.Reset();
}

void ADialogueSequence::Skip()
{
	if (bPlaying)
	{
		TimeLeft = 0.0f;
	}
}

void ADialogueSequence::Finish()
{
	if (!bPlaying)
	{
		return;
	}

	// The lines go unsaid, but what they would have set off on the way still happens
	const int32 FirstRow = FMath::Max(FirstLine, 1);
	for (int32 Index = LineIndex + 1; Index < Lines.Num(); ++Index)
	{
		RunCues(FirstRow + Index);
	}

	LineIndex = Lines.Num() - 1;
	Advance();
}

void ADialogueSequence::JumpToLine(int32 Number, float LeadIn)
{
	const int32 Target = IndexOfLine(Number);
	if (!bPlaying || !Lines.IsValidIndex(Target) || Target <= LineIndex)
	{
		return;
	}

	// The lines passed over go unsaid, but what they would have set off still happens
	const int32 FirstRow = FMath::Max(FirstLine, 1);
	for (int32 Index = LineIndex + 1; Index < Target; ++Index)
	{
		RunCues(FirstRow + Index);
	}

	// Whatever was up belongs to the part left out
	if (Subtitle)
	{
		Subtitle->Clear();
	}

	// Advance moves on to the one after the line that is up, so stand just short of the target
	LineIndex = Target - 1;
	TimeLeft = FMath::Max(LeadIn, 0.0f);
	if (TimeLeft <= 0.0f)
	{
		Advance();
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
			// The timer belongs to the game instance and outlives the level, so a delayed move still
			// pending when the level changes would otherwise go off on actors that are already gone
			FTimerHandle Unused;
			TWeakObjectPtr<ASplineFollower> Walker = Move.Walker;
			TWeakObjectPtr<AActor> Leg = Move.Path;
			const bool bHasLeg = Move.Path != nullptr;
			GetWorldTimerManager().SetTimer(Unused, FTimerDelegate::CreateWeakLambda(this, [Walker, Leg, bHasLeg]()
				{
					ASplineFollower* W = Walker.Get();
					if (!W)
					{
						return;
					}
					if (!bHasLeg)
					{
						W->StartMoving();
					}
					else if (AActor* L = Leg.Get())
					{
						W->SetPath(L);
					}
				}), Move.Delay, false);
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

		// Held weakly: a delayed cue can still be pending when the level changes under it
		TWeakObjectPtr<AActor> WeakWho = Cue.Actor;
		TWeakObjectPtr<AActor> WeakWhere = Cue.PlaceAt;
		TWeakObjectPtr<AActor> WeakRoute = Cue.Path;
		const bool bShow = Cue.bVisible;
		const float Pace = Cue.Speed;
		const EScriptedGait Gait = Cue.Gait;
		const bool bApproach = Cue.bApproachPlayer;
		const EScriptedDoor DoorMove = Cue.Door;
		const bool bAtOnce = Cue.bSetOffAtOnce;

		auto Fire = [WeakWho, WeakWhere, WeakRoute, bShow, Pace, Gait, bApproach, DoorMove, bAtOnce]()
			{
				AActor* Who = WeakWho.Get();
				AActor* Where = WeakWhere.Get();
				AActor* Route = WeakRoute.Get();
				if (!Who)
				{
					return;
				}

				// A door is swung, never shown or hidden
				if (AHouseDoor* Door = Cast<AHouseDoor>(Who))
				{
					if (DoorMove == EScriptedDoor::Open)
					{
						Door->Open(Where);
					}
					else if (DoorMove == EScriptedDoor::Close)
					{
						Door->Close();
					}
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
					if (bShow && Gait != EScriptedGait::Unchanged)
					{
						Walker->SetCrawling(Gait == EScriptedGait::Crawl);
					}

					// The pace goes to whichever way it is getting about now
					if (bShow && Pace > 0.0f && (Route || bApproach))
					{
						(Walker->IsCrawling() ? Walker->CrawlSpeed : Walker->Speed) = Pace;
					}

					if (bShow && bApproach)
					{
						Walker->ApproachPlayer(Walker->IsCrawling());
					}
					else if (bShow && Route)
					{
						Walker->SetPath(Route);
						if (bAtOnce && Walker->Path.Get() == Route)
						{
							// Standing where the leg begins, so this only cuts the wait
							Walker->JumpTo(0.0f);
						}
					}
					else if (!bShow)
					{
						Walker->StopApproach();
						Walker->StopMoving();
					}
				}
			};

		if (Cue.Delay > 0.0f)
		{
			FTimerHandle Unused;
			GetWorldTimerManager().SetTimer(Unused, FTimerDelegate::CreateWeakLambda(this, Fire), Cue.Delay, false);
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
		bHeldForPlayer = false;
		HoldDoors(false);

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

		for (ALevelTransitionZone* Transition : TransitionsOnFinish)
		{
			if (Transition)
			{
				Transition->Arm();
			}
		}

		RelaxFaces();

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

	ShowExpression(*Line);

	// Cues count rows of the whole table, not of this piece of it
	RunCues(FMath::Max(FirstLine, 1) + LineIndex);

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
		// The player has wandered off: say no more until they are back. The line that was up has had its
		// time, so take it down rather than leave it hanging over the group calling them back.
		if (bWaitForPlayer && APlayerLeash::IsPlayerAwayIn(this))
		{
			if (!bHeldForPlayer)
			{
				bHeldForPlayer = true;
				if (Subtitle)
				{
					Subtitle->Clear();
				}
				UE_LOG(LogHorror_Game, Log, TEXT("'%s' waits for the player before line %d."), *GetNameSafe(this), FMath::Max(FirstLine, 1) + LineIndex + 1);
			}
			return;
		}

		if (bHeldForPlayer)
		{
			bHeldForPlayer = false;
			UE_LOG(LogHorror_Game, Log, TEXT("'%s': the player is back, carrying on."), *GetNameSafe(this));
		}
		Advance();
	}
}

void ADialogueSequence::HoldDoors(bool bHold)
{
	if (bDoorsHeld == bHold)
	{
		return;
	}
	bDoorsHeld = bHold;

	for (AHouseDoor* Door : HoldDoorsWhilePlaying)
	{
		if (Door)
		{
			Door->HoldForScene(bHold);
		}
	}
}
