// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/DataTable.h"
#include "DialogueSequence.generated.h"

class USubtitleWidget;
class ASplineFollower;

/**
 *  One line of a conversation.
 *
 *  A row in a data table rather than anything in code, because a script is written and rewritten
 *  far more often than the thing that plays it. Reordering the scene is dragging rows around.
 */
USTRUCT(BlueprintType)
struct FDialogueLine : public FTableRowBase
{
	GENERATED_BODY()

	/** Who is speaking. Leave it empty for narration, and the name plate goes away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue")
	FText Speaker;

	/** What they say */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (MultiLine = "true"))
	FText Line;

	/**
	 *  How long to hold it, in seconds. Left at zero it is worked out from the length of the line,
	 *  which is what you want almost always: retiming a scene then means editing the words.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (ClampMin = "0.0"))
	float HoldSeconds = 0.0f;

	/** Silence held after this line before the next one starts */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (ClampMin = "0.0"))
	float PauseAfter = 0.0f;

	/**
	 *  The face the speaker makes as they say it: a row name from their expression table (겁에질림,
	 *  허세, ...). Left empty, they keep whatever face they already had.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue")
	FName Expression;
};

/**
 *  Somebody, and where they go once the talking stops.
 *
 *  Both halves have to be named together. A walker that was only told to set off would carry on
 *  round whatever leg it was last handed, so the leg is handed over at the same moment.
 */
USTRUCT(BlueprintType)
struct FScriptedMove
{
	GENERATED_BODY()

	/** Who moves */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dialogue")
	TObjectPtr<class ASplineFollower> Walker;

	/** The leg they walk. Draw it starting where they are standing when the scene ends. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dialogue")
	TObjectPtr<AActor> Path;

	/**
	 *  Seconds to wait before setting off, so four people leaving a room do not move as one body.
	 *  Half a second between them is enough to read as a group rather than a formation.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (ClampMin = "0.0"))
	float Delay = 0.0f;
};

/** How a cued walker gets about */
UENUM(BlueprintType)
enum class EScriptedGait : uint8
{
	Unchanged,
	Walk,
	Crawl
};

/** What a cue does to a house door: it is never shown or hidden, only swung */
UENUM(BlueprintType)
enum class EScriptedDoor : uint8
{
	None,
	Open,
	Close
};

/**
 *  Something appearing, moving or going away on a particular line.
 *
 *  A ghost is a stage effect, and stage effects are cued off the words. Written here rather than in
 *  the table because the table is the script — rewriting a line should not cost you the haunting.
 */
USTRUCT(BlueprintType)
struct FScriptedCue
{
	GENERATED_BODY()

	/** What appears or goes. Anything at all; a spline follower can also be sent walking. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dialogue")
	TObjectPtr<AActor> Actor;

	/**
	 *  Which line it happens on, counting rows of the whole table from 1. Zero: as the scene starts,
	 *  before its first line, for what happens in the lead-in and gets talked about after.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (ClampMin = "0"))
	int32 OnLine = 1;

	/** Seconds after that line goes up, for a beat between what is said and what is seen */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (ClampMin = "0.0"))
	float Delay = 0.0f;

	/** Show it, or take it away again */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue")
	bool bVisible = true;

	/** Where to put it before it is shown, if it needs moving first */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dialogue")
	TObjectPtr<AActor> PlaceAt;

	/** A path to send it down, for something that crosses the room rather than just standing there */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dialogue")
	TObjectPtr<AActor> Path;

	/**
	 *  How fast to send it, in centimetres a second. Zero keeps whatever the walker was set to.
	 *
	 *  The same figure that crosses a doorway as a flicker comes down a cellar as a threat, so the
	 *  pace belongs to the cue rather than to the ghost.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (ClampMin = "0.0"))
	float Speed = 0.0f;

	/**
	 *  Set off down Path the moment it is sent, rather than first standing for the walker's own start
	 *  delay. For something seen only as it crosses: hidden again a second or two later, it would
	 *  otherwise go without ever having moved.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue")
	bool bSetOffAtOnce = false;

	/** Get up and walk, or drop to all fours, from this cue on. Only for a walker that has a crawl. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue")
	EScriptedGait Gait = EScriptedGait::Unchanged;

	/**
	 *  Come straight at the player instead of down a path, turning to keep after them, until close.
	 *  Speed, if set, is the pace of the gait it is in.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue")
	bool bApproachPlayer = false;

	/**
	 *  For a house door: swing it open or shut on this line. PlaceAt, if set, is who opens it, so it
	 *  swings away from them. A door cue leaves the door's visibility alone.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue")
	EScriptedDoor Door = EScriptedDoor::None;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDialogueFinished);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDialogueLineShown, const FDialogueLine&, Line, int32, Index);

/**
 *  Reads a conversation out of a data table and puts it on screen a line at a time.
 *
 *  It owns the timing and nothing else. What the band looks like is the subtitle widget's business,
 *  and what is said is the table's, so changing either does not come back here.
 */
UCLASS(Blueprintable)
class HORROR_GAME_API ADialogueSequence : public AActor
{
	GENERATED_BODY()

public:

	ADialogueSequence();

	/** The script. Rows play in the order the table lists them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue")
	TObjectPtr<UDataTable> Script;

	/** The band the lines appear in */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue")
	TSubclassOf<USubtitleWidget> SubtitleClass;

	/** Start as soon as play begins, rather than waiting to be told */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue")
	bool bAutoStart = false;

	/** Silence before the first line */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (ClampMin = "0.0"))
	float StartDelay = 2.0f;

	/**
	 *  The first row of the script this plays, counting from 1.
	 *
	 *  One conversation can be cut into pieces that start on different things: the group arrives and
	 *  says something is here, then the rest waits until the player has found it. Each piece is its
	 *  own sequence on the same table. Cue line numbers always count rows of the whole table, so a
	 *  cue keeps meaning the same line whichever piece ends up holding it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (ClampMin = "1"))
	int32 FirstLine = 1;

	/** The last row of the script this plays, counting from 1. Zero plays on to the end of the table. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (ClampMin = "0"))
	int32 LastLine = 0;

	/**
	 *  Korean syllables a second, used to work out how long a line needs when its row does not say.
	 *  Around four is an unhurried speaking pace; raise it to rush the scene, lower it to let it breathe.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue|Timing", meta = (ClampMin = "1.0"))
	float SyllablesPerSecond = 4.2f;

	/** No line is held for less than this, however short it is */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue|Timing", meta = (ClampMin = "0.1"))
	float MinimumHold = 1.2f;

	/** Silence between one line and the next, on top of any the row asks for */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue|Timing", meta = (ClampMin = "0.0"))
	float GapBetweenLines = 0.7f;

	/**
	 *  Who sets off once the last line has been said, and where to.
	 *
	 *  A scene ends with the group moving on, and whoever they are walks their own leg. Listing them
	 *  here is what turns a pile of conversations into a sequence: talk, walk, talk, walk.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dialogue")
	TArray<FScriptedMove> MoveOnFinish;

	/**
	 *  Who sets off as the scene begins, rather than once it is over.
	 *
	 *  People talk on the way. Holding everyone still until the last line has been said turns a walk
	 *  through a house into a series of briefings, so most of a scene's walking belongs here, with a
	 *  delay on each so the first line or two lands before anyone moves.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dialogue")
	TArray<FScriptedMove> MoveOnStart;

	/** Things that appear, cross the room or vanish, each on its own line */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dialogue")
	TArray<FScriptedCue> Cues;

	/**
	 *  Zones to wake once the last line has been said.
	 *
	 *  The next scene is usually a place rather than a cue: the group walks off and the conversation
	 *  starts again when the player catches up to where they went. Waking that place here is what
	 *  keeps it from going off the first time the player merely passes through it.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dialogue")
	TArray<TObjectPtr<class AFrequencyZone>> ArmOnFinish;

	/**
	 *  Ways on to the next level to open once the last line has been said.
	 *
	 *  The scene that closes a level's story is what lets the player leave it: until then, walking back
	 *  out of the house is only walking out of the house.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dialogue")
	TArray<TObjectPtr<class ALevelTransitionZone>> TransitionsOnFinish;

	/**
	 *  Wait for the player before each line while they have wandered off from the group (see
	 *  APlayerLeash): the line on show finishes, then nothing more is said until they are back. Off for a
	 *  scene the player is meant to be running from.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue")
	bool bWaitForPlayer = true;

	/**
	 *  Doors kept as they are for as long as this plays: the player can neither shut the group in with
	 *  the scene going on nor slip out through them. Scene cues still swing them.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dialogue")
	TArray<TObjectPtr<class AHouseDoor>> HoldDoorsWhilePlaying;

	/** Raised as each line goes up, so a blueprint can drive lipsync, audio or a camera off it */
	UPROPERTY(BlueprintAssignable, Category="Dialogue")
	FDialogueLineShown OnLineShown;

