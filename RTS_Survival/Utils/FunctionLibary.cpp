// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HFunctionLibary.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "NavigationSystem.h"
#include "Components/BoxComponent.h"
#include "EnvironmentQuery/EnvQueryDebugHelpers.h"
#include "Kismet/KismetMathLibrary.h"
#include "Misc/MessageDialog.h"
#include "Logging/LogMacros.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/OutputDevice.h"
#include "NavAreas/NavArea_Default.h"
#include "NavMesh/NavMeshPath.h"
#include "NavMesh/RecastNavMesh.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinSubsystem.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilityReads.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Tanks/VehicleFooting.h"

class ARecastNavMesh;
DEFINE_LOG_CATEGORY(LogRTS);

namespace
{
	bool bGRTSErrorDialogSuppressedByUser = false;
	int32 GRTSModalDialogSuppressionDepth = 0;
}

RTSFunctionLibrary::RTSFunctionLibrary()
{
}

RTSFunctionLibrary::~RTSFunctionLibrary()
{
}

void RTSFunctionLibrary::PrintString(
	const FString& StringToPrint,
	const FColor Color, const float Time)
{
	if (GEngine != nullptr)
	{
		GEngine->AddOnScreenDebugMessage(-1, Time, Color, StringToPrint);
	}
	UE_LOG(LogTemp, Log, TEXT("%s"), *StringToPrint);
}

void RTSFunctionLibrary::PrintString(const FVector& Location, const UObject* WorldContextObject,
                                     const FString& StringToPrint,
                                     const FColor Color, const float Time)
{
	if (not WorldContextObject)
	{
		return;
	}
	if (const UWorld* World = WorldContextObject->GetWorld())
	{
		DrawDebugString(World, Location, StringToPrint, nullptr, Color, Time);
	}
}

void RTSFunctionLibrary::Print(UObject* ObjectWeprint)
{
	if (GEngine != nullptr)
	{
		if (ObjectWeprint != nullptr)
		{
			FString StringToPrint = ObjectWeprint->GetName();
			GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Blue, StringToPrint);
		}
	}
}

void RTSFunctionLibrary::NullWarning(FString VariableName)
{
	UE_LOG(LogTemp, Error, TEXT( "%s  = NULL"), *VariableName);
}

int32 RTSFunctionLibrary::RoundToNearestMultipleOf(const int32 Value, const int32 Multiple)
{
	return (Value / Multiple) * Multiple;
}

void RTSFunctionLibrary::ReportNullErrorInitialisation(
	const UObject* Object,
	const FString& VariableName,
	const FString& FunctionName)
{
	FString Name;
	if (IsValid(Object))
	{
		Name = Object->GetName();
	}
	else
	{
		Name = "Object NULL";
	}
	const FString Report = "Failed to initialize variable: " + VariableName
		+ " in actor: " + Name
		+ "\n at function: " + FunctionName
		+ "This data is not accessible at Init?";

	ReportError(Report, false);
}

void RTSFunctionLibrary::ReportErrorVariableNotInitialised(
	const UObject* Object,
	const FString& VariableName,
	const FString& FunctionName,
	const AActor* DerivedBpContext)
{
	FString ObjectName;
	if (IsValid(Object))
	{
		ObjectName = Object->GetName();
	}
	else
	{
		ObjectName = "Object NULL";
	}
	FString Context = "";
	if (IsValid(DerivedBpContext))
	{
		Context = "Make sure to set variable in derived bp of actor: " + DerivedBpContext->GetName();
	}
	FString Report = "Variable found unitialised in Object:" + ObjectName
		+ "\n Variable Name: " + VariableName
		+ "\n at function: " + FunctionName
		+ "\n" + Context;

	ReportError(Report, false);
}

void RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(const UObject* Object, const FString& VariableName,
                                                                  const FString& FunctionName,
                                                                  const UObject* DerivedBpContext)
{
	FString ObjectName;
	if (IsValid(Object))
	{
		ObjectName = Object->GetName();
	}
	else
	{
		ObjectName = "Object NULL";
	}
	FString Context = "";
	if (IsValid(DerivedBpContext))
	{
		Context = "Make sure to set variable in derived bp of actor: " + DerivedBpContext->GetName();
	}
	FString Report = "Variable found unitialised in Object:" + ObjectName
		+ "\n Variable Name: " + VariableName
		+ "\n at function: " + FunctionName
		+ "\n" + Context;

	ReportError(Report, false);
}

void RTSFunctionLibrary::ReportError(FString Text, const bool ResetErrorSuppression)
{
	if (ResetErrorSuppression)
	{
		bGRTSErrorDialogSuppressedByUser = false;
	}
	if (bGRTSErrorDialogSuppressedByUser)
	{
		return;
	}

#if WITH_EDITOR
	if (GRTSModalDialogSuppressionDepth > 0)
	{
		UE_LOG(LogRTS, Error, TEXT("%s"), *Text);
		return;
	}
#endif

	FString StackTrace;
	StackTrace += Text;
	StackTrace += "\n\nStack Trace:\n";

#if WITH_EDITOR
	// Capture the stack trace
	const int32 MaxStackTraceDepth = 8;
	uint64 BackTrace[MaxStackTraceDepth];
	int32 NumStackFrames = FPlatformStackWalk::CaptureStackBackTrace(BackTrace, MaxStackTraceDepth);

	// Array to store symbol information
	TArray<FProgramCounterSymbolInfo> SymbolInfoArray;
	SymbolInfoArray.SetNumUninitialized(NumStackFrames);

	for (int32 Index = 0; Index < NumStackFrames; ++Index)
	{
		FPlatformStackWalk::ProgramCounterToSymbolInfo(BackTrace[Index], SymbolInfoArray[Index]);
	}

	// Convert stack trace to string
	for (int32 Index = 0; Index < NumStackFrames; ++Index)
	{
		const FProgramCounterSymbolInfo& SymbolInfo = SymbolInfoArray[Index];
		StackTrace += FString::Printf(TEXT("Symbol %d:\n"), Index + 1);
		StackTrace += FString::Printf(TEXT("  Function: %s\n"), ANSI_TO_TCHAR(SymbolInfo.FunctionName));
		StackTrace += FString::Printf(TEXT("  File: %s\n"), ANSI_TO_TCHAR(SymbolInfo.Filename));
		StackTrace += FString::Printf(TEXT("  Line: %d\n"), SymbolInfo.LineNumber);
	}

	// Show the error message with the stack trace and Yes/No buttons
	FText ErrorMessage = FText::FromString(StackTrace);
	FText DialogTitle = FText::FromString(TEXT("Error, Suppress errors?"));

	EAppReturnType::Type ReturnType = FMessageDialog::Open(EAppMsgType::YesNo, ErrorMessage, DialogTitle);

	// Handle the button press
	if (ReturnType == EAppReturnType::Yes)
	{
		// Suppress the errors so we can exit the game.
		bGRTSErrorDialogSuppressedByUser = true;
	}

#else
    // Log the error message
    UE_LOG(LogRTS, Error, TEXT("%s"), *Text);

#if !UE_BUILD_SHIPPING
	// Print the call stack to the RTSlog. Not in shipping: there are no symbols to resolve it with, and the
	// stack walk on every error would cost players frame time. Game thread only: stack walks from worker threads
	// (async physics ticks) race the symbol handler and hung a Development soak.
	if (IsInGameThread())
	{
		FDebug::DumpStackTraceToLog(ELogVerbosity::Error);
	}
#endif

#endif
}

void RTSFunctionLibrary::PushModalDialogSuppression()
{
	GRTSModalDialogSuppressionDepth++;
}

void RTSFunctionLibrary::PopModalDialogSuppression()
{
	GRTSModalDialogSuppressionDepth = FMath::Max(0, GRTSModalDialogSuppressionDepth - 1);
}

