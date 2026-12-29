// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertGraphBuilder.h"
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#if WITH_EDITOR

#include "Dom/JsonObject.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CreateDelegate.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_SwitchEnum.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Misc/Crc.h"

namespace VelbertGraphBuilderPrivate
{
	constexpr double NodeWidth = 320.0;
	constexpr double WideNodeWidth = 480.0;
	constexpr double ColumnGap = 90.0;
	constexpr double RowGap = 60.0;
	constexpr double EventGap = 220.0;
	constexpr double NodeHeadHeight = 60.0;
	constexpr double PinHeight = 28.0;
	// Input nodes hang a little lower than the line of execution, so that line stays straight and free.
	constexpr double InputDrop = 130.0;
	constexpr double CommentPadding = 50.0;
	constexpr double CommentTitleHeight = 60.0;
	// From this length on the text box makes a node visibly wider.
	constexpr int32 WideTextLength = 18;
	constexpr int32 DefaultSequencePins = 2;
	const FName ScheduleCallback = TEXT("Callback");
	const FName DelegateOutput = TEXT("OutputDelegate");
	const FName SwitchSelection = TEXT("Selection");
	const TCHAR* const TextNamespace = TEXT("VelbertStages");

	template <typename TNode>
	TNode* AddNode(UEdGraph& Graph, const TFunctionRef<void(TNode&)> Setup)
	{
		FGraphNodeCreator<TNode> Creator(Graph);
		TNode* const Node = Creator.CreateNode(false);
		Setup(*Node);
		Creator.Finalize();
		return Node;
	}

	FBox2D GetOutline(const UEdGraphNode& Node, const FVector2D& At)
	{
		int32 Inputs = 0;
		int32 Outputs = 0;
		bool bIsWide = false;
		for (const UEdGraphPin* const Pin : Node.Pins)
		{
			if (Pin->bHidden)
			{
				continue;
			}
			(Pin->Direction == EGPD_Input ? Inputs : Outputs)++;
			const int32 TextLength = FMath::Max(Pin->DefaultValue.Len(), Pin->DefaultTextValue.ToString().Len());
			bIsWide |= TextLength > WideTextLength;
		}
		const double Height = NodeHeadHeight + PinHeight * FMath::Max(Inputs, Outputs);
		return FBox2D(At, At + FVector2D(bIsWide ? WideNodeWidth : NodeWidth, Height));
	}

	bool GetPinType(const FString& Name, FEdGraphPinType& OutType)
	{
		const TMap<FString, FName> Simple = {
			{TEXT("bool"), UEdGraphSchema_K2::PC_Boolean},
			{TEXT("name"), UEdGraphSchema_K2::PC_Name},
			{TEXT("int"), UEdGraphSchema_K2::PC_Int}
		};
		if (const FName* const Category = Simple.Find(Name))
		{
			OutType.PinCategory = *Category;
			return true;
		}
		FString Path = Name;
		if (not Path.RemoveFromStart(TEXT("struct:")))
		{
			return false;
		}
		if (Path.RemoveFromEnd(TEXT("[]")))
		{
			OutType.ContainerType = EPinContainerType::Array;
		}
		UScriptStruct* const Struct = LoadObject<UScriptStruct>(nullptr, *Path);
		OutType.PinCategory = UEdGraphSchema_K2::PC_Struct;
		OutType.PinSubCategoryObject = Struct;
		return Struct != nullptr;
	}

	const TArray<TSharedPtr<FJsonValue>>& GetList(const FJsonObject& Object, const FString& Field)
	{
		static const TArray<TSharedPtr<FJsonValue>> Nothing;
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		return Object.TryGetArrayField(Field, List) ? *List : Nothing;
	}

	TSharedRef<FJsonObject> GetArgs(const FJsonObject& Object)
	{
		const TSharedPtr<FJsonObject>* Args = nullptr;
		return Object.TryGetObjectField(TEXT("args"), Args) ? Args->ToSharedRef() : MakeShared<FJsonObject>();
	}
}

FVelbertGraphBuilder::FVelbertGraphBuilder(UBlueprint& Blueprint)
	: M_Blueprint(&Blueprint)
	, M_Graph(FBlueprintEditorUtils::FindEventGraph(&Blueprint))
	, M_Schema(GetDefault<UEdGraphSchema_K2>())
{
}

