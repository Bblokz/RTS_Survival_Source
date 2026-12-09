// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BlueprintCastRetargetCommandlet.h"

#if WITH_EDITOR
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "K2Node_DynamicCast.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

namespace BlueprintCastRetarget
{
	const TCHAR* const Usage = TEXT(
		"Usage: -run=BlueprintCastRetarget -Blueprint=<package> -From=<class path> -To=<class path> "
		"[-Graph=<graph name>] [-DryRun]");

	struct FRequest
	{
		UBlueprint* Blueprint = nullptr;
		UClass* FromClass = nullptr;
		UClass* ToClass = nullptr;
		FString GraphName;
		bool bIsDryRun = false;
	};

	bool TryReadRequest(const FString& Params, FRequest& OutRequest)
	{
		FString BlueprintPackage;
		FString FromPath;
		FString ToPath;
		if (not FParse::Value(*Params, TEXT("Blueprint="), BlueprintPackage)
			|| not FParse::Value(*Params, TEXT("From="), FromPath) || not FParse::Value(*Params, TEXT("To="), ToPath))
		{
			UE_LOG(LogTemp, Error, TEXT("%s"), Usage);
			return false;
		}
		(void)FParse::Value(*Params, TEXT("Graph="), OutRequest.GraphName);
		OutRequest.bIsDryRun = FParse::Param(*Params, TEXT("DryRun"));
		const FString ObjectPath = BlueprintPackage + TEXT(".") + FPackageName::GetShortName(BlueprintPackage);
		OutRequest.Blueprint = LoadObject<UBlueprint>(nullptr, *ObjectPath);
		OutRequest.FromClass = LoadObject<UClass>(nullptr, *FromPath);
		OutRequest.ToClass = LoadObject<UClass>(nullptr, *ToPath);
		if (OutRequest.Blueprint == nullptr || OutRequest.FromClass == nullptr || OutRequest.ToClass == nullptr)
		{
			UE_LOG(LogTemp, Error, TEXT("BlueprintCastRetarget: could not load blueprint=%s from=%s to=%s"),
			       *GetNameSafe(OutRequest.Blueprint), *GetNameSafe(OutRequest.FromClass),
			       *GetNameSafe(OutRequest.ToClass));
			return false;
		}
		return true;
	}

	TArray<UK2Node_DynamicCast*> FindCastNodes(const FRequest& Request)
	{
		TArray<UK2Node_DynamicCast*> CastNodes;
		TArray<UEdGraph*> Graphs;
		Request.Blueprint->GetAllGraphs(Graphs);
		for (const UEdGraph* Graph : Graphs)
		{
			if (Graph == nullptr || (not Request.GraphName.IsEmpty() && Graph->GetName() != Request.GraphName))
			{
				continue;
			}
			for (UEdGraphNode* Node : Graph->Nodes)
			{
				UK2Node_DynamicCast* CastNode = Cast<UK2Node_DynamicCast>(Node);
				if (CastNode != nullptr && CastNode->TargetType == Request.FromClass)
				{
					CastNodes.Add(CastNode);
				}
			}
		}
		return CastNodes;
	}

	/**
	 * @brief Changes the class one cast node casts to and connects its result pin to the same pins as before.
	 * @param CastNode The cast node to change.
	 * @param NewTarget The class to cast to.
	 * @return False when a wire of the old result pin does not fit the new class.
	 */
	bool RetargetCastNode(UK2Node_DynamicCast& CastNode, UClass& NewTarget)
	{
		TArray<UEdGraphPin*> ResultLinks;
		if (const UEdGraphPin* OldResultPin = CastNode.GetCastResultPin())
		{
			ResultLinks = OldResultPin->LinkedTo;
		}
		CastNode.Modify();
		CastNode.TargetType = &NewTarget;
		CastNode.ReconstructNode();
		UEdGraphPin* NewResultPin = CastNode.GetCastResultPin();
		if (NewResultPin == nullptr)
		{
			return false;
		}
		bool bAllLinked = true;
		const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
		for (UEdGraphPin* LinkedPin : ResultLinks)
		{
			if (LinkedPin == nullptr || NewResultPin->LinkedTo.Contains(LinkedPin))
			{
				continue;
			}
			bAllLinked &= Schema->TryCreateConnection(NewResultPin, LinkedPin);
		}
		// The result pin of the old class stays behind as an orphan while it has wires: they are moved now.
		CastNode.ReconstructNode();
		return bAllLinked;
	}

	bool SavePackageToDisk(UPackage* Package)
	{
		const FString Filename = FPackageName::LongPackageNameToFilename(
			Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(Package, nullptr, *Filename, SaveArgs);
	}

	int32 Run(const FRequest& Request)
	{
		const TArray<UK2Node_DynamicCast*> CastNodes = FindCastNodes(Request);
		UE_LOG(LogTemp, Display, TEXT("BlueprintCastRetarget: %d cast node(s) to %s in %s"), CastNodes.Num(),
		       *Request.FromClass->GetName(), *Request.Blueprint->GetName());
		if (CastNodes.IsEmpty())
		{
			return 1;
		}
		if (Request.bIsDryRun)
		{
			return 0;
		}
		bool bAllRetargeted = true;
		for (UK2Node_DynamicCast* CastNode : CastNodes)
		{
			const bool bRetargeted = RetargetCastNode(*CastNode, *Request.ToClass);
			UE_LOG(LogTemp, Display, TEXT("BlueprintCastRetarget: %s.%s -> %s wires_kept=%d"),
			       *CastNode->GetGraph()->GetName(), *CastNode->GetName(), *Request.ToClass->GetName(), bRetargeted);
			bAllRetargeted &= bRetargeted;
		}
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Request.Blueprint);
		FKismetEditorUtilities::CompileBlueprint(Request.Blueprint);
		if (not bAllRetargeted || Request.Blueprint->Status == BS_Error)
		{
			UE_LOG(LogTemp, Error, TEXT("BlueprintCastRetarget: not saved, wires_kept=%d compile_status=%d"),
			       bAllRetargeted, static_cast<int32>(Request.Blueprint->Status));
			return 1;
		}
		const bool bSaved = SavePackageToDisk(Request.Blueprint->GetOutermost());
		UE_LOG(LogTemp, Display, TEXT("BlueprintCastRetarget: RESULT %s saved=%d"), bSaved ? TEXT("PASS") : TEXT("FAIL"),
		       bSaved);
		return bSaved ? 0 : 1;
	}
}
#endif

UBlueprintCastRetargetCommandlet::UBlueprintCastRetargetCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UBlueprintCastRetargetCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	BlueprintCastRetarget::FRequest Request;
	if (not BlueprintCastRetarget::TryReadRequest(Params, Request))
	{
		return 1;
	}
	return BlueprintCastRetarget::Run(Request);
#else
	return 1;
#endif
}