void RTSFunctionLibrary::ReportWarning(FString Text)
{
	PrintString("WARNING: " + Text, FColor::Red);
}

void RTSFunctionLibrary::DisplayNotification(const FText& Text)
{
#if WITH_EDITOR
	if (GRTSModalDialogSuppressionDepth > 0)
	{
		UE_LOG(LogRTS, Display, TEXT("%s"), *Text.ToString());
		return;
	}

	EAppReturnType::Type ReturnType = FMessageDialog::Open(EAppMsgType::Type::Ok, Text);
#endif
}

void RTSFunctionLibrary::DisplayNotification(const FString& Text)
{
#if WITH_EDITOR
	if (GRTSModalDialogSuppressionDepth > 0)
	{
		UE_LOG(LogRTS, Display, TEXT("%s"), *Text);
		return;
	}

	EAppReturnType::Type ReturnType = FMessageDialog::Open(EAppMsgType::Type::Ok, FText::FromString(Text));
#endif
}

void RTSFunctionLibrary::DrawDebugAtLocation(
	const UObject* WorldContext,
	const FVector& Location,
	const FString& Text,
	const FColor Color,
	const float Duration)
{
	if (IsValid(WorldContext))
	{
		if (const UWorld* World = WorldContext->GetWorld())
		{
			DrawDebugString(World, Location, Text, nullptr, Color, Duration);
		}
	}
}

void RTSFunctionLibrary::ReportNullErrorComponent(
	const UObject* Object,
	const FString& ComponentName,
	const FString& FunctionName)
{
	FString ActorName = "Actor NULL";
	if (IsValid(Object))
	{
		ActorName = Object->GetName();
	}
	ReportError("Component: " + ComponentName + " is either null or invalid in actor: " + ActorName
		+ "\n at function: " + FunctionName
		+ "\n Forgot to add this component to the derived blueprint?");
}

void RTSFunctionLibrary::ReportFailedCastError(
	const FString& CastedObjectName,
	const FString& ExpectedType,
	const FString& FunctionName)
{
	ReportError("Failed to cast object: " + CastedObjectName + " to type: " + ExpectedType
		+ "\n at function: " + FunctionName);
}

void RTSFunctionLibrary::PrintToLog(FString Text, bool bIsWarning)
{
	if (bIsWarning)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Text);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("%s"), *Text);
	}
}

void RTSFunctionLibrary::SetRotatorToZeroes(FRotator& Rotator)
{
	Rotator.Yaw = 0.0;
	Rotator.Roll = 0.0;
	Rotator.Pitch = 0.0;
} //SetRotatorToZeroes

float RTSFunctionLibrary::SingedAngleTo(
	const FVector Source,
	const FVector Dest,
	const FVector NormalToPlane)
{
	float angle = UKismetMathLibrary::FindLookAtRotation(Source, Dest).Yaw;
	UE_LOG(LogTemp, Log, TEXT("angle : %f"), angle);
	float dot = Source.Cross(Dest).Dot(NormalToPlane);
	UE_LOG(LogTemp, Log, TEXT("dot : %d"), dot);
	// Are the cross and perpendicular vectors pointing in the same direction?
	return dot < 0 ? -angle : angle;
}

bool RTSFunctionLibrary::RTSIsValid(AActor* ActorToCheck)
{
	if (!IsValid(ActorToCheck))
	{
		return false;
	}
	return ActorToCheck->IsUnitAlive();
}

bool RTSFunctionLibrary::RTSIsValidWeak(const TWeakObjectPtr<AActor> ActorToCheck)
{
	if(not ActorToCheck.IsValid())
	{
		return false;
	}
	return ActorToCheck->IsUnitAlive();
}

namespace RTSTargetVisibility
{
	// Everything else that hides a unit (still spawning, parked, packed up) also turns its collision off, so a
	// fog mark left on such a unit does not count.
	bool GetIsHiddenOnlyByFog(const AActor& Actor)
	{
		using DeveloperSettings::GamePlay::FoW::TagUnitHiddenByFog;
		return Actor.GetActorEnableCollision() && Actor.Tags.Contains(TagUnitHiddenByFog);
	}

