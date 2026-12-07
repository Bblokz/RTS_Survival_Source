// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TeamWeaponCrewSourceDump.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/TeamWeapons/CrewPositions/CrewPosition.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSTeamWeaponCrewSourceDump, Log, All);

namespace TeamWeaponCrewSourceDumpPrivate
{
	// Gun space: the gun actor's location and rotation without its scale, so every number is in world centimetres.
	FTransform GetGunSpace(const ATeamWeapon& Weapon)
	{
		return FTransform(Weapon.GetActorRotation(), Weapon.GetActorLocation());
	}

	// Blender is right handed: its gun space is Unreal's with Y negated (+Y = the gun's left).
	FVector ToBlender(const FVector& UnrealVector)
	{
		return FVector(UnrealVector.X, -UnrealVector.Y, UnrealVector.Z);
	}

	FString JsonVector(const FVector& Vector)
	{
		return FString::Printf(TEXT("[%.2f, %.2f, %.2f]"), Vector.X, Vector.Y, Vector.Z);
	}

	FString JsonPoint(const TCHAR* Name, const FVector& UnrealVector)
	{
		return FString::Printf(TEXT("\"%s_ue\": %s, \"%s_bl\": %s"), Name, *JsonVector(UnrealVector), Name,
		                       *JsonVector(ToBlender(UnrealVector)));
	}

	FString GetRoleName(const ECrewPositionType Role)
	{
		FString Name = UEnum::GetValueAsString(Role);
		Name.RemoveFromStart(TEXT("ECrewPositionType::"));
		return Name;
	}

	/** Vertices and triangles of one skinned mesh in gun space, triangles sorted per dominant bone. */
	struct FPosedMesh
	{
		TArray<FVector> Vertices;
		// Bone name to the triangles (three vertex indices each) it mostly moves.
		TMap<FName, TArray<int32>> TrianglesPerBone;
	};

	FName GetDominantBone(const FSkeletalMeshLODRenderData& LODData, const FSkelMeshRenderSection& Section,
	                      const USkeletalMeshComponent& Mesh, const int32 VertexIndex)
	{
		const FSkinWeightVertexBuffer& Weights = LODData.SkinWeightVertexBuffer;
		int32 BestBone = INDEX_NONE;
		int32 BestWeight = -1;
		for (uint32 Influence = 0; Influence < Weights.GetMaxBoneInfluences(); ++Influence)
		{
			const int32 Weight = Weights.GetBoneWeight(VertexIndex, Influence);
			if (Weight <= BestWeight)
			{
				continue;
			}
			const int32 SectionBone = Weights.GetBoneIndex(VertexIndex, Influence);
			if (not Section.BoneMap.IsValidIndex(SectionBone))
			{
				continue;
			}
			BestWeight = Weight;
			BestBone = Section.BoneMap[SectionBone];
		}
		return BestBone != INDEX_NONE ? Mesh.GetBoneName(BestBone) : FName(TEXT("NoBone"));
	}