TArray<FString> FVelbertGraphBuilder::Build(const FJsonObject& Spec)
{
	using namespace VelbertGraphBuilderPrivate;
	if (not M_Graph.IsValid())
	{
		Report(TEXT("the Blueprint has no event graph"));
		return M_Problems;
	}
	ClearGraph();
	AddVariables(Spec);
	AddEventNodes(Spec);
	// Calls and delegates look functions up on the skeleton class, so it has to know the new events first.
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(M_Blueprint.Get());
	double Top = 0.0;
	for (const TSharedPtr<FJsonValue>& Value : GetList(Spec, TEXT("events")))
	{
		const TSharedPtr<FJsonObject> Event = Value->AsObject();
		const TStrongObjectPtr<UK2Node_Event>* const Node = Event.IsValid()
			? M_Events.Find(Event->HasField(TEXT("event"))
				? Event->GetStringField(TEXT("event"))
				: Event->GetStringField(TEXT("custom")))
			: nullptr;
		if (Node != nullptr)
		{
			Top = DrawEvent(*Event, *Node->Get(), Top) + EventGap;
		}
	}
	ReportOverlaps();
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(M_Blueprint.Get());
	return M_Problems;
}

void FVelbertGraphBuilder::AddVariables(const FJsonObject& Spec)
{
	using namespace VelbertGraphBuilderPrivate;
	for (const TSharedPtr<FJsonValue>& Value : GetList(Spec, TEXT("variables")))
	{
		const TSharedPtr<FJsonObject> Variable = Value->AsObject();
		const FName Name(*Variable->GetStringField(TEXT("name")));
		const FString TypeName = Variable->GetStringField(TEXT("type"));
		FEdGraphPinType Type;
		if (not GetPinType(TypeName, Type))
		{
			Report(FString::Printf(TEXT("variable %s: unknown type %s"), *Name.ToString(), *TypeName));
			continue;
		}
		if (FBlueprintEditorUtils::FindNewVariableIndex(M_Blueprint.Get(), Name) != INDEX_NONE)
		{
			continue;
		}
		if (not FBlueprintEditorUtils::AddMemberVariable(M_Blueprint.Get(), Name, Type))
		{
			Report(FString::Printf(TEXT("variable %s could not be added"), *Name.ToString()));
		}
	}
}

void FVelbertGraphBuilder::ClearGraph()
{
	const TArray<TObjectPtr<UEdGraphNode>> Old = M_Graph->Nodes;
	for (UEdGraphNode* const Node : Old)
	{
		FBlueprintEditorUtils::RemoveNode(M_Blueprint.Get(), Node, true);
	}
}

void FVelbertGraphBuilder::AddEventNodes(const FJsonObject& Spec)
{
	for (const TSharedPtr<FJsonValue>& Value : VelbertGraphBuilderPrivate::GetList(Spec, TEXT("events")))
	{
		if (const TSharedPtr<FJsonObject> Event = Value->AsObject())
		{
			AddEventNode(*Event);
		}
	}
}

void FVelbertGraphBuilder::AddEventNode(const FJsonObject& Event)
{
	using namespace VelbertGraphBuilderPrivate;
	FString Name;
	if (Event.TryGetStringField(TEXT("custom"), Name))
	{
		UK2Node_Event* const Custom = AddNode<UK2Node_CustomEvent>(*M_Graph, [&Name](UK2Node_CustomEvent& Node)
		{
			Node.CustomFunctionName = FName(*Name);
			Node.bIsEditable = true;
		});
		M_Events.Add(Name, TStrongObjectPtr<UK2Node_Event>(Custom));
		return;
	}
	if (not Event.TryGetStringField(TEXT("event"), Name))
	{
		Report(TEXT("an event has neither \"event\" nor \"custom\""));
		return;
	}
	const UFunction* const Function = M_Blueprint->ParentClass->FindFunctionByName(FName(*Name));
	if (Function == nullptr or not UEdGraphSchema_K2::FunctionCanBePlacedAsEvent(Function))
	{
		Report(FString::Printf(TEXT("%s is no event of %s"), *Name, *M_Blueprint->ParentClass->GetName()));
		return;
	}
	UK2Node_Event* const Override = AddNode<UK2Node_Event>(*M_Graph, [&Name, Function](UK2Node_Event& Node)
	{
		Node.EventReference.SetExternalMember(FName(*Name), Function->GetOwnerClass());
		Node.bOverrideFunction = true;
	});
	M_Events.Add(Name, TStrongObjectPtr<UK2Node_Event>(Override));
}

