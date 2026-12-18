// Copyright (C) Bas Blokzijl - All rights reserved.

void URTSNetSmokeSubsystem::RunClientGateChecks()
{
	using namespace RTSNetSmokePrivate;
	Check(M_MaxAIControllers == 0, TEXT("gate1_no_ai_controllers"),
	      FString::Printf(TEXT("max_ai_controllers=%d"), M_MaxAIControllers));
	Check(M_MaxUnitsWithController == 0, TEXT("gate1_no_unit_has_a_controller"),
	      FString::Printf(TEXT("max_units_with_controller=%d"), M_MaxUnitsWithController));
	Check(not bM_HasSeenNavigationSystem, TEXT("gate1_no_navigation_system"),
	      FString::Printf(TEXT("seen=%d"), bM_HasSeenNavigationSystem ? 1 : 0));
	LogNote(FString::Printf(TEXT("map_units_moved=%d of=%d further_than_cm=%.0f"), M_MapUnitsMoved,
	                        M_FirstLocationOfMapUnit.Num(), MovedDistanceCm));

	// Empty when the host's weapons fired nothing either: compare with shots= of the host's RESULT line.
	Check(M_Shots == 0, TEXT("gate2_no_weapon_fired_on_client"), FString::Printf(TEXT("shots=%d"), M_Shots));
	UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		Check(false, TEXT("gate2_target_request_answered_without_search"),
		      TEXT("no game unit manager on the client: the request could not be made"));
		return;
	}
	// A request that goes to the search thread is answered frames later; one that never starts a search is
	// answered inside the call.
	const TSharedRef<int32> AnsweredTargets = MakeShared<int32>(INDEX_NONE);
	{
		TGuardValue<bool> Probe(FRTSNetSmokeEventLines::bProbingTargetSearch, true);
		GameUnitManager->RequestClosestTargets(
			FVector::ZeroVector, ProbeSearchRadiusCm, ProbeTargetCount, RTSPlayers::HumanPlayer, ETargetPreference::None,
			[AnsweredTargets](const TArray<AActor*>& Targets)
			{
				*AnsweredTargets = Targets.Num();
			});
	}
	Check(*AnsweredTargets == 0, TEXT("gate2_target_request_answered_without_search"),
	      FString::Printf(TEXT("targets_in_answer=%d (-1 = not answered inside the call)"), *AnsweredTargets));
}
