// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BlueprintCastRetargetCommandlet.h"

#if WITH_EDITOR
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Knot.h"
#include "K2Node_Variable.h"
#include "Kismet2/CompilerResultsLog.h"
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

	/** Rebuilding a node keeps a pin whose type changed as an orphan next to the new one; the compiler refuses those. */
	void RemoveOrphanedPins(UK2Node& Node)
	{
		for (int32 PinIndex = Node.Pins.Num() - 1; PinIndex >= 0; --PinIndex)
		{
			UEdGraphPin* const Pin = Node.Pins[PinIndex];
			if (Pin && Pin->bOrphanedPin)
			{
				Pin->BreakAllPinLinks();
				Node.RemovePin(Pin);
			}
		}
	}

	bool ConnectToAll(UEdGraphPin& Pin, const TArray<UEdGraphPin*>& OtherPins)
	{
		bool bAllLinked = true;
		const UEdGraphSchema_K2* const Schema = GetDefault<UEdGraphSchema_K2>();
		for (UEdGraphPin* const OtherPin : OtherPins)
		{
			if (OtherPin == nullptr || Pin.LinkedTo.Contains(OtherPin))
			{
				continue;
			}
			if (not Schema->TryCreateConnection(&Pin, OtherPin))
			{
				UE_LOG(LogTemp, Warning, TEXT("BlueprintCastRetarget: %s.%s does not take the new class"),
				       *OtherPin->GetOwningNode()->GetName(), *OtherPin->PinName.ToString());
				bAllLinked = false;
			}
		}
		return bAllLinked;
	}

	void ReconstructVariableNode(UK2Node_Variable& Node)
	{
		TMap<TPair<FName, EEdGraphPinDirection>, TArray<UEdGraphPin*>> Links;
		for (const UEdGraphPin* const Pin : Node.Pins)
		{
			Links.Add({Pin->PinName, Pin->Direction}, Pin->LinkedTo);
		}
		Node.ReconstructNode();
		TArray<UEdGraphPin*> NewPins = Node.Pins;
		for (UEdGraphPin* const Pin : NewPins)
		{
			const TArray<UEdGraphPin*>* const OldLinks = Links.Find({Pin->PinName, Pin->Direction});
			if (not Pin->bOrphanedPin && OldLinks)
			{
				(void)ConnectToAll(*Pin, *OldLinks);
			}
		}
		RemoveOrphanedPins(Node);
	}

	/** By hand: the editor's own function for this asks the user in a dialog, which a commandlet does not have. */
	void RetargetVariables(const FRequest& Request)
	{
		TSet<FName> ChangedVariables;
		for (FBPVariableDescription& Variable : Request.Blueprint->NewVariables)
		{
			if (Variable.VarType.PinSubCategoryObject == Request.FromClass)
			{
				Variable.VarType.PinSubCategoryObject = Request.ToClass;
				ChangedVariables.Add(Variable.VarName);
				UE_LOG(LogTemp, Display, TEXT("BlueprintCastRetarget: variable %s is a %s now"),
				       *Variable.VarName.ToString(), *Request.ToClass->GetName());
			}
		}
		if (ChangedVariables.IsEmpty())
		{
			return;
		}
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Request.Blueprint);
		TArray<UK2Node_Variable*> VariableNodes;
		FBlueprintEditorUtils::GetAllNodesOfClass(Request.Blueprint, VariableNodes);
		for (UK2Node_Variable* const VariableNode : VariableNodes)
		{
			if (ChangedVariables.Contains(VariableNode->GetVarName()))
			{
				ReconstructVariableNode(*VariableNode);
			}
		}
	}

	/** A reroute point keeps the type of the wire it was drawn on, also when that wire is gone. */
	void RetargetReroutePoints(const TArray<UEdGraphPin*>& Pins, const UClass* OldTarget, UClass* NewTarget)
	{
		for (UEdGraphPin* const Pin : Pins)
		{
			UK2Node_Knot* const Knot = Pin ? Cast<UK2Node_Knot>(Pin->GetOwningNode()) : nullptr;
			if (Knot == nullptr || Knot->GetInputPin()->PinType.PinSubCategoryObject != OldTarget)
			{
				continue;
			}
			Knot->Modify();
			Knot->GetInputPin()->PinType.PinSubCategoryObject = NewTarget;
			Knot->GetOutputPin()->PinType.PinSubCategoryObject = NewTarget;
			RetargetReroutePoints(Knot->GetOutputPin()->LinkedTo, OldTarget, NewTarget);
		}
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
		RetargetReroutePoints(ResultLinks, CastNode.TargetType, &NewTarget);
		CastNode.Modify();
		CastNode.TargetType = &NewTarget;
		CastNode.ReconstructNode();
		UEdGraphPin* NewResultPin = CastNode.GetCastResultPin();
		if (NewResultPin == nullptr)
		{
			return false;
		}
		const bool bAllLinked = ConnectToAll(*NewResultPin, ResultLinks);
		RemoveOrphanedPins(CastNode);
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
		RetargetVariables(Request);
		bool bAllRetargeted = true;
		for (UK2Node_DynamicCast* CastNode : CastNodes)
		{
			const bool bRetargeted = RetargetCastNode(*CastNode, *Request.ToClass);
			UE_LOG(LogTemp, Display, TEXT("BlueprintCastRetarget: %s.%s -> %s wires_kept=%d"),
			       *CastNode->GetGraph()->GetName(), *CastNode->GetName(), *Request.ToClass->GetName(), bRetargeted);
			bAllRetargeted &= bRetargeted;
		}
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Request.Blueprint);
		FCompilerResultsLog CompileLog;
		CompileLog.bAnnotateMentionedNodes = true;
		FKismetEditorUtilities::CompileBlueprint(Request.Blueprint, EBlueprintCompileOptions::None, &CompileLog);
		for (const TSharedRef<FTokenizedMessage>& Message : CompileLog.Messages)
		{
			UE_LOG(LogTemp, Display, TEXT("BlueprintCastRetarget: compiler says %s"), *Message->ToText().ToString());
		}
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