double FVelbertGraphBuilder::DrawEvent(const FJsonObject& Event, UK2Node_Event& Node, const double Top)
{
	using namespace VelbertGraphBuilderPrivate;
	M_CurrentEvent = &Node;
	M_LastCall = nullptr;
	M_EventOutline = FBox2D(ForceInit);
	const FVector2D At(0.0, Top);
	Seat(Node, At);
	const FVector2D First(M_Outlines[&Node].Max.X + ColumnGap, Top);
	const double Bottom = FMath::Max(PlaceSteps(GetList(Event, TEXT("steps")), Node.FindPin(UEdGraphSchema_K2::PN_Then), First),
	                                 M_Outlines[&Node].Max.Y);
	FString Comment;
	if (not Event.TryGetStringField(TEXT("comment"), Comment))
	{
		Report(FString::Printf(TEXT("event %s has no comment"), *Node.GetFunctionName().ToString()));
	}
	AddComment(Comment, M_EventOutline);
	M_CurrentEvent = nullptr;
	return Bottom;
}

void FVelbertGraphBuilder::AddComment(const FString& Text, const FBox2D& Around)
{
	using namespace VelbertGraphBuilderPrivate;
	const FVector2D Size = Around.GetSize() + FVector2D(CommentPadding * 2.0, CommentPadding * 2.0 + CommentTitleHeight);
	(void)AddNode<UEdGraphNode_Comment>(*M_Graph, [&](UEdGraphNode_Comment& Node)
	{
		Node.NodePosX = FMath::RoundToInt32(Around.Min.X - CommentPadding);
		Node.NodePosY = FMath::RoundToInt32(Around.Min.Y - CommentPadding - CommentTitleHeight);
		Node.NodeWidth = FMath::RoundToInt32(Size.X);
		Node.NodeHeight = FMath::RoundToInt32(Size.Y);
		Node.NodeComment = Text;
	});
}

double FVelbertGraphBuilder::PlaceSteps(const TArray<TSharedPtr<FJsonValue>>& Steps, UEdGraphPin* Exec, FVector2D At)
{
	double Bottom = At.Y;
	for (int32 Index = 0; Index < Steps.Num(); ++Index)
	{
		const TSharedPtr<FJsonObject> Step = Steps[Index]->AsObject();
		if (not Step.IsValid())
		{
			Report(TEXT("a step is not an object"));
			continue;
		}
		const bool bSplits = Step->HasField(TEXT("if")) or Step->HasField(TEXT("sequence")) or Step->HasField(TEXT("switch"));
		if (bSplits and Index + 1 < Steps.Num())
		{
			Report(TEXT("steps after a branch, sequence or switch are never reached; put them into a sequence"));
		}
		double StepBottom = At.Y;
		if (Step->HasField(TEXT("call")))
		{
			StepBottom = PlaceCall(*Step, Exec, At);
		}
		else if (Step->HasField(TEXT("wait")))
		{
			StepBottom = PlaceWait(*Step, Exec, At);
		}
		else if (Step->HasField(TEXT("set")))
		{
			StepBottom = PlaceSet(*Step, Exec, At);
		}
		else if (Step->HasField(TEXT("if")))
		{
			StepBottom = PlaceBranch(*Step, Exec, At);
		}
		else if (Step->HasField(TEXT("sequence")))
		{
			StepBottom = PlaceSequence(*Step, Exec, At);
		}
		else if (Step->HasField(TEXT("switch")))
		{
			StepBottom = PlaceSwitch(*Step, Exec, At);
		}
		else
		{
			Report(TEXT("a step has none of: call, wait, set, if, sequence, switch"));
		}
		Bottom = FMath::Max(Bottom, StepBottom);
	}
	return Bottom;
}

double FVelbertGraphBuilder::PlaceCall(const FJsonObject& Step, UEdGraphPin*& Exec, FVector2D& At)
{
	UEdGraphNode* const Node = MakeCallNode(Step.GetStringField(TEXT("call")), false);
	if (Node == nullptr)
	{
		return At.Y;
	}
	M_LastCall = Node;
	return FinishStep(*Node, Exec, At, PlaceInputs(*Node, *VelbertGraphBuilderPrivate::GetArgs(Step), At));
}