	bool TryPoseSkeletalMesh(USkeletalMeshComponent& Mesh, const FTransform& GunSpace, FPosedMesh& OutMesh)
	{
		const FSkeletalMeshRenderData* RenderData = Mesh.GetSkeletalMeshRenderData();
		if (RenderData == nullptr || RenderData->LODRenderData.Num() == 0)
		{
			return false;
		}
		const FSkeletalMeshLODRenderData& LODData = RenderData->LODRenderData[0];
		TArray<FMatrix44f> RefToLocals;
		Mesh.CacheRefToLocalMatrices(RefToLocals);
		TArray<FVector3f> Positions;
		USkinnedMeshComponent::ComputeSkinnedPositions(&Mesh, Positions, RefToLocals, LODData,
		                                               LODData.SkinWeightVertexBuffer);
		if (Positions.Num() == 0)
		{
			return false;
		}
		const int32 FirstVertex = OutMesh.Vertices.Num();
		const FTransform ToGunSpace = Mesh.GetComponentTransform() * GunSpace.Inverse();
		for (const FVector3f& Position : Positions)
		{
			OutMesh.Vertices.Add(ToGunSpace.TransformPosition(FVector(Position)));
		}
		TArray<uint32> Indices;
		LODData.MultiSizeIndexContainer.GetIndexBuffer(Indices);
		for (const FSkelMeshRenderSection& Section : LODData.RenderSections)
		{
			for (uint32 Triangle = 0; Triangle < Section.NumTriangles; ++Triangle)
			{
				const int32 IndexStart = Section.BaseIndex + Triangle * 3;
				if (not Indices.IsValidIndex(IndexStart + 2))
				{
					break;
				}
				const FName Bone = GetDominantBone(LODData, Section, Mesh, Indices[IndexStart]);
				TArray<int32>& Triangles = OutMesh.TrianglesPerBone.FindOrAdd(Bone);
				// Mirrored in Y for Blender, so the winding is reversed to keep the faces pointing outwards.
				Triangles.Add(FirstVertex + Indices[IndexStart]);
				Triangles.Add(FirstVertex + Indices[IndexStart + 2]);
				Triangles.Add(FirstVertex + Indices[IndexStart + 1]);
			}
		}
		return true;
	}