	// All AI players share one view: units of player 1 (and things nobody owns) must be in the enemy vision,
	// units of AI players are always seen unless something other than the fog hides them.
	bool GetIsVisibleToAIPlayers(const AActor& AliveActor, const int32 TargetOwner)
	{
		using DeveloperSettings::GamePlay::FoW::TagUnitInEnemyVision;
		const bool bIsOwnedByAIPlayer = TargetOwner != INDEX_NONE
			&& FRTSPlayers::IsValidAIPlayer(FRTSPlayers::NormalizePlayer(TargetOwner));
		if (not bIsOwnedByAIPlayer)
		{
			return not AliveActor.IsHidden() && AliveActor.Tags.Contains(TagUnitInEnemyVision);
		}
		return not AliveActor.IsHidden() || GetIsHiddenOnlyByFog(AliveActor);
	}

	/**
	 * @brief GetIsVisibleToAIPlayers for callers that do not know the owner yet: weapons check their target often,
	 * and the tags settle most cases without the owner lookup.
	 * @param AliveActor Valid actor that is alive.
	 * @return True if the units of AI players see the actor.
	 */
	bool GetIsVisibleToAIPlayersLookUpOwner(const AActor& AliveActor)
	{
		using DeveloperSettings::GamePlay::FoW::TagUnitInEnemyVision;
		const bool bNeedsOwner = AliveActor.IsHidden()
			                         ? GetIsHiddenOnlyByFog(AliveActor)
			                         : not AliveActor.Tags.Contains(TagUnitInEnemyVision);
		if (not bNeedsOwner)
		{
			// Hidden by more than the fog, or in the enemy vision: the same answer for every owner.
			return not AliveActor.IsHidden();
		}
		return GetIsVisibleToAIPlayers(AliveActor, FRTSPlayers::GetOwningPlayerOfActor(&AliveActor));
	}

	// ---- Only reached while FRTSHostVisibilityReads is enabled: a person drives a slot other than player 1 ----

	// What the grid of the target's world says about the spot the target stands on.
	struct FGridAnswer
	{
		// Bits of the players whose vision circles cover the spot.
		uint8 GridMask = 0;
		// Bits of the slots a person drives in the target's world.
		uint8 HumanPlayersMask = 0;
	};

	/**
	 * @brief Reads which players see the spot an actor stands on from the host's visibility grid.
	 * @param OutGridAnswer Only set when true is returned.
	 * @return False when the grid has no answer for this actor: its world does not read a grid (another world of
	 * the process does), the map has no fog manager, the grid was not rebuilt since it was turned on, or the actor
	 * is outside the map square (aircraft flying in, arrival columns, drop ships). The caller then answers as it
	 * does with one human player.
	 */
	bool TryGetGridAnswerAtActor(const AActor& AliveActor, FGridAnswer& OutGridAnswer)
	{
		// The grid belongs to the game thread; worker threads get the finished masks (FAsyncTargetUnit).
		check(IsInGameThread());
		const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfReadByGameplay(&AliveActor);
		if (Grid == nullptr || not Grid->TryGetMaskAtLocation(AliveActor.GetActorLocation(), OutGridAnswer.GridMask))
		{
			return false;
		}
		OutGridAnswer.GridMask = UFowComp::GetMaskThroughHiding(AliveActor, OutGridAnswer.GridMask);
		OutGridAnswer.HumanPlayersMask = Grid->GetHumanPlayersMask();
		return true;
	}

	/**
	 * @return The slot the rules below judge an owner by: an unset owner (222) is the first AI player, as everywhere
	 * else (FRTSPlayers::NormalizePlayer); INDEX_NONE (no RTS component) and the neutral owner stay nobody's.
	 */
	int32 GetOwnerSlotInGrid(const int32 TargetOwner)
	{
		return TargetOwner == INDEX_NONE ? INDEX_NONE : FRTSPlayers::NormalizePlayer(TargetOwner);
	}