double FVelbertGraphBuilder::PlaceWait(const FJsonObject& Step, UEdGraphPin*& Exec, FVector2D& At)
{
	using namespace VelbertGraphBuilderPrivate;
	UEdGraphNode* const Node = MakeCallNode(TEXT("ScheduleSingleCallback"), false);
	FString Then;
	if (Node == nullptr or not Step.TryGetStringField(TEXT("then"), Then))
	{
		Report(TEXT("a wait needs \"then\": the custom event that follows"));
		return At.Y;
	}
	SetLiteral(*Node->FindPinChecked(TEXT("DelaySeconds")), FString::FromInt(FMath::RoundToInt32(Step.GetNumberField(TEXT("wait")))));
	const FSource Link = MakeEventLink(Then, At + FVector2D(0.0, InputDrop));
	Connect(Link.Pin, Node->FindPin(ScheduleCallback));
	return FinishStep(*Node, Exec, At, Link.Extent);
}

double FVelbertGraphBuilder::PlaceSet(const FJsonObject& Step, UEdGraphPin*& Exec, FVector2D& At)
{
	using namespace VelbertGraphBuilderPrivate;
	const FString Name = Step.GetStringField(TEXT("set"));
	UEdGraphNode* const Node = AddNode<UK2Node_VariableSet>(*M_Graph, [&Name](UK2Node_VariableSet& Setter)
	{
		Setter.VariableReference.SetSelfMember(FName(*Name));
	});
	FVector2D Extent = At;
	SetInput(*Node, Name, Step.TryGetField(TEXT("to")), At + FVector2D(0.0, InputDrop), Extent);
	return FinishStep(*Node, Exec, At, Extent);
}

double FVelbertGraphBuilder::FinishStep(UEdGraphNode& Node, UEdGraphPin*& Exec, FVector2D& At, const FVector2D& Inputs)
{
	using namespace VelbertGraphBuilderPrivate;
	Seat(Node, FVector2D(FMath::Max(At.X, Inputs.X), At.Y));
	Connect(Exec, Node.FindPin(UEdGraphSchema_K2::PN_Execute));
	Exec = Node.FindPin(UEdGraphSchema_K2::PN_Then);
	At.X = M_Outlines[&Node].Max.X + ColumnGap;
	return FMath::Max(M_Outlines[&Node].Max.Y, Inputs.Y);
}

double FVelbertGraphBuilder::PlaceBranch(const FJsonObject& Step, UEdGraphPin* Exec, FVector2D At)
{
	using namespace VelbertGraphBuilderPrivate;
	UK2Node_IfThenElse* const Node = AddNode<UK2Node_IfThenElse>(*M_Graph, [](UK2Node_IfThenElse&) {});
	FVector2D Extent = At;
	SetInput(*Node, UEdGraphSchema_K2::PN_Condition.ToString(), Step.TryGetField(TEXT("if")),
	         At + FVector2D(0.0, InputDrop), Extent);
	UEdGraphPin* ThenPin = Exec;
	double Bottom = FinishStep(*Node, ThenPin, At, Extent);
	Bottom = FMath::Max(Bottom, PlaceSteps(GetList(Step, TEXT("then")), ThenPin, At));
	const TArray<TSharedPtr<FJsonValue>>& Else = GetList(Step, TEXT("else"));
	if (Else.IsEmpty())
	{
		return Bottom;
	}
	return PlaceSteps(Else, Node->GetElsePin(), FVector2D(At.X, Bottom + RowGap));
}

double FVelbertGraphBuilder::PlaceSequence(const FJsonObject& Step, UEdGraphPin* Exec, FVector2D At)
{
	using namespace VelbertGraphBuilderPrivate;
	const TArray<TSharedPtr<FJsonValue>>& Rows = GetList(Step, TEXT("sequence"));
	UK2Node_ExecutionSequence* const Node = AddNode<UK2Node_ExecutionSequence>(*M_Graph, [](UK2Node_ExecutionSequence&) {});
	for (int32 Pin = DefaultSequencePins; Pin < Rows.Num(); ++Pin)
	{
		// Through the interface: the class exports no functions of its own, a virtual call needs none.
		static_cast<IK2Node_AddPinInterface*>(Node)->AddInputPin();
	}
	UEdGraphPin* Unused = Exec;
	double Bottom = FinishStep(*Node, Unused, At, At);
	double RowTop = At.Y;
	for (int32 Row = 0; Row < Rows.Num(); ++Row)
	{
		const double RowBottom = PlaceSteps(Rows[Row]->AsArray(), Node->GetThenPinGivenIndex(Row), FVector2D(At.X, RowTop));
		Bottom = FMath::Max(Bottom, RowBottom);
		RowTop = RowBottom + RowGap;
	}
	return Bottom;
}

