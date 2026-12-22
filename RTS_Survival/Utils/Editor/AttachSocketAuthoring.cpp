// Copyright (C) Bas Blokzijl - All rights reserved.

// Editor-only: asset scripts cannot set the bone a Blueprint component rides on, this command does.

#if WITH_EDITOR

#include "CoreMinimal.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "HAL/IConsoleManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"

namespace AttachSocketAuthoring
{
	static void SetAttachSocket(const TArray<FString>& Args)
	{
		constexpr int32 ExpectedArgCount = 3;
		if (Args.Num() != ExpectedArgCount)
		{
			UE_LOG(LogTemp, Error, TEXT("RTS.Authoring.SetAttachSocket <Blueprint> <Component> <Socket>"));
			return;
		}
		UBlueprint* const Blueprint = LoadObject<UBlueprint>(nullptr, *Args[0]);
		if (not IsValid(Blueprint) || not IsValid(Blueprint->SimpleConstructionScript))
		{
			UE_LOG(LogTemp, Error, TEXT("RTS.Authoring.SetAttachSocket: no Blueprint %s"), *Args[0]);
			return;
		}
		USCS_Node* const Node = Blueprint->SimpleConstructionScript->FindSCSNode(FName(*Args[1]));
		if (not IsValid(Node))
		{
			UE_LOG(LogTemp, Error, TEXT("RTS.Authoring.SetAttachSocket: %s adds no component %s"), *Args[0],
			       *Args[1]);
			return;
		}
		Node->Modify();
		Node->AttachToName = FName(*Args[2]);
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
		UE_LOG(LogTemp, Display, TEXT("RTS.Authoring.SetAttachSocket: %s.%s rides %s"), *Blueprint->GetName(),
		       *Args[1], *Args[2]);
	}

	static FAutoConsoleCommand SetAttachSocketCommand(
		TEXT("RTS.Authoring.SetAttachSocket"),
		TEXT("<Blueprint object path> <component added by it> <socket or bone on its parent>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&SetAttachSocket));
}

#endif // WITH_EDITOR
