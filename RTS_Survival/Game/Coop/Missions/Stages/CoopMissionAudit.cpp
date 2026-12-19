#include "../Host/CoopMissionManager.h"

#if WITH_EDITOR
#include "Engine/Blueprint.h"
#include "EdGraph/EdGraph.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"

namespace CoopMissionAudit
{
	bool Legacy(const UClass* Owner)
	{
		return Owner && (Owner == UMissionBase::StaticClass() || Owner->IsChildOf(AMissionManager::StaticClass())
			|| (Owner->IsChildOf(UMissionBase::StaticClass()) && not Owner->IsChildOf(UCoopMissionStage::StaticClass())));
	}

	bool Unsafe(const UEdGraphNode* Node, UClass* Context)
	{
		if (const auto* Call = Cast<UK2Node_CallFunction>(Node))
		{
			const UFunction* Function = Call->FunctionReference.ResolveMember<UFunction>(Context);
			return not Function || Legacy(Function->GetOwnerClass());
		}
		if (const auto* Event = Cast<UK2Node_Event>(Node))
		{
			const UFunction* Function = Event->EventReference.ResolveMember<UFunction>(Context);
			return Function && Legacy(Function->GetOwnerClass());
		}
		return false;
	}

	bool Check(UClass* Class, FString& Error)
	{
		const UBlueprint* Blueprint = Cast<UBlueprint>(Class->ClassGeneratedBy);
		if (not IsValid(Blueprint) || Blueprint->Status == BS_Error)
		{
			Error = Class->GetPathName();
			return false;
		}
		TArray<UEdGraph*> Graphs;
		Blueprint->GetAllGraphs(Graphs);
		for (const UEdGraph* Graph : Graphs)
		{
			if (not IsValid(Graph))
			{
				Error = Class->GetPathName();
				return false;
			}
			const auto* Bad = Graph->Nodes.FindByPredicate([Class](const TObjectPtr<UEdGraphNode>& Node)
			{
				return not IsValid(Node) || Unsafe(Node.Get(), Class);
			});
			if (Bad)
			{
				Error = Graph->GetPathName() + TEXT(".") + GetNameSafe(Bad->Get());
				return false;
			}
		}
		return true;
	}
}

bool ACoopMissionManager::AuditGraphs(FString& Error) const
{
	if (not ValidateStages() || not CoopMissionAudit::Check(GetClass(), Error))
	{
		return false;
	}
	for (const TObjectPtr<UCoopMissionStage>& Stage : M_Stages)
	{
		if (not CoopMissionAudit::Check(Stage->GetClass(), Error))
		{
			return false;
		}
	}
	return true;
}
#endif