double FVelbertGraphBuilder::PlaceSwitch(const FJsonObject& Step, UEdGraphPin* Exec, FVector2D At)
{
	using namespace VelbertGraphBuilderPrivate;
	const TSharedPtr<FJsonObject>* On = nullptr;
	const TSharedPtr<FJsonObject>* Cases = nullptr;
	if (not Step.TryGetObjectField(TEXT("switch"), On) or not Step.TryGetObjectField(TEXT("cases"), Cases))
	{
		Report(TEXT("a switch needs \"switch\" (a value from elsewhere) and \"cases\""));
		return At.Y;
	}
	const FSource Value = MakeSource(**On, At + FVector2D(0.0, InputDrop));
	UEnum* const Enum = Value.Pin != nullptr ? Cast<UEnum>(Value.Pin->PinType.PinSubCategoryObject.Get()) : nullptr;
	if (Enum == nullptr)
	{
		Report(TEXT("a switch needs an enum value"));
		return At.Y;
	}
	UK2Node_SwitchEnum* const Node = AddNode<UK2Node_SwitchEnum>(*M_Graph, [Enum](UK2Node_SwitchEnum& Switch)
	{
		Switch.Enum = Enum;
	});
	Node->AdvancedPinDisplay = ENodeAdvancedPins::Shown;
	Connect(Value.Pin, Node->FindPin(SwitchSelection));
	UEdGraphPin* Unused = Exec;
	double Bottom = FinishStep(*Node, Unused, At, Value.Extent);
	double RowTop = At.Y;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Case : (*Cases)->Values)
	{
		UEdGraphPin* const CasePin = Node->FindPin(FName(*Case.Key), EGPD_Output);
		if (CasePin == nullptr)
		{
			Report(FString::Printf(TEXT("%s has no case %s"), *Enum->GetName(), *Case.Key));
			continue;
		}
		const double RowBottom = PlaceSteps(Case.Value->AsArray(), CasePin, FVector2D(At.X, RowTop));
		Bottom = FMath::Max(Bottom, RowBottom);
		RowTop = RowBottom + RowGap;
	}
	return Bottom;
}

FVector2D FVelbertGraphBuilder::PlaceInputs(UEdGraphNode& Node, const FJsonObject& Args, const FVector2D At)
{
	FVector2D Extent = At;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Arg : Args.Values)
	{
		const double Top = FMath::Max(Extent.Y, At.Y + VelbertGraphBuilderPrivate::InputDrop);
		SetInput(Node, Arg.Key, Arg.Value, FVector2D(At.X, Top), Extent);
	}
	return Extent;
}

void FVelbertGraphBuilder::SetInput(UEdGraphNode& Node, const FString& PinName, const TSharedPtr<FJsonValue>& Value,
                                   const FVector2D At, FVector2D& Extent)
{
	UEdGraphPin* const Pin = Node.FindPin(FName(*PinName), EGPD_Input);
	if (Pin == nullptr or not Value.IsValid())
	{
		Report(FString::Printf(TEXT("%s has no input %s, or it got no value"),
		                       *Node.GetNodeTitle(ENodeTitleType::ListView).ToString(), *PinName));
		return;
	}
	const TSharedPtr<FJsonObject>* Link = nullptr;
	if (Value->TryGetObject(Link))
	{
		const FSource Source = MakeSource(**Link, At);
		Connect(Source.Pin, Pin);
		Extent = FVector2D::Max(Extent, Source.Extent);
		return;
	}
	FString Text;
	if (not Value->TryGetString(Text))
	{
		Report(FString::Printf(TEXT("input %s: only text, numbers, booleans and links"), *PinName));
		return;
	}
	SetLiteral(*Pin, Text);
}

