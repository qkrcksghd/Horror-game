// Copyright Epic Games, Inc. All Rights Reserved.

#include "DialogueToolsLibrary.h"
#include "DialogueSequence.h"
#include "Engine/DataTable.h"

bool UDialogueToolsLibrary::SetLineExpression(UDataTable* Table, FName RowName, FName Expression)
{
	if (!Table || Table->GetRowStruct() != FDialogueLine::StaticStruct())
	{
		return false;
	}

	FDialogueLine* Row = Table->FindRow<FDialogueLine>(RowName, TEXT("SetLineExpression"), false);
	if (!Row)
	{
		return false;
	}

	Table->Modify();
	Row->Expression = Expression;
	Table->MarkPackageDirty();
	return true;
}

FName UDialogueToolsLibrary::GetLineExpression(UDataTable* Table, FName RowName)
{
	if (!Table || Table->GetRowStruct() != FDialogueLine::StaticStruct())
	{
		return NAME_None;
	}

	const FDialogueLine* Row = Table->FindRow<FDialogueLine>(RowName, TEXT("GetLineExpression"), false);
	return Row ? Row->Expression : NAME_None;
}
