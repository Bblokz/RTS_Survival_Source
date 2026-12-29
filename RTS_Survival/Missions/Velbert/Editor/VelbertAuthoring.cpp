// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertAuthoring.h"
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#if WITH_EDITOR

#include "Dom/JsonObject.h"
#include "EdGraph/EdGraph.h"
#include "Engine/Blueprint.h"
#include "FileHelpers.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "RTS_Survival/Game/Coop/Editor/Authoring/CoopBerlinAuthoring.h"
#include "RTS_Survival/Missions/Velbert/Editor/VelbertGraphBuilder.h"
#include "RTS_Survival/Missions/Velbert/Stages/VelbertStage.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

namespace VelbertAuthoringPrivate
{
	const TCHAR* const StageFolder = TEXT("/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Velbert/");
	// Written into the description of every Blueprint whose graph we drew. Without it a graph counts as somebody's work.
	const TCHAR* const BuiltMark = TEXT("The event graph is made from Source/Tools/VelbertMap/mission/content/stages.json; "
		"change it there.");

	bool GetHasForeignGraph(const UBlueprint& Blueprint, const UEdGraph& Graph)
	{
		if (Blueprint.BlueprintDescription == BuiltMark)
		{
			return false;
		}
		return Graph.Nodes.ContainsByPredicate([](const UEdGraphNode* const Node)
		{
			return IsValid(Node) and not Node->IsAutomaticallyPlacedGhostNode();
		});
	}

	FString GetRefusal(UBlueprint* const Blueprint)
	{
		if (not IsValid(Blueprint) or not Blueprint->GetPathName().StartsWith(StageFolder))
		{
			return TEXT("only Blueprints below the Velbert mission folder");
		}
		if (not IsValid(Blueprint->ParentClass) or not Blueprint->ParentClass->IsChildOf<UVelbertStage>())
		{
			return TEXT("only children of UVelbertStage");
		}
		const UEdGraph* const Graph = FBlueprintEditorUtils::FindEventGraph(Blueprint);
		if (Graph == nullptr)
		{
			return TEXT("the Blueprint has no event graph");
		}
		return GetHasForeignGraph(*Blueprint, *Graph) ? TEXT("the graph was not made by this tool") : TEXT("");
	}

	void Compile(UBlueprint& Blueprint, TArray<FString>& Problems)
	{
		FCompilerResultsLog Results;
		FKismetEditorUtilities::CompileBlueprint(&Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
		for (const TSharedRef<FTokenizedMessage>& Message : Results.Messages)
		{
			if (Message->GetSeverity() <= EMessageSeverity::Warning)
			{
				Problems.Add(TEXT("compiler: ") + Message->ToText().ToString());
			}
		}
		if (Blueprint.Status == BS_Error and Problems.IsEmpty())
		{
			Problems.Add(TEXT("the Blueprint does not compile"));
		}
	}

	/** Struct values cannot be written into a variable's description, so they go into the compiled class defaults. */
	void SetVariableDefaults(const UBlueprint& Blueprint, const FJsonObject& Spec, TArray<FString>& Problems)
	{
		const TArray<TSharedPtr<FJsonValue>>* Variables = nullptr;
		if (not Spec.TryGetArrayField(TEXT("variables"), Variables))
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Variables)
		{
			const TSharedPtr<FJsonObject> Variable = Value->AsObject();
			FString Text;
			if (not Variable.IsValid() or not Variable->TryGetStringField(TEXT("default"), Text))
			{
				continue;
			}
			const FString Name = Variable->GetStringField(TEXT("name"));
			const FString Problem = UCoopBerlinAuthoring::SetText(Blueprint.GeneratedClass, Name, Text);
			if (not Problem.IsEmpty())
			{
				Problems.Add(Name + TEXT(": ") + Problem);
			}
		}
	}
}

#endif

FString UVelbertAuthoring::BuildStageGraph(UBlueprint* Blueprint, const FString& SpecJson)
{
#if WITH_EDITOR
	using namespace VelbertAuthoringPrivate;
	const FString Refusal = GetRefusal(Blueprint);
	if (not Refusal.IsEmpty())
	{
		return Refusal;
	}
	TSharedPtr<FJsonObject> Spec;
	if (not FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SpecJson), Spec) or not Spec.IsValid())
	{
		return TEXT("the description is no JSON object");
	}
	Blueprint->Modify();
	Blueprint->BlueprintDescription = BuiltMark;
	TArray<FString> Problems = FVelbertGraphBuilder(*Blueprint).Build(*Spec);
	Compile(*Blueprint, Problems);
	if (Problems.IsEmpty())
	{
		SetVariableDefaults(*Blueprint, *Spec, Problems);
	}
	if (Problems.IsEmpty() and not UEditorLoadingAndSavingUtils::SavePackages({Blueprint->GetPackage()}, false))
	{
		Problems.Add(TEXT("the Blueprint could not be saved"));
	}
	return FString::Join(Problems, TEXT("\n"));
#else
	return TEXT("editor only");
#endif
}

UObject* UVelbertAuthoring::SetInstanced(UObject* Owner, const FString& PropertyName, UClass* Class)
{
#if WITH_EDITOR
	if (not IsValid(Owner))
	{
		return nullptr;
	}
	const FObjectPropertyBase* const Property = FindFProperty<FObjectPropertyBase>(Owner->GetClass(), *PropertyName);
	if (Property == nullptr or (Class != nullptr and not Class->IsChildOf(Property->PropertyClass)))
	{
		return nullptr;
	}
	Owner->Modify();
	// Under class defaults the object is the template of every copy, so it must be visible from other packages.
	const EObjectFlags Flags = RF_Transactional | Owner->GetMaskedFlags(RF_PropagateToSubObjects);
	UObject* const Value = Class != nullptr ? NewObject<UObject>(Owner, Class, NAME_None, Flags) : nullptr;
	Property->SetObjectPropertyValue_InContainer(Owner, Value);
	Owner->MarkPackageDirty();
	return Value;
#else
	return nullptr;
#endif
}

void UVelbertAuthoring::MakeGround(UPrimitiveComponent* Floor)
{
#if WITH_EDITOR
	if (not IsValid(Floor))
	{
		return;
	}
	Floor->Modify();
	Floor->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Floor->SetCollisionObjectType(ECC_WorldStatic);
	Floor->SetCollisionResponseToAllChannels(ECR_Block);
	Floor->SetCollisionResponseToChannel(COLLISION_OBJ_BUILDING_PLACEMENT, ECR_Ignore);
	Floor->SetCanEverAffectNavigation(true);
	Floor->MarkPackageDirty();
#endif
}

FString UVelbertAuthoring::DescribeGraph(UBlueprint* Blueprint)
{
	FString Text;
#if WITH_EDITOR
	const UEdGraph* const Graph = IsValid(Blueprint) ? FBlueprintEditorUtils::FindEventGraph(Blueprint) : nullptr;
	if (Graph == nullptr)
	{
		return Text;
	}
	for (const UEdGraphNode* const Node : Graph->Nodes)
	{
		Text += FString::Printf(TEXT("%s | %d %d\n"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(),
		                        Node->NodePosX, Node->NodePosY);
	}
#endif
	return Text;
}