	/**
	 * @brief A person sees the units of the own team anywhere, everything else where the team has vision.
	 * @param OwnerSlot Owner of the target as GetOwnerSlotInGrid gives it.
	 */
	bool GetIsVisibleToHumanInGrid(const int32 OwnerSlot, const int32 ViewerPlayer, const uint8 GridMask)
	{
		if (FRTSPlayers::IsValidPlayer(OwnerSlot) && FRTSPlayers::AreAllied(ViewerPlayer, OwnerSlot))
		{
			return true;
		}
		return (GridMask & FRTSPlayers::GetFriendlyMask(ViewerPlayer)) != 0;
	}

	/**
	 * @brief The AI players keep their one shared view. Only the units of a person other than player 1 are new to
	 * it: the fog on screen never marks them as in the enemy vision, so the vision circles of the AI players that
	 * fight the owner decide. An AI player on the owner's team gives no vision here and gets the shared answer, the
	 * way an AI ally of player 1 is answered for the units of player 1.
	 * @param OwnerSlot Owner of the target as GetOwnerSlotInGrid gives it.
	 */
	bool GetIsVisibleToAIPlayersInGrid(const AActor& AliveActor, const int32 OwnerSlot, const FGridAnswer& GridAnswer)
	{
		const bool bIsOwnedByOtherHuman = OwnerSlot != RTSPlayers::HumanPlayer
			&& FRTSPlayers::IsPlayerInMask(OwnerSlot, GridAnswer.HumanPlayersMask);
		if (not bIsOwnedByOtherHuman)
		{
			return GetIsVisibleToAIPlayers(AliveActor, OwnerSlot);
		}
		const uint8 HostileAIPlayers = static_cast<uint8>(
			RTSPlayers::AllPlayersMask & ~GridAnswer.HumanPlayersMask & FRTSPlayers::GetHostileMask(OwnerSlot));
		return (GridAnswer.GridMask & HostileAIPlayers) != 0;
	}
	/**
	 * @brief RTSIsVisibleTargetOfOwner answered from the grid.
	 * @param bOutIsVisible Whether the viewer sees the actor; only set when true is returned.
	 * @return False when the grid has no answer for this actor.
	 */
	bool TryGetIsVisibleInGrid(const AActor& AliveActor, const int32 TargetOwner, const int32 ViewerPlayer,
	                           bool& bOutIsVisible)
	{
		if (const auto* Vision = FRTSVisionBindings::Matches ? FRTSVisionBindings::Find(AliveActor.GetWorld()) : nullptr)
		{
			bOutIsVisible = FRTSPlayers::IsPlayerInMask(ViewerPlayer, Vision->TargetMask(AliveActor));
			return true;
		}
		FGridAnswer GridAnswer;
		if (not TryGetGridAnswerAtActor(AliveActor, GridAnswer))
		{
			return false;
		}
		if (FRTSHostVisibilityReads::GetIsHiddenForNonFogReason(AliveActor))
		{
			bOutIsVisible = false;
			return true;
		}
		const int32 OwnerSlot = GetOwnerSlotInGrid(TargetOwner);
		bOutIsVisible = FRTSPlayers::IsPlayerInMask(ViewerPlayer, GridAnswer.HumanPlayersMask)
			                ? GetIsVisibleToHumanInGrid(OwnerSlot, ViewerPlayer, GridAnswer.GridMask)
			                : GetIsVisibleToAIPlayersInGrid(AliveActor, OwnerSlot, GridAnswer);
		return true;
	}
	/**
	 * @brief RTSGetVisibleToMask answered from the grid: one bit per person, the AI players share theirs.
	 * @param OutVisibleToMask Bits of the players that see the actor; only set when true is returned.
	 * @return False when the grid has no answer for this actor.
	 */
	bool TryGetVisibleToMaskInGrid(const AActor& AliveActor, const int32 TargetOwner, uint8& OutVisibleToMask)
	{
		if (const auto* Vision = FRTSVisionBindings::Matches ? FRTSVisionBindings::Find(AliveActor.GetWorld()) : nullptr)
		{
			OutVisibleToMask = Vision->TargetMask(AliveActor);
			return true;
		}
		FGridAnswer GridAnswer;
		if (not TryGetGridAnswerAtActor(AliveActor, GridAnswer))
		{
			return false;
		}
		OutVisibleToMask = 0;
		if (FRTSHostVisibilityReads::GetIsHiddenForNonFogReason(AliveActor))
		{
			return true;
		}
		const int32 OwnerSlot = GetOwnerSlotInGrid(TargetOwner);
		for (int32 Viewer = RTSPlayers::HumanPlayer; Viewer <= RTSPlayers::MaxPlayers; ++Viewer)
		{
			if (FRTSPlayers::IsPlayerInMask(Viewer, GridAnswer.HumanPlayersMask)
				&& GetIsVisibleToHumanInGrid(OwnerSlot, Viewer, GridAnswer.GridMask))
			{
				OutVisibleToMask |= FRTSPlayers::GetPlayerBit(Viewer);
			}
		}
		if (GetIsVisibleToAIPlayersInGrid(AliveActor, OwnerSlot, GridAnswer))
		{
			OutVisibleToMask |= static_cast<uint8>(RTSPlayers::AllPlayersMask & ~GridAnswer.HumanPlayersMask);
		}
		return true;
	}
}

