// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#if WITH_EDITOR

#include "UObject/StrongObjectPtr.h"

class FJsonObject;
class FJsonValue;
class UBlueprint;
class UClass;
class UEdGraph;
class UEdGraphNode;
class UEdGraphPin;
class UEdGraphSchema_K2;
class UFunction;
class UK2Node_Event;

/**
 * @brief Draws the event graph of one stage Blueprint from a JSON description, so the graphs stay readable and can be
 * made again at any time. The format is described at the top of Tools/VelbertMap/mission/content/stages.json.
 * @note Lives only for one call of UVelbertAuthoring::BuildStageGraph.
 */
class FVelbertGraphBuilder
{
public:
	explicit FVelbertGraphBuilder(UBlueprint& Blueprint);

	/**
	 * @brief Replaces the graph with the one the description asks for.
	 * @param Spec One Blueprint: variables and events.
	 * @return Everything that could not be built, empty on success.
	 */
	TArray<FString> Build(const FJsonObject& Spec);

private:
	/** A value that comes from another node, with the corner up to which that node's drawing reaches. */
	struct FSource
	{
		UEdGraphPin* Pin = nullptr;
		FVector2D Extent = FVector2D::ZeroVector;
	};

	void AddVariables(const FJsonObject& Spec);
	void ClearGraph();
	void AddEventNodes(const FJsonObject& Spec);
	void AddEventNode(const FJsonObject& Event);
	double DrawEvent(const FJsonObject& Event, UK2Node_Event& Node, double Top);
	void AddComment(const FString& Text, const FBox2D& Around);

	/** @return How far down the drawing of these steps reaches. */
	double PlaceSteps(const TArray<TSharedPtr<FJsonValue>>& Steps, UEdGraphPin* Exec, FVector2D At);
	double PlaceCall(const FJsonObject& Step, UEdGraphPin*& Exec, FVector2D& At);
	double PlaceWait(const FJsonObject& Step, UEdGraphPin*& Exec, FVector2D& At);
	double PlaceSet(const FJsonObject& Step, UEdGraphPin*& Exec, FVector2D& At);
	double PlaceBranch(const FJsonObject& Step, UEdGraphPin* Exec, FVector2D At);
	double PlaceSequence(const FJsonObject& Step, UEdGraphPin* Exec, FVector2D At);
	double PlaceSwitch(const FJsonObject& Step, UEdGraphPin* Exec, FVector2D At);
	double FinishStep(UEdGraphNode& Node, UEdGraphPin*& Exec, FVector2D& At, const FVector2D& Inputs);

	/** @return Where the node itself may stand: right of the nodes that feed it; Y is how far down those reach. */
	FVector2D PlaceInputs(UEdGraphNode& Node, const FJsonObject& Args, FVector2D At);
	FSource MakeSource(const FJsonObject& Value, FVector2D At);
	FSource MakePure(const FJsonObject& Value, FVector2D At);
	FSource MakeVariable(const FString& Name, FVector2D At);
	FSource MakeEventLink(const FString& EventName, FVector2D At);
	void SetInput(UEdGraphNode& Node, const FString& PinName, const TSharedPtr<FJsonValue>& Value, FVector2D At,
	              FVector2D& Extent);
	void SetLiteral(UEdGraphPin& Pin, const FString& Text);

	UEdGraphNode* MakeCallNode(const FString& Name, bool bMustBePure);
	UFunction* FindFunction(const FString& Name) const;
	void Connect(UEdGraphPin* From, UEdGraphPin* To);
	void Seat(UEdGraphNode& Node, const FVector2D& At);
	void ReportOverlaps();
	void Report(const FString& Problem);

	TStrongObjectPtr<UBlueprint> M_Blueprint;
	TStrongObjectPtr<UEdGraph> M_Graph;
	const UEdGraphSchema_K2* M_Schema = nullptr;
	// Only valid while the event is being drawn: its outputs are what "param" refers to.
	UK2Node_Event* M_CurrentEvent = nullptr;
	// The last function a step called: its result is what "last" refers to.
	UEdGraphNode* M_LastCall = nullptr;
	TMap<FString, TStrongObjectPtr<UK2Node_Event>> M_Events;
	// Estimated outlines of the nodes; the real size exists only once the graph is on screen.
	TMap<UEdGraphNode*, FBox2D> M_Outlines;
	FBox2D M_EventOutline = FBox2D(ForceInit);
	TArray<FString> M_Problems;
};

#endif