	/** Raised once the last line has had its time */
	UPROPERTY(BlueprintAssignable, Category="Dialogue")
	FDialogueFinished OnDialogueFinished;

	/** Start from the top */
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	void Play();

	/** Stop where it is and clear the band */
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	void Stop();

	/** Cut the current line short and move on */
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	void Skip();

	/**
	 *  Leave out every line still to come and end now, as if they had all been said: whatever the rest
	 *  of the lines would have cued and whatever the end sets going still happens. Unlike Stop, which
	 *  ends it with none of that.
	 */
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	void Finish();

	/**
	 *  Go straight on to a line, leaving out the ones before it as Finish leaves out the rest: what they
	 *  would have cued still happens, the band clears, and the line goes up LeadIn seconds from now.
	 *  Counted as GetTimeUntilLine counts. Does nothing unless playing and short of that line.
	 */
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	void JumpToLine(int32 Number, float LeadIn = 0.0f);

	UFUNCTION(BlueprintPure, Category="Dialogue")
	bool IsPlaying() const { return bPlaying; }

	/** Playing, but waiting for the player to come back before the next line */
	UFUNCTION(BlueprintPure, Category="Dialogue")
	bool IsHeldForPlayer() const { return bPlaying && bHeldForPlayer; }

	/** Which line is up, or -1 before the first */
	UFUNCTION(BlueprintPure, Category="Dialogue")
	int32 GetLineIndex() const { return LineIndex; }

	/** How long the whole script runs for, so it can be matched against something else */
	UFUNCTION(BlueprintCallable, CallInEditor, Category="Dialogue|Timing")
	float GetTotalDuration() const;

	/**
	 *  Seconds from now until a line goes up, so something else can be timed to land on it. Lines are
	 *  counted from the first this plays (1, 2, …) or, negative, from its last (-1 the last line).
	 *  0 once that line is up or past; -1 when not playing or there is no such line.
	 */
	UFUNCTION(BlueprintPure, Category="Dialogue|Timing")
	float GetTimeUntilLine(int32 Number) const;

	/**
	 *  Seconds from a line going up to the end of the conversation: that line and every one after it.
	 *  Counted as GetTimeUntilLine counts; -1 for no such line.
	 */
	UFUNCTION(BlueprintPure, Category="Dialogue|Timing")
	float GetTimeFromLine(int32 Number) const;

	/** Seconds until the conversation ends, as it stands now; -1 when not playing */
	UFUNCTION(BlueprintPure, Category="Dialogue|Timing")
	float GetTimeUntilEnd() const;

protected:

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** The band, built at begin play */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Dialogue")
	TObjectPtr<USubtitleWidget> Subtitle;

private:

	/** How long this line should stay up, from its row or from its own length */
	float HoldFor(const FDialogueLine& Line) const;

	/** Send a list of walkers off, honouring whatever delay each one asks for */
	void RunMoves(const TArray<FScriptedMove>& Moves);

	/** Fire anything cued to the line that just went up */
	void RunCues(int32 LineNumber);

	/** Put row Index up, or finish if there is no such row */
	void Advance();

	/** Where a line counted as GetTimeUntilLine counts sits in Lines; may be out of range */
	int32 IndexOfLine(int32 Number) const { return Number > 0 ? Number - 1 : Lines.Num() + Number; }

	/** Seconds the lines from First up to (not including) End take, a hole in the table taking none */
	float TimeOfLines(int32 First, int32 End) const;

	/** The rows between FirstLine and LastLine, in table order */
	void GatherLines(TArray<FDialogueLine*>& OutLines) const;

	/** Put the speaker's face on for this line, if it asks for one and they have a face to put on */
	void ShowExpression(const FDialogueLine& Line);

	/** Let everyone whose face this scene changed settle back to rest */
	void RelaxFaces();

	/** The faces this scene has changed and the last expression it gave each, so it can let them go when it ends */
	TArray<TPair<TWeakObjectPtr<class UFaceExpressionComponent>, FName>> TouchedFaces;

	TArray<FDialogueLine*> Lines;
	int32 LineIndex = -1;
	float TimeLeft = 0.0f;
	bool bPlaying = false;

	/** Waiting on the player before the next line */
	bool bHeldForPlayer = false;

	/** HoldDoorsWhilePlaying are being held by this scene */
	bool bDoorsHeld = false;

	/** Take or let go of HoldDoorsWhilePlaying */
	void HoldDoors(bool bHold);
};