void FVelbertGraphBuilder::SetLiteral(UEdGraphPin& Pin, const FString& Text)
{
	if (Pin.PinType.PinCategory == UEdGraphSchema_K2::PC_Text)
	{
		// The key depends on the words alone, so a rebuild keeps translations.
		const FString Key = FString::Printf(TEXT("%08X"), FCrc::StrCrc32(*Text));
		M_Schema->TrySetDefaultText(Pin, FText::AsLocalizable_Advanced(VelbertGraphBuilderPrivate::TextNamespace, Key, Text));
		return;
	}
	const FString Problem = M_Schema->IsPinDefaultValid(&Pin, Text, nullptr, FText::GetEmpty());
	if (not Problem.IsEmpty())
	{
		Report(FString::Printf(TEXT("%s = \"%s\": %s"), *Pin.PinName.ToString(), *Text, *Problem));
		return;
	}
	M_Schema->TrySetDefaultValue(Pin, Text);
}

FVelbertGraphBuilder::FSource FVelbertGraphBuilder::MakeSource(const FJsonObject& Value, const FVector2D At)
{
	FString Name;
	if (Value.TryGetStringField(TEXT("var"), Name))
	{
		return MakeVariable(Name, At);
	}
	if (Value.HasField(TEXT("pure")))
	{
		return MakePure(Value, At);
	}
	FSource Source;
	Source.Extent = At;
	if (Value.TryGetStringField(TEXT("param"), Name) and M_CurrentEvent != nullptr)
	{
		Source.Pin = M_CurrentEvent->FindPin(FName(*Name), EGPD_Output);
	}
	if (Value.HasField(TEXT("last")) and M_LastCall != nullptr)
	{
		Source.Pin = M_LastCall->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output);
	}
	if (Source.Pin == nullptr)
	{
		Report(FString::Printf(TEXT("a value needs \"var\", \"pure\", \"last\" or a \"param\" that the event has (%s)"), *Name));
	}
	return Source;
}

FVelbertGraphBuilder::FSource FVelbertGraphBuilder::MakePure(const FJsonObject& Value, const FVector2D At)
{
	using namespace VelbertGraphBuilderPrivate;
	FSource Source;
	Source.Extent = At;
	UEdGraphNode* const Node = MakeCallNode(Value.GetStringField(TEXT("pure")), true);
	if (Node == nullptr)
	{
		return Source;
	}
	const TSharedRef<FJsonObject> Args = MakeShared<FJsonObject>(*GetArgs(Value));
	const TSharedPtr<FJsonObject>* On = nullptr;
	if (Value.TryGetObjectField(TEXT("on"), On))
	{
		Args->SetObjectField(UEdGraphSchema_K2::PN_Self.ToString(), *On);
	}
	FVector2D Inputs = At;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Arg : Args->Values)
	{
		SetInput(*Node, Arg.Key, Arg.Value, FVector2D(At.X, Inputs.Y), Inputs);
	}
	FString Field;
	UEdGraphPin* Result = Node->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output);
	if (Result != nullptr and Value.TryGetStringField(TEXT("field"), Field))
	{
		M_Schema->SplitPin(Result, false);
		Result = Node->FindPin(FName(*(UEdGraphSchema_K2::PN_ReturnValue.ToString() + TEXT("_") + Field)), EGPD_Output);
	}
	if (Result == nullptr)
	{
		Report(FString::Printf(TEXT("%s gives no value %s"), *Value.GetStringField(TEXT("pure")), *Field));
	}
	Seat(*Node, FVector2D(FMath::Max(At.X, Inputs.X), At.Y));
	Source.Pin = Result;
	Source.Extent = FVector2D(M_Outlines[Node].Max.X + ColumnGap, FMath::Max(Inputs.Y, M_Outlines[Node].Max.Y + RowGap));
	return Source;
}

FVelbertGraphBuilder::FSource FVelbertGraphBuilder::MakeVariable(const FString& Name, const FVector2D At)
{
	using namespace VelbertGraphBuilderPrivate;
	UEdGraphNode* const Node = AddNode<UK2Node_VariableGet>(*M_Graph, [&Name](UK2Node_VariableGet& Getter)
	{
		Getter.VariableReference.SetSelfMember(FName(*Name));
	});
	Seat(*Node, At);
	FSource Source;
	Source.Pin = Node->FindPin(FName(*Name), EGPD_Output);
	Source.Extent = M_Outlines[Node].Max + FVector2D(ColumnGap, RowGap);
	if (Source.Pin == nullptr)
	{
		Report(FString::Printf(TEXT("there is no variable %s"), *Name));
	}
	return Source;
}