bool RTSFunctionLibrary::RTSIsVisibleTarget(AActor* ActorToCheck, const int32 ViewerPlayer)
{
	if (!IsValid(ActorToCheck))
	{
		return false;
	}
	if (not ActorToCheck->IsUnitAlive() || RTSVehicleFooting::GetIsUnderGround(*ActorToCheck))
	{
		return false;
	}
	// Off in every game with one human player: one test of a flag, then the path below as it always was.
	if (UNLIKELY(FRTSHostVisibilityReads::GetIsEnabled()))
	{
		bool bIsVisibleInGrid = false;
		const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(ActorToCheck);
		if (RTSTargetVisibility::TryGetIsVisibleInGrid(*ActorToCheck, Owner, ViewerPlayer, bIsVisibleInGrid))
		{
			return bIsVisibleInGrid;
		}
	}
	// If player 1 is the viewer then this actor must not be hidden in fow (visible to player 1).
	if (FRTSPlayers::IsHumanPlayer(ViewerPlayer))
	{
		return not ActorToCheck->IsHidden();
	}
	// If an AI player is the viewer then who owns the actor decides what makes it visible.
	return RTSTargetVisibility::GetIsVisibleToAIPlayersLookUpOwner(*ActorToCheck);
}

bool RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(const AActor* AliveActor, const int32 TargetOwner,
                                                   const int32 ViewerPlayer)
{
	if (AliveActor == nullptr || RTSVehicleFooting::GetIsUnderGround(*AliveActor))
	{
		return false;
	}
	// Off in every game with one human player: one test of a flag, then the path below as it always was.
	if (UNLIKELY(FRTSHostVisibilityReads::GetIsEnabled()))
	{
		bool bIsVisibleInGrid = false;
		if (RTSTargetVisibility::TryGetIsVisibleInGrid(*AliveActor, TargetOwner, ViewerPlayer, bIsVisibleInGrid))
		{
			return bIsVisibleInGrid;
		}
	}
	if (FRTSPlayers::IsHumanPlayer(ViewerPlayer))
	{
		return not AliveActor->IsHidden();
	}
	return RTSTargetVisibility::GetIsVisibleToAIPlayers(*AliveActor, TargetOwner);
}

#include "FunctionLibary_Visibility.inl"

static bool GBEnableTraceDebug = false;

void RTSFunctionLibrary::DebugWeapons(const FString& Message, FColor Color, const bool bIsTrace)
{
	if constexpr (DeveloperSettings::Debugging::GWeapon_ArmorPen_Compile_DebugSymbols)
	{
		if (bIsTrace)
		{
			if (GBEnableTraceDebug)
			{
				RTSFunctionLibrary::PrintString(Message, Color);
			}
			return;
		}
		RTSFunctionLibrary::PrintString(Message, Color);
	}
}

