// Copyright Epic Games, Inc. All Rights Reserved.

#include "HoldDebugLibrary.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Misc/FileHelper.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"

int32 UHoldDebugLibrary::ExportSkinNearBox(USkinnedMeshComponent* Mesh, const FTransform& BoxFrame, FVector BoxMin, FVector BoxMax,
	float Margin, const FString& FilePath, bool bAppend)
{
#if WITH_EDITOR
	if (!Mesh || !Mesh->GetSkinnedAsset())
	{
		return -1;
	}

	FSkeletalMeshRenderData* RenderData = Mesh->GetSkeletalMeshRenderData();
	if (!RenderData || RenderData->LODRenderData.Num() == 0)
	{
		return -1;
	}

	// The level of detail actually on screen, since that is the surface the eye sees
	const int32 LOD = FMath::Clamp(Mesh->GetPredictedLODLevel(), 0, RenderData->LODRenderData.Num() - 1);
	const FSkeletalMeshLODRenderData& LODData = RenderData->LODRenderData[LOD];
	const FSkinWeightVertexBuffer* Weights = Mesh->GetSkinWeightBuffer(LOD);
	if (!Weights || LODData.StaticVertexBuffers.PositionVertexBuffer.GetNumVertices() == 0)
	{
		return -1;
	}

	TArray<FMatrix44f> RefToLocals;
	Mesh->CacheRefToLocalMatrices(RefToLocals);

	TArray<FVector3f> Positions;
	USkinnedMeshComponent::ComputeSkinnedPositions(Mesh, Positions, RefToLocals, LODData, *Weights);

	const FTransform ComponentToWorld = Mesh->GetComponentTransform();
	const FBox Near(BoxMin - FVector(Margin), BoxMax + FVector(Margin));

	FString Out = bAppend ? FString() : FString(TEXT("x,y,z,bone,mesh\n"));
	int32 Written = 0;

	for (int32 Index = 0; Index < Positions.Num(); ++Index)
	{
		const FVector Local = BoxFrame.InverseTransformPosition(ComponentToWorld.TransformPosition(FVector(Positions[Index])));
		if (!Near.IsInsideOrOn(Local))
		{
			continue;
		}

		// The bone with the largest share of this vertex, to tell a palm from a fingertip
		int32 Section = 0;
		int32 VertexInSection = 0;
		LODData.GetSectionFromVertexIndex(Index, Section, VertexInSection);

		uint32 Strongest = 0;
		uint16 StrongestWeight = 0;
		for (uint32 Influence = 0; Influence < Weights->GetMaxBoneInfluences(); ++Influence)
		{
			const uint16 Weight = Weights->GetBoneWeight(Index, Influence);
			if (Weight > StrongestWeight)
			{
				StrongestWeight = Weight;
				Strongest = Weights->GetBoneIndex(Index, Influence);
			}
		}

		const TArray<FBoneIndexType>& BoneMap = LODData.RenderSections[Section].BoneMap;
		const FName Bone = BoneMap.IsValidIndex(Strongest) ? Mesh->GetBoneName(BoneMap[Strongest]) : NAME_None;

		Out += FString::Printf(TEXT("%.3f,%.3f,%.3f,%s,%s\n"), Local.X, Local.Y, Local.Z, *Bone.ToString(), *Mesh->GetName());
		++Written;
	}

	const uint32 WriteFlags = bAppend ? FILEWRITE_Append : FILEWRITE_None;
	FFileHelper::SaveStringToFile(Out, *FilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), WriteFlags);

	return Written;
#else
	return -1;
#endif
}