	bool SaveObj(const FString& Path, const FPosedMesh& Mesh)
	{
		TArray<FString> Lines;
		Lines.Reserve(Mesh.Vertices.Num() + 16);
		Lines.Add(TEXT("# Team weapon as posed in game. Blender gun space, cm: +X muzzle, +Y gun's left, +Z up."));
		for (const FVector& Vertex : Mesh.Vertices)
		{
			const FVector Blender = ToBlender(Vertex);
			Lines.Add(FString::Printf(TEXT("v %.3f %.3f %.3f"), Blender.X, Blender.Y, Blender.Z));
		}
		for (const TPair<FName, TArray<int32>>& Group : Mesh.TrianglesPerBone)
		{
			Lines.Add(FString::Printf(TEXT("g %s"), *Group.Key.ToString()));
			for (int32 Index = 0; Index + 2 < Group.Value.Num(); Index += 3)
			{
				Lines.Add(FString::Printf(TEXT("f %d %d %d"), Group.Value[Index] + 1, Group.Value[Index + 1] + 1,
				                          Group.Value[Index + 2] + 1));
			}
		}
		return FFileHelper::SaveStringArrayToFile(Lines, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	void AddSocketLines(const USceneComponent& Component, const FTransform& GunSpace, TArray<FString>& OutLines)
	{
		for (const FName& SocketName : Component.GetAllSocketNames())
		{
			const FTransform Socket = Component.GetSocketTransform(SocketName) * GunSpace.Inverse();
			OutLines.Add(FString::Printf(TEXT("    {\"name\": \"%s\", \"component\": \"%s\", %s, %s}"),
			                             *SocketName.ToString(), *Component.GetName(),
			                             *JsonPoint(TEXT("location"), Socket.GetLocation()),
			                             *JsonPoint(TEXT("forward"), Socket.GetUnitAxis(EAxis::X))));
		}
	}

	void AddBoneLines(const USkeletalMeshComponent& Mesh, const FTransform& GunSpace, TArray<FString>& OutLines)
	{
		for (int32 BoneIndex = 0; BoneIndex < Mesh.GetNumBones(); ++BoneIndex)
		{
			const FName BoneName = Mesh.GetBoneName(BoneIndex);
			const FTransform Bone = Mesh.GetBoneTransform(BoneIndex) * GunSpace.Inverse();
			OutLines.Add(FString::Printf(TEXT("    {\"name\": \"%s\", \"parent\": \"%s\", %s}"), *BoneName.ToString(),
			                             *Mesh.GetParentBone(BoneName).ToString(),
			                             *JsonPoint(TEXT("location"), Bone.GetLocation())));
		}
	}

	FString DescribeOperator(const FTWCrewSourceDumpOperator& Entry, const FTransform& GunSpace, const float GunYaw)
	{
		const ASquadUnit* Operator = Entry.Operator.Get();
		const USkeletalMeshComponent* Mesh = IsValid(Operator) ? Operator->GetMesh() : nullptr;
		if (not IsValid(Mesh))
		{
			return FString();
		}
		// The clip's origin is the mesh origin (the feet); the soldier faces the actor's forward.
		const FVector Origin = GunSpace.InverseTransformPosition(Mesh->GetComponentLocation());
		const FVector Facing = GunSpace.InverseTransformVectorNoScale(Operator->GetActorForwardVector());
		const float FacingYaw = FRotator::NormalizeAxis(Operator->GetActorRotation().Yaw - GunYaw);
		FString Post = TEXT("\"has_post\": false");
		if (Entry.bHasPost)
		{
			Post = FString::Printf(TEXT("\"has_post\": true, %s"), *JsonPoint(
				                       TEXT("post"), GunSpace.InverseTransformPosition(Entry.PostWorldLocation)));
		}
		return FString::Printf(
			TEXT("    {\"operator\": %d, \"role\": \"%s\", \"side\": \"%s\", %s, %s, %s, "
				"\"facing_yaw_ue\": %.2f, \"facing_yaw_bl\": %.2f}"),
			Entry.OperatorIndex, *Entry.Role, Entry.bIsOnRightSide ? TEXT("R") : TEXT("L"), *Post,
			*JsonPoint(TEXT("character_origin"), Origin), *JsonPoint(TEXT("facing"), Facing), FacingYaw, -FacingYaw);
	}

	FString JoinBlock(const TCHAR* Name, const TArray<FString>& Lines)
	{
		return FString::Printf(TEXT("  \"%s\": [\n%s\n  ]"), Name, *FString::Join(Lines, TEXT(",\n")));
	}
}

bool TeamWeaponCrewSourceDump::Write(const FTWCrewSourceDumpRequest& Request, const ATeamWeapon& Weapon)
{
	using namespace TeamWeaponCrewSourceDumpPrivate;
	const FString Folder = FPaths::Combine(Request.Directory, Request.SubjectName);
	IFileManager::Get().MakeDirectory(*Folder, true);
	const FTransform GunSpace = GetGunSpace(Weapon);

	FPosedMesh PosedMesh;
	TArray<FString> SocketLines;
	TArray<FString> BoneLines;
	TArray<FString> StaticLines;
	TInlineComponentArray<UMeshComponent*> Meshes(&Weapon);
	for (UMeshComponent* MeshComponent : Meshes)
	{
		if (not IsValid(MeshComponent))
		{
			continue;
		}
		AddSocketLines(*MeshComponent, GunSpace, SocketLines);
		USkeletalMeshComponent* SkeletalMesh = Cast<USkeletalMeshComponent>(MeshComponent);
		if (IsValid(SkeletalMesh))
		{
			const bool bPosed = TryPoseSkeletalMesh(*SkeletalMesh, GunSpace, PosedMesh);
			AddBoneLines(*SkeletalMesh, GunSpace, BoneLines);
			UE_LOG(LogRTSTeamWeaponCrewSourceDump, Display, TEXT("RTS_TWQC crew_source subject=%s mesh=%s posed=%d"),
			       *Request.SubjectName, *GetNameSafe(SkeletalMesh->GetSkeletalMeshAsset()), bPosed ? 1 : 0);
			continue;
		}
		// Static parts are not in the OBJ; their boxes tell the animator what is missing.
		const UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(MeshComponent);
		if (IsValid(StaticMesh) && StaticMesh->IsVisible())
		{
			const FBox Box = StaticMesh->Bounds.GetBox().TransformBy(GunSpace.Inverse());
			StaticLines.Add(FString::Printf(TEXT("    {\"component\": \"%s\", \"mesh\": \"%s\", %s, %s}"),
			                                *StaticMesh->GetName(), *GetNameSafe(StaticMesh->GetStaticMesh()),
			                                *JsonPoint(TEXT("box_min"), Box.Min), *JsonPoint(TEXT("box_max"), Box.Max)));
		}
	}

	TArray<FString> PostLines;
	TInlineComponentArray<UCrewPosition*> CrewPositions(&Weapon);
	for (const UCrewPosition* CrewPosition : CrewPositions)
	{
		const float Yaw = FRotator::NormalizeAxis(CrewPosition->GetComponentRotation().Yaw -
			Weapon.GetActorRotation().Yaw);
		PostLines.Add(FString::Printf(TEXT("    {\"component\": \"%s\", \"role\": \"%s\", %s, \"yaw_ue\": %.2f}"),
		                              *CrewPosition->GetName(), *GetRoleName(CrewPosition->GetCrewPositionType()),
		                              *JsonPoint(TEXT("location"), GunSpace.InverseTransformPosition(
			                                         CrewPosition->GetComponentLocation())), Yaw));
	}

	TArray<FString> OperatorLines;
	for (const FTWCrewSourceDumpOperator& Entry : Request.Operators)
	{
		const FString Line = DescribeOperator(Entry, GunSpace, Weapon.GetActorRotation().Yaw);
		if (not Line.IsEmpty())
		{
			OperatorLines.Add(Line);
		}
	}

	const FVector Scale = Weapon.GetActorScale3D();
	TArray<FString> Blocks;
	Blocks.Add(FString::Printf(
		TEXT("  \"subject\": \"%s\",\n  \"gun_class\": \"%s\",\n  \"space\": \"gun space cm; *_ue: +X muzzle, +Y right, "
			"+Z up; *_bl: Y negated (+Y left), as gun.obj\",\n  \"actor_scale\": %s,\n  \"reload_s\": %.2f,\n"
			"  \"cooldown_s\": %.2f,\n  \"mag_capacity\": %d"),
		*Request.SubjectName, *Weapon.GetClass()->GetName(), *JsonVector(Scale), Request.ReloadSeconds,
		Request.CooldownSeconds, Request.MagCapacity));
	Blocks.Add(JoinBlock(TEXT("operators"), OperatorLines));
	Blocks.Add(JoinBlock(TEXT("crew_positions"), PostLines));
	Blocks.Add(JoinBlock(TEXT("sockets"), SocketLines));
	Blocks.Add(JoinBlock(TEXT("bones"), BoneLines));
	Blocks.Add(JoinBlock(TEXT("static_parts_not_in_obj"), StaticLines));
	const FString Json = TEXT("{\n") + FString::Join(Blocks, TEXT(",\n")) + TEXT("\n}\n");
	const bool bSavedSpec = FFileHelper::SaveStringToFile(Json, *FPaths::Combine(Folder, TEXT("spec.json")),
	                                                      FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	const bool bSavedObj = PosedMesh.Vertices.Num() > 0 && SaveObj(FPaths::Combine(Folder, TEXT("gun.obj")), PosedMesh);
	UE_LOG(LogRTSTeamWeaponCrewSourceDump, Display,
	       TEXT("RTS_TWQC crew_source subject=%s folder=%s vertices=%d bone_groups=%d spec=%d obj=%d"),
	       *Request.SubjectName, *Folder, PosedMesh.Vertices.Num(), PosedMesh.TrianglesPerBone.Num(),
	       bSavedSpec ? 1 : 0, bSavedObj ? 1 : 0);
	return bSavedSpec && bSavedObj;
}

#else

bool TeamWeaponCrewSourceDump::Write(const FTWCrewSourceDumpRequest& Request, const ATeamWeapon& Weapon)
{
	return false;
}

#endif