FVelbertGraphBuilder::FSource FVelbertGraphBuilder::MakeEventLink(const FString& EventName, const FVector2D At)
{
	using namespace VelbertGraphBuilderPrivate;
	if (not M_Events.Contains(EventName))
	{
		Report(FString::Printf(TEXT("a wait leads to the unknown event %s"), *EventName));
	}
	UK2Node_CreateDelegate* const Node = AddNode<UK2Node_CreateDelegate>(*M_Graph, [](UK2Node_CreateDelegate&) {});
	Node->SetFunction(FName(*EventName));
	Seat(*Node, At);
	FSource Source;
	Source.Pin = Node->FindPin(DelegateOutput, EGPD_Output);
	Source.Extent = M_Outlines[Node].Max + FVector2D(ColumnGap, RowGap);
	return Source;
}

UEdGraphNode* FVelbertGraphBuilder::MakeCallNode(const FString& Name, const bool bMustBePure)
{
	UFunction* const Function = FindFunction(Name);
	if (Function == nullptr)
	{
		Report(FString::Printf(TEXT("there is no function %s"), *Name));
		return nullptr;
	}
	if (Function->HasAnyFunctionFlags(FUNC_BlueprintPure) != bMustBePure)
	{
		Report(FString::Printf(TEXT("%s is %s"), *Name, bMustBePure ? TEXT("not pure") : TEXT("pure, it cannot be a step")));
		return nullptr;
	}
	const bool bIsOwnEvent = M_Events.Contains(Name);
	return VelbertGraphBuilderPrivate::AddNode<UK2Node_CallFunction>(*M_Graph, [&](UK2Node_CallFunction& Node)
	{
		if (bIsOwnEvent)
		{
			Node.FunctionReference.SetSelfMember(FName(*Name));
			return;
		}
		Node.SetFromFunction(Function);
	});
}

UFunction* FVelbertGraphBuilder::FindFunction(const FString& Name) const
{
	FString ClassName;
	FString FunctionName;
	if (Name.Split(TEXT("."), &ClassName, &FunctionName))
	{
		const UClass* const Class = FindFirstObject<UClass>(*ClassName, EFindFirstObjectOptions::NativeFirst);
		return Class != nullptr ? Class->FindFunctionByName(FName(*FunctionName)) : nullptr;
	}
	const UClass* const Own = M_Blueprint->SkeletonGeneratedClass != nullptr
		? M_Blueprint->SkeletonGeneratedClass.Get()
		: M_Blueprint->ParentClass.Get();
	return Own != nullptr ? Own->FindFunctionByName(FName(*Name)) : nullptr;
}

void FVelbertGraphBuilder::Connect(UEdGraphPin* From, UEdGraphPin* To)
{
	if (From == nullptr or To == nullptr)
	{
		Report(TEXT("a connection misses one end"));
		return;
	}
	if (not M_Schema->TryCreateConnection(From, To))
	{
		Report(FString::Printf(TEXT("%s does not fit %s"), *From->PinName.ToString(), *To->PinName.ToString()));
	}
}

void FVelbertGraphBuilder::Seat(UEdGraphNode& Node, const FVector2D& At)
{
	Node.NodePosX = FMath::RoundToInt32(At.X);
	Node.NodePosY = FMath::RoundToInt32(At.Y);
	const FBox2D Outline = VelbertGraphBuilderPrivate::GetOutline(Node, At);
	M_Outlines.Add(&Node, Outline);
	M_EventOutline += Outline;
}

void FVelbertGraphBuilder::ReportOverlaps()
{
	TArray<UEdGraphNode*> Nodes;
	M_Outlines.GetKeys(Nodes);
	for (int32 First = 0; First < Nodes.Num(); ++First)
	{
		for (int32 Second = First + 1; Second < Nodes.Num(); ++Second)
		{
			if (M_Outlines[Nodes[First]].Intersect(M_Outlines[Nodes[Second]]))
			{
				Report(FString::Printf(TEXT("%s lies on %s"),
				                       *Nodes[First]->GetNodeTitle(ENodeTitleType::ListView).ToString(),
				                       *Nodes[Second]->GetNodeTitle(ENodeTitleType::ListView).ToString()));
			}
		}
	}
}

void FVelbertGraphBuilder::Report(const FString& Problem)
{
	M_Problems.Add(Problem);
}

#endif