USoundAttenuation* RTSFunctionLibrary::CreateSoundAttenuation(float Range)
{
	FSoundAttenuationSettings AttenuationSettings;
	AttenuationSettings.AttenuationShape = EAttenuationShape::Sphere;
	AttenuationSettings.AttenuationShapeExtents = FVector(Range);
	AttenuationSettings.FalloffDistance = Range * 0.5f;

	USoundAttenuation* SoundAttenuation = NewObject<USoundAttenuation>();
	SoundAttenuation->Attenuation = AttenuationSettings;

	return SoundAttenuation;
}

static bool GetIsDefaultNavAreaAtLocation(
	const ARecastNavMesh* const RecastNavMesh,
	const FNavLocation& NavLocation)
{
	if (RecastNavMesh == nullptr)
	{
		return false;
	}

	if (!NavLocation.HasNodeRef())
	{
		return false;
	}

	FNavMeshNodeFlags PolyFlags;
	if (!RecastNavMesh->GetPolyFlags(NavLocation.NodeRef, PolyFlags))
	{
		return false;
	}

	const UClass* const AreaClass = RecastNavMesh->GetAreaClass(PolyFlags.Area);
	if (AreaClass == nullptr)
	{
		return false;
	}

	return AreaClass->IsChildOf(UNavArea_Default::StaticClass());
}

FVector RTSFunctionLibrary::GetLocationProjected(const UObject* WorldContextObject, const FVector& OriginalLocation,
                                                 const bool bExtentInZ, bool& bOutWasSuccessful,
                                                 const float ProjectionScale)
{
	bOutWasSuccessful = false;
	if (not IsValid(WorldContextObject))
	{
		return OriginalLocation;
	}
	const FVector RTSExtent = DeveloperSettings::GamePlay::Navigation::RTSToNavProjectionExtent * ProjectionScale;
	const FVector Extent = bExtentInZ ? RTSExtent : RTSExtent * FVector(1.f, 1.f, 0.f);

	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(WorldContextObject->GetWorld());
	if (not NavSys)
	{
		return OriginalLocation;
	}
	const UClimbableRuinSubsystem* const Ruins = WorldContextObject->GetWorld()->GetSubsystem<UClimbableRuinSubsystem>();
	FVector PlaceOnFloor;
	if (IsValid(Ruins) && Ruins->TryGetPlaceOnFloor(OriginalLocation, nullptr, PlaceOnFloor))
	{
		bOutWasSuccessful = true;
		return PlaceOnFloor;
	}
	FNavLocation ProjectedLocation;

	if (NavSys->ProjectPointToNavigation(OriginalLocation, ProjectedLocation, Extent))
	{
		// Successfully projected onto navmesh
		bOutWasSuccessful = true;
		return ProjectedLocation.Location;
	}
	return OriginalLocation;
}

FVector RTSFunctionLibrary::GetLocationProjected_WithNavSystem(UNavigationSystemV1* ValidNavSys,
	const FVector& OriginalLocation, const bool bExtentInZ, bool& bOutWasSuccessful, const float ProjectionScale)
{
	if(not ValidNavSys)
	{
		return OriginalLocation;
	}
	FNavLocation ProjectedLocation;
	const FVector RTSExtent = DeveloperSettings::GamePlay::Navigation::RTSToNavProjectionExtent * ProjectionScale;
	const FVector Extent = bExtentInZ ? RTSExtent : RTSExtent * FVector(1.f, 1.f, 0.f);
	
	if (ValidNavSys->ProjectPointToNavigation(OriginalLocation, ProjectedLocation, Extent))
	{
		// Successfully projected onto navmesh
		bOutWasSuccessful = true;
		return ProjectedLocation.Location;
	}
	return OriginalLocation;
	
}
