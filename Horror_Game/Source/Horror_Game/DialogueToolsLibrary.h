// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DialogueToolsLibrary.generated.h"

class UDataTable;

/** Small edits to dialogue tables that are awkward to make by hand across many rows */
UCLASS()
class HORROR_GAME_API UDialogueToolsLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:

	/**
	 *  Set the expression on one row of a dialogue table, leaving the rest of the row alone.
	 *  Returns false if the table is not a dialogue table or has no such row.
	 */
	UFUNCTION(BlueprintCallable, Category="Dialogue|Tools")
	static bool SetLineExpression(UDataTable* Table, FName RowName, FName Expression);

	/** The expression one row of a dialogue table asks for, or None */
	UFUNCTION(BlueprintPure, Category="Dialogue|Tools")
	static FName GetLineExpression(UDataTable* Table, FName RowName);
};
