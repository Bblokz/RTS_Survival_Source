// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDeveloper.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "NavMesh/RecastNavMesh.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyRoute.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionCameraTourSession.h"
#include "RTS_Survival/Missions/Velbert/Checkpoints/VelbertStartSubsystem.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertColumnPart.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertEnemyPart.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertUnits.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunsPart.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertSpotterPart.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertHudModel.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertCameraPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertCommandsPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPlayerPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/Missions/Velbert/Stages/VelbertStage.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "RTS_Survival/Missions/Velbert/Tests/VelbertPlateProbe.h"
#include "RTS_Survival/Missions/Velbert/Tests/VelbertTraining.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePreviewComponent.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

namespace VelbertDeveloperPrivate
{
	using FWords = TArray<FString>;

	/** Reads a layout point or a place in metres, such as 262,-190. */
	bool TryReadPlace(const AVelbertDirector& Director, const FString& Word, FVector& OutGround)
	{
		FString East;
		FString North;
		if (not Word.Split(TEXT(","), &North, &East))
		{
			return Director.TryGetGround(FName(*Word), OutGround);
		}
		constexpr double CmPerMetre = 100.0;
		constexpr double HighCm = 10000.0;
		const FVector Place(FCString::Atod(*North) * CmPerMetre, FCString::Atod(*East) * CmPerMetre, 0.0);
		const FVector Up(0.0, 0.0, HighCm);
		FHitResult Hit;
		const bool bIsHit = Director.GetWorld()->LineTraceSingleByChannel(Hit, Place + Up, Place - Up, COLLISION_TRACE_LANDSCAPE);
		OutGround = Hit.ImpactPoint;
		return bIsHit;
	}

	/** Finds an enum value by its name (Brewery, South ...). */
	template <typename TEnum>
	bool TryParse(const FWords& Words, const int32 Index, TEnum& OutValue)
	{
		if (not Words.IsValidIndex(Index))
		{
			return false;
		}
		const int64 Value = StaticEnum<TEnum>()->GetValueByNameString(Words[Index]);
		if (Value == INDEX_NONE)
		{
			return false;
		}
		OutValue = static_cast<TEnum>(Value);
		return true;
	}

	float GetNumber(const FWords& Words, const int32 Index, const float Fallback)
	{
		return Words.IsValidIndex(Index) ? FCString::Atof(*Words[Index]) : Fallback;
	}

	/** What the mills, lies and posts on the map really show, to compare with the state of the rules. */
	FString DescribeWorld(const AVelbertDirector& Director)
	{
		TArray<FString> Rows;
		for (TActorIterator<AActor> It(Director.GetWorld()); It; ++It)
		{
			if (not It->Implements<UVelbertStateful>() || It->Tags.IsEmpty())
			{
				continue;
			}
			Rows.Add(FString::Printf(TEXT("%s:%d"), *It->Tags[0].ToString(), IVelbertStateful::Execute_GetVelbertState(*It)));
		}
		Rows.Sort();
		return FString::Join(Rows, TEXT(","));
	}

	FString Go(AVelbertDirector& Director, const FWords& Words)
	{
		if (Words.IsValidIndex(1) && UVelbertStartSubsystem::Go(Director, FName(*Words[1])))
		{
			return TEXT("Loading ") + Words[1];
		}
		return TEXT("Unknown checkpoint; see Velbert List.");
	}

	FString List(AVelbertDirector& Director, const FWords&)
	{
		FString Text;
		if (IsValid(Director.GetCheckpoints()))
		{
			for (const FVelbertCheckpoint& Row : Director.GetCheckpoints()->Checkpoints)
			{
				Text += FString::Printf(TEXT("\n%-14s %s"), *Row.Name.ToString(), *Row.LookAt);
			}
		}
		return Text;
	}

	FString State(AVelbertDirector& Director, const FWords&)
	{
		return VelbertDeveloper::Describe(Director);
	}

	/** @return The lie or number of the command counted from 0, or INDEX_NONE. */
	int32 ReadIndex(const FWords& Words, const int32 Index, const int32 Count)
	{
		const int32 Number = FMath::RoundToInt32(GetNumber(Words, Index, 0.f)) - 1;
		return Number >= 0 && Number < Count ? Number : INDEX_NONE;
	}

	/** @return The lie named by the word, else the one of the running stage. */
	int32 ReadLie(const AVelbertDirector& Director, const FWords& Words, const int32 Index)
	{
		const int32 Named = ReadIndex(Words, Index, FVelbertState::LieCount);
		return Named != INDEX_NONE ? Named : Director.GetState().GetActiveLie();
	}

	bool GetSaysOn(const FWords& Words)
	{
		return not Words.Contains(TEXT("Off"));
	}

	FString Finish(AVelbertDirector& Director, const FWords&)
	{
		const EVelbertStageId Stage = Director.GetState().Stage;
		if (Stage == EVelbertStageId::DarkStart)
		{
			Director.GetPlayerPart()->DeployHeadquartersNow();
			Director.GetEnemyPart()->KillGarrison(TEXT("g_control"));
		}
		Director.EditRules().FinishStage();
		return TEXT("Finished ") + UEnum::GetValueAsString(Stage);
	}

	FString Fly(AVelbertDirector& Director, const FWords& Words)
	{
		const int32 Lines = Director.GetRules().GetNumbers().Flights.Lines.Num();
		const int32 Line = ReadIndex(Words, 1, Lines);
		Director.EditRules().FlyNow(Line == INDEX_NONE ? Director.GetState().Flight.Line : Line);
		return TEXT("The plane comes now");
	}

	FString Aim(AVelbertDirector& Director, const FWords& Words)
	{
		EVelbertPlace Place;
		if (not TryParse(Words, 1, Place) || Place == EVelbertPlace::None)
		{
			return TEXT("Needs a place: Workshop, Lie1, Lie2, Lie3, Basket1 ...");
		}
		Director.EditRules().AimNow(Place);
		return Director.GetState().Guns.Target == Place ? TEXT("The howitzers aim") : TEXT("Refused: the howitzers drive, are dead or do not reach it");
	}

	FString Blackout(AVelbertDirector& Director, const FWords& Words)
	{
		Director.GetCommands()->OrderBlackout(GetSaysOn(Words));
		return GetSaysOn(Words) ? TEXT("Blackout ordered") : TEXT("Light ordered");
	}

	FString Lie(AVelbertDirector& Director, const FWords& Words)
	{
		const bool bIsDone = Director.GetCommands()->SwitchLie(ReadLie(Director, Words, 1), GetSaysOn(Words));
		return bIsDone ? TEXT("Switched") : TEXT("The switch does not work now");
	}

	FString Dummy(AVelbertDirector& Director, const FWords& Words)
	{
		const int32 Which = ReadIndex(Words, 2, FVelbertLieState::DummyCount);
		if (Words.Contains(TEXT("Burn")))
		{
			Director.EditRules().NoteDummyBurnt(ReadLie(Director, Words, 1), Which);
			return TEXT("Dummy burnt");
		}
		const bool bIsDone = Director.GetCommands()->RaiseDummy(ReadLie(Director, Words, 1), Which);
		return bIsDone ? TEXT("Dummy raised and paid") : TEXT("Not possible: money, plot or stage");
	}

	FString Basket(AVelbertDirector& Director, const FWords& Words)
	{
		const bool bIsDone = Director.GetCommands()->SwitchBasket(Director.GetState().GetActiveLie(), GetSaysOn(Words));
		return bIsDone ? TEXT("Basket switched") : TEXT("No basket here");
	}

	FString Bridge(AVelbertDirector& Director, const FWords& Words)
	{
		if (Words.Contains(TEXT("Pay")))
		{
			return Director.GetCommands()->MendBridge() ? TEXT("Bridge paid and mended")
				: UEnum::GetValueAsString(Director.GetCommands()->AskMendBridge());
		}
		Director.EditRules().NoteBridgeMended();
		return TEXT("Bridge mended for nothing");
	}

	FString Site(AVelbertDirector& Director, const FWords& Words)
	{
		EVelbertSite Which;
		if (not TryParse(Words, 1, Which))
		{
			return TEXT("Needs a site: ControlBunker, ObservationPost or BombGraveyard.");
		}
		Director.EditRules().NoteSiteDone(Which);
		return TEXT("Site done");
	}

	FString Conviction(AVelbertDirector& Director, const FWords& Words)
	{
		constexpr float Whole = 100.f;
		Director.EditRules().SetConviction(Director.GetState().GetActiveLie(), GetNumber(Words, 1, Whole));
		return TEXT("Conviction set");
	}

	FString Attack(AVelbertDirector& Director, const FWords& Words)
	{
		if (Words.Contains(TEXT("Clear")))
		{
			return FString::Printf(TEXT("%d attackers removed"), Director.GetEnemyPart()->KillAttacks());
		}
		Director.EditRules().SendAttackNow();
		return TEXT("Attack sent");
	}

	FString Truck(AVelbertDirector& Director, const FWords& Words)
	{
		if (Words.Contains(TEXT("Kill")))
		{
			return Director.GetGuns()->KillTruckNow() ? TEXT("Truck destroyed") : TEXT("No truck on the road");
		}
		Director.EditRules().SendTruckNow();
		return TEXT("Ammunition truck sent");
	}

	FString Guns(AVelbertDirector& Director, const FWords& Words)
	{
		if (Words.Contains(TEXT("Kill")))
		{
			Director.GetGuns()->KillGunsNow();
		}
		return Director.GetGuns()->Describe();
	}

	/** @return Material of the camouflage net or other thing that stops a shot on its way to the howitzer; empty = it hits. */
	FString FindShotStop(const UWorld& World, const FVector& From, const AActor& Gun, const bool bIsComplex)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(VelbertNets), bIsComplex);
		Params.bReturnFaceIndex = true;
		FHitResult Hit;
		const bool bIsHit = World.LineTraceSingleByChannel(Hit, From, Gun.GetActorLocation() + FVector::UpVector * 150.0,
		                                                   COLLISION_TRACE_HUMAN_WEAPONS, Params);
		const UPrimitiveComponent* const Part = Hit.GetComponent();
		if (not bIsHit || Hit.GetActor() == &Gun || not IsValid(Part))
		{
			return FString();
		}
		int32 Section = 0;
		const UMaterialInterface* const Material = Part->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, Section);
		return FString::Printf(TEXT("%s/%s"), *Part->GetName(), *GetNameSafe(Material));
	}

	/** Shots from above on every howitzer, from eight sides: a net must stop none; a bank may. */
	FString Nets(AVelbertDirector& Director, const FWords&)
	{
		constexpr int32 Sides = 8;
		constexpr double FromCm = 3500.0;
		constexpr double AboveCm = 2200.0;
		int32 Shots = 0;
		int32 InNets = 0;
		TMap<FString, int32> Stops;
		for (const AActor* const Gun : Director.GetGuns()->FindShooters())
		{
			for (int32 Side = 0; Side < Sides * 2; ++Side)
			{
				const FVector Aside = FRotator(0.0, 360.0 / Sides * (Side / 2), 0.0).Vector() * FromCm;
				const FString Stop = FindShotStop(*Director.GetWorld(), Gun->GetActorLocation() + Aside + FVector::UpVector * AboveCm,
				                                  *Gun, Side % 2 == 1);
				++Shots;
				Stops.FindOrAdd(Stop.IsEmpty() ? TEXT("hit") : Stop) += 1;
				InNets += Stop.Contains(TEXT("Net")) ? 1 : 0;
			}
		}
		FString Text = FString::Printf(TEXT("%d of %d shots stopped by a net"), InNets, Shots);
		for (const TPair<FString, int32>& Row : Stops)
		{
			Text += FString::Printf(TEXT(" | %s x%d"), *Row.Key, Row.Value);
		}
		return Text;
	}

	FString Plane(AVelbertDirector& Director, const FWords&)
	{
		return Director.GetSpotter()->Describe();
	}

	/** What a right click on the first vehicle of the column does with the army selected. */
	FString OrderAttackOnColumn(AVelbertDirector& Director)
	{
		AActor* const Target = Director.GetColumn()->FindFirstVehicle();
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
		if (not IsValid(Target) || not IsValid(Manager))
		{
			return TEXT("The column is not on the map");
		}
		constexpr bool bSetUnitToIdle = true;
		int32 Count = 0;
		for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UVelbertSitesPart::HumanPlayer))
		{
			ICommands* const Commands = Cast<ICommands>(Unit);
			const bool bIsSent = Commands && Commands->AttackActor(Target, bSetUnitToIdle) == ECommandQueueError::NoError;
			Count += bIsSent ? 1 : 0;
		}
		return FString::Printf(TEXT("%d units attack %s"), Count, *Target->GetName());
	}

	/** The vehicle a player would aim at: the one with the shortest way to any of the player's units. */
	FVector FindNearestPlace(const TArray<FVector>& Places, const TArray<AActor*>& Units)
	{
		FVector Best = Places.Last();
		double Least = TNumericLimits<double>::Max();
		for (const AActor* const Unit : Units)
		{
			for (const FVector& Place : Places)
			{
				const double Way = FVector::Dist2D(Unit->GetActorLocation(), Place);
				Best = Way < Least ? Place : Best;
				Least = FMath::Min(Least, Way);
			}
		}
		return Best;
	}

	/** Every unit fires at the ground where the nearest vehicle of the column stands, as with the attack-ground button. */
	FString AttackGroundOfColumn(AVelbertDirector& Director)
	{
		const TArray<FVector> Places = Director.GetColumn()->GetVehiclePlaces();
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
		if (Places.IsEmpty() || not IsValid(Manager))
		{
			return TEXT("The column is not on the map");
		}
		const TArray<AActor*> Units(SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UVelbertSitesPart::HumanPlayer));
		const FVector Goal = FindNearestPlace(Places, Units);
		constexpr bool bSetUnitToIdle = true;
		int32 Count = 0;
		for (AActor* const Unit : Units)
		{
			ICommands* const Commands = Cast<ICommands>(Unit);
			const bool bIsSent = Commands && Commands->AttackGround(Goal, bSetUnitToIdle) == ECommandQueueError::NoError;
			Count += bIsSent ? 1 : 0;
		}
		return FString::Printf(TEXT("%d units fire at the ground at %s"), Count, *Goal.ToCompactString());
	}

	FString DescribeAbilities(const UGlobalAbilitiesManager& Abilities)
	{
		FString Text;
		const UEnum* const Names = StaticEnum<EGlobalAbility>();
		for (int32 Index = 0; Index < Names->NumEnums(); ++Index)
		{
			const EGlobalAbility Kind = static_cast<EGlobalAbility>(Names->GetValueByIndex(Index));
			Text += Abilities.FindLoadedAbilityByType(Kind) ? TEXT(" ") + Names->GetNameStringByIndex(Index) : FString();
		}
		return TEXT("Loaded:") + Text;
	}

	/** @return The ability of the player's kit, or a free copy when the kit has none: a test has no commander. */
	UGlobalAbility* GetOrGrantAbility(UGlobalAbilitiesManager& Abilities, const EGlobalAbility Kind)
	{
		UGlobalAbility* const Loaded = Abilities.FindLoadedAbilityByType(Kind);
		if (IsValid(Loaded))
		{
			return Loaded;
		}
		FMissionGrantedGlobalAbility Grant;
		Grant.Ability = Kind;
		return Abilities.GrantMissionGlobalAbility(Grant);
	}

	/** What the second click of the player on an ability does: it is paid, announced and carried out. */
	FString Strike(AVelbertDirector& Director, const FWords& Words)
	{
		const ACPPController* const Player = FRTS_Statics::GetRTSController(&Director);
		UGlobalAbilitiesManager* const Abilities = IsValid(Player) ? Player->GetGlobalAbilitiesManager() : nullptr;
		if (not IsValid(Abilities))
		{
			return TEXT("No abilities");
		}
		constexpr int32 KindWord = 2;
		FVector Place = FVector::ZeroVector;
		const int64 Kind = Words.IsValidIndex(KindWord) ? StaticEnum<EGlobalAbility>()->GetValueByNameString(Words[KindWord]) : INDEX_NONE;
		UGlobalAbility* const Ability = Kind == INDEX_NONE ? nullptr : GetOrGrantAbility(*Abilities, static_cast<EGlobalAbility>(Kind));
		const TArray<FVector> Column = Director.GetColumn()->GetVehiclePlaces();
		const bool bIsColumn = Words.Contains(TEXT("column")) && not Column.IsEmpty();
		if (not IsValid(Ability) || (not bIsColumn && not TryReadPlace(Director, Words[1], Place)))
		{
			return DescribeAbilities(*Abilities);
		}
		Ability->OnClickedAbilityLocation(bIsColumn ? Column.Last() : Place);
		return TEXT("strike at ") + (bIsColumn ? Column.Last() : Place).ToCompactString();
	}

	FString Column(AVelbertDirector& Director, const FWords& Words)
	{
		if (Words.Contains(TEXT("Ground")))
		{
			return AttackGroundOfColumn(Director);
		}
		if (Words.Contains(TEXT("Order")))
		{
			return OrderAttackOnColumn(Director);
		}
		if (Words.Contains(TEXT("Attack")))
		{
			Director.GetColumn()->AttackNow();
		}
		if (Words.Contains(TEXT("Exit")))
		{
			Director.GetColumn()->JumpToExit();
		}
		if (Words.Contains(TEXT("Clue")))
		{
			Director.EditRules().AddClueNow();
		}
		return Director.GetColumn()->Describe();
	}

	FString Repair(AVelbertDirector& Director, const FWords& Words)
	{
		const FVelbertRules& Rules = Director.GetRules();
		if (Words.IsValidIndex(1))
		{
			Director.EditRules().AddRepair(GetNumber(Words, 1, 0.f));
		}
		return FString::Printf(TEXT("tanks=%d next=%.0f%% rate=%.1f over=%d"), Rules.GetState().Repair.TanksDone, 100.f * Rules.GetRepairShare(),
		                       Rules.GetRepairRate(), Rules.GetIsRepairOver());
	}

	FString Hold(AVelbertDirector& Director, const FWords& Words)
	{
		constexpr float DefaultSeconds = 20.f;
		Director.EditRules().SetHoldLeft(GetNumber(Words, 1, DefaultSeconds));
		return TEXT("Time to hold set");
	}

	FString Production(AVelbertDirector& Director, const FWords&)
	{
		return FString::Printf(TEXT("dark=%d held_queues=%d"), Director.GetState().bIsDark, Director.GetCommands()->CountHeldQueues());
	}

	FString Press(AVelbertDirector& Director, const FWords& Words)
	{
		EVelbertPlateButton Button;
		return Words.IsValidIndex(1) && VelbertPlateProbe::TryParse(Words[1], Button)
			? VelbertPlateProbe::Press(Director, Button) : FString(TEXT("Needs blackout, lie, dummy, basket or bridge"));
	}

	FString Click(AVelbertDirector& Director, const FWords& Words)
	{
		EVelbertPlateButton Button;
		return Words.IsValidIndex(1) && VelbertPlateProbe::TryParse(Words[1], Button)
			? VelbertPlateProbe::Click(Director, Button) : FString(TEXT("Needs blackout, lie, dummy, basket or bridge"));
	}

	TArray<FEnemyPlacementUnit> GetAllUnits(const AVelbertDirector& Director)
	{
		const UVelbertForces& Forces = Director.GetForces();
		TArray<FEnemyPlacementUnit> Units;
		for (const FVelbertUnits* const Row : {&Forces.Division, &Forces.DivisionReserve, &Forces.Howitzers, &Forces.HowitzerEscort,
		                                       &Forces.AmmoTruck, &Forces.Column})
		{
			Units.Append(Row->Units);
		}
		for (const FVelbertGarrison& Row : Forces.Garrisons)
		{
			Units.Append(Row.Units);
		}
		for (const TArray<FVelbertUnits>* const Rows : {&Forces.Attacks, &Forces.SmallAttacks})
		{
			for (const FVelbertUnits& Row : *Rows)
			{
				Units.Append(Row.Units);
			}
		}
		if (IsValid(Director.GetCheckpoints()))
		{
			for (const FVelbertCheckpoint& Row : Director.GetCheckpoints()->Checkpoints)
			{
				Units.Append(Row.Force);
			}
		}
		return Units;
	}

	FString Speed(AVelbertDirector& Director, const FWords& Words)
	{
		Director.SetTimeLapse(GetNumber(Words, 1, 1.f));
		return FString::Printf(TEXT("Mission clock x%.0f"), Director.GetTimeLapse());
	}

	FString Skip(AVelbertDirector& Director, const FWords& Words)
	{
		constexpr float DefaultSeconds = 60.f;
		constexpr float MostSeconds = 3600.f;
		const float Seconds = FMath::Clamp(GetNumber(Words, 1, DefaultSeconds), 0.f, MostSeconds);
		Director.SkipSeconds(Seconds);
		return FString::Printf(TEXT("%.0f s passed"), Seconds);
	}

	/** Damage from nobody, so the mission has to notice the wreck by itself. */
	FString Shell(AVelbertDirector& Director, const FWords& Words)
	{
		AActor* const Target = Words.IsValidIndex(1) ? Director.FindTagged(FName(*Words[1])) : nullptr;
		if (not IsValid(Target))
		{
			return TEXT("Needs a tag: VEL_Mill_1, VEL_Dummy_1_1 ...");
		}
		constexpr float MoreThanAnyHealth = 1.0e6f;
		const float Dealt = Target->TakeDamage(MoreThanAnyHealth, FDamageEvent(), nullptr, nullptr);
		return FString::Printf(TEXT("%.0f damage"), Dealt);
	}

	FString Garrison(AVelbertDirector& Director, const FWords& Words)
	{
		if (not Words.IsValidIndex(1))
		{
			return TEXT("Needs a garrison: g_control, g_guns, g_south, g_north or g_post");
		}
		Director.GetEnemyPart()->KillGarrison(FName(*Words[1]));
		return TEXT("Garrison removed");
	}

	FString Map(AVelbertDirector& Director, const FWords&)
	{
		return VelbertPlateProbe::ToggleMap(Director);
	}

	FString Plate(AVelbertDirector& Director, const FWords&)
	{
		return VelbertPlateProbe::Describe(Director);
	}


	/** @brief Like a click on the ground with only this squad selected: every soldier gets a place and searches his own way. */
	bool TryIssuePlanned(const AVelbertDirector& Director, AActor& Unit, const FVector& Goal)
	{
		ASquadController* const Squad = Cast<ASquadController>(&Unit);
		const ACPPController* const Player = FRTS_Statics::GetRTSController(&Director);
		USquadMovePreviewComponent* const Preview = IsValid(Player) ? Player->FindComponentByClass<USquadMovePreviewComponent>() : nullptr;
		if (not IsValid(Squad) || not IsValid(Preview))
		{
			return false;
		}
		const TArray<ASquadController*> Selected = {Squad};
		constexpr bool bFacingChosen = false;
		constexpr bool bQueue = false;
		constexpr bool bAttackMove = true;
		uint32 Issued = 0;
		return Preview->TryIssuePlannedMove(Selected, Goal, bFacingChosen, FRotator::ZeroRotator, bQueue, Issued, bAttackMove) && Issued > 0;
	}

	FString March(AVelbertDirector& Director, const FWords& Words)
	{
		FVector Goal;
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
		if (not Words.IsValidIndex(1) || not IsValid(Manager) || not TryReadPlace(Director, Words[1], Goal))
		{
			return TEXT("Needs a layout point: control, lie_1, guns_1 ...");
		}
		constexpr double ProjectCm = 3000.0;
		const AActor* const Base = Director.GetPlayerPart()->GetHeadquartersActor();
		const bool bLeavesGuard = Words.Contains(TEXT("Guard")) && IsValid(Base);
		const bool bIsHalf = Words.Contains(TEXT("Half"));
		const bool bIsPlanned = Words.Contains(TEXT("Plan"));
		bool bIsTurn = false;
		int32 Count = 0;
		for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UVelbertSitesPart::HumanPlayer))
		{
			const FVector Place = Unit->GetActorLocation();
			const bool bIsGuard = bLeavesGuard && FVector::Dist2D(Place, Base->GetActorLocation()) < FVector::Dist2D(Place, Goal);
			if (bIsGuard)
			{
				continue;
			}
			bIsTurn = not bIsTurn;
			if (bIsHalf && not bIsTurn)
			{
				continue;
			}
			const bool bIsSent = bIsPlanned ? TryIssuePlanned(Director, *Unit, Goal)
				: SkirmishUnitOrders::IssueAttackMove(*Unit, Goal, ProjectCm) == ESkirmishOrderResult::Issued;
			Count += bIsSent ? 1 : 0;
		}
		return FString::Printf(TEXT("%d units march"), Count);
	}

	/** What the player does first: the headquarters truck becomes a building at the place of the layout. */
	FString Deploy(AVelbertDirector& Director, const FWords&)
	{
		ANomadicVehicle* const Truck = Cast<ANomadicVehicle>(Director.GetPlayerPart()->GetHeadquartersActor());
		FVector Place;
		if (not IsValid(Truck) || not Director.TryGetGround(TEXT("hq"), Place))
		{
			return TEXT("No headquarters");
		}
		constexpr bool bSetUnitToIdle = true;
		const ECommandQueueError Error = Truck->CreateBuildingAtLocation(Place, FRotator::ZeroRotator, bSetUnitToIdle);
		return Error == ECommandQueueError::NoError ? TEXT("The headquarters deploys") : TEXT("The order was refused");
	}

	/** What a click on the bunker with a squad does. */
	FString Capture(AVelbertDirector& Director, const FWords& Words)
	{
		const bool bIsPost = Words.Contains(TEXT("post"));
		AActor* const Target = Director.GetSites()->FindTagged(bIsPost ? TEXT("VEL_ObservationPost") : TEXT("VEL_ControlBunker"));
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
		if (not IsValid(Target) || not IsValid(Manager))
		{
			return TEXT("Not on this map");
		}
		constexpr bool bSetUnitToIdle = true;
		int32 Squads = 0;
		for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UVelbertSitesPart::HumanPlayer))
		{
			ASquadController* const Squad = Cast<ASquadController>(Unit);
			const bool bIsSent = IsValid(Squad) && Squad->CaptureActor(Target, bSetUnitToIdle) == ECommandQueueError::NoError;
			Squads += bIsSent ? 1 : 0;
		}
		return FString::Printf(TEXT("%d squads go to take %s (%s)"), Squads, *Target->GetName(), *Target->GetClass()->GetName());
	}

	FString Reinforce(AVelbertDirector& Director, const FWords& Words)
	{
		const FVelbertCheckpoint* const Row = Words.IsValidIndex(2) && IsValid(Director.GetCheckpoints())
			? Director.GetCheckpoints()->Find(FName(*Words[1])) : nullptr;
		if (Row == nullptr)
		{
			return TEXT("Needs a checkpoint and a layout point: Reinforce Lie2Attack lie_2");
		}
		TArray<FEnemyPlacementUnit> Force = Row->Force;
		Force.SetNum(FMath::Clamp(FMath::RoundToInt32(GetNumber(Words, 3, static_cast<float>(Force.Num()))), 1, FMath::Max(1, Force.Num())));
		Director.GetPlayerPart()->SpawnForce(Force, FName(*Words[2]));
		return FString::Printf(TEXT("%d units on their way"), Force.Num());
	}

	FString Look(AVelbertDirector& Director, const FWords& Words)
	{
		const ACPPController* const Controller = Cast<ACPPController>(Director.GetWorld()->GetFirstPlayerController());
		FVector Goal;
		if (not Words.IsValidIndex(1) || not IsValid(Controller) || not TryReadPlace(Director, Words[1], Goal))
		{
			return TEXT("Needs a layout point: hq, workshop, control, lie_1, guns_1 ...");
		}
		Controller->FocusCameraOnLocation(Goal);
		return TEXT("Camera moved");
	}

	FString Camera(AVelbertDirector& Director, const FWords&)
	{
		return Director.GetCameraPart()->Describe();
	}

	/** Moves the camera with the player's own scrolling until it stops by itself. */
	FString Scroll(AVelbertDirector& Director, const FWords& Words)
	{
		const APlayerController* const Player = Director.GetWorld()->GetFirstPlayerController();
		UPlayerCameraController* const Controls = Player ? Player->FindComponentByClass<UPlayerCameraController>() : nullptr;
		const bool bIsNorth = Words.IsValidIndex(1) && Words[1] == TEXT("north");
		const bool bIsSouth = Words.IsValidIndex(1) && Words[1] == TEXT("south");
		if (not IsValid(Controls) || (not bIsNorth && not bIsSouth))
		{
			return TEXT("Needs north or south");
		}
		constexpr int32 MostMoves = 100000;
		FVector Before = FVector::ZeroVector;
		FVector Now = FVector::ZeroVector;
		FRotator Look;
		(void)Controls->GetCameraPawnPose(Now, Look);
		for (int32 Move = 0; Move < MostMoves && not Now.Equals(Before); ++Move)
		{
			Before = Now;
			Controls->ForwardRightMovement(true, bIsNorth ? 1.f : -1.f, false, 0.f);
			(void)Controls->GetCameraPawnPose(Now, Look);
		}
		return Director.GetCameraPart()->Describe();
	}

	/** What holding Space does; Cut is harder, because it takes the film away at once. */
	FString HoldSpace(AVelbertDirector& Director, const FWords&)
	{
		int32 Skipped = 0;
		for (TObjectIterator<UMissionCameraTourSession> It; It; ++It)
		{
			UFunction* const Done = It->FindFunction(TEXT("HandleSkipHoldCompleted"));
			if (Done && not It->IsTemplate() && It->GetWorld() == Director.GetWorld())
			{
				It->ProcessEvent(Done, nullptr);
				++Skipped;
			}
		}
		return FString::Printf(TEXT("films=%d"), Skipped);
	}

	/** Deadly damage from nobody to your drop-offs, the headquarters among them, and to every combat unit you have. */
	FString Raze(AVelbertDirector& Director, const FWords&)
	{
		constexpr float MoreThanAnyHealth = 1.0e6f;
		TArray<AActor*> Targets;
		for (TObjectIterator<UResourceDropOff> It; It; ++It)
		{
			if (It->GetWorld() == Director.GetWorld() && IsValid(It->GetOwner()))
			{
				Targets.AddUnique(It->GetOwner());
			}
		}
		const int32 DropOffs = Targets.Num();
		if (const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director))
		{
			Targets.Append(SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UVelbertSitesPart::HumanPlayer));
		}
		for (AActor* const Target : Targets)
		{
			(void)Target->TakeDamage(MoreThanAnyHealth, FDamageEvent(), nullptr, nullptr);
		}
		return FString::Printf(TEXT("%d drop-offs and %d units shot"), DropOffs, Targets.Num() - DropOffs);
	}

	FString Film(AVelbertDirector& Director, const FWords& Words)
	{
		if (not Words.IsValidIndex(1) || Director.FindFilm(FName(*Words[1])) == nullptr)
		{
			return TEXT("Needs a film of DA_Velbert_Films: Opening, LieFalls1, VictoryHeld ...");
		}
		for (TObjectIterator<UVelbertStage> It; It; ++It)
		{
			if (not It->IsTemplate() && It->GetDirector() == &Director && It->PlayFilm(FName(*Words[1])))
			{
				return TEXT("Film runs");
			}
		}
		return TEXT("Film refused");
	}

	FString Slomo(AVelbertDirector& Director, const FWords& Words)
	{
		Director.GetWorldSettings()->SetTimeDilation(FMath::Clamp(GetNumber(Words, 1, 1.f), 0.1f, 20.f));
		return TEXT("Game speed set");
	}

	FString Cut(AVelbertDirector& Director, const FWords&)
	{
		const bool bIsPlaying = Director.GetIsFilmPlaying();
		Director.CutFilm();
		return bIsPlaying ? TEXT("Film ended") : TEXT("No film runs");
	}

	FString Units(AVelbertDirector& Director, const FWords&)
	{
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
		if (not IsValid(Manager))
		{
			return FString();
		}
		FString Text;
		constexpr int32 Players[] = {1, 2};
		for (const int32 Player : Players)
		{
			const TArray<AActor*> Army = SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, Player);
			Text += FString::Printf(TEXT("player%d=%d "), Player, Army.Num());
		}
		const AActor* const Headquarters = Director.GetPlayerPart()->GetHeadquartersActor();
		Text += FString::Printf(TEXT("headquarters=%s"), IsValid(Headquarters)
			? *Headquarters->GetActorLocation().ToCompactString() : TEXT("none"));
		return Text;
	}

	/** Marks every unit of the map as seen by its enemy, what the fog of war does when it runs. */
	void ShowAll(UWorld& World)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (not It->FindComponentByClass<UFowComp>())
			{
				continue;
			}
			It->Tags.AddUnique(DeveloperSettings::GamePlay::FoW::TagUnitInEnemyVision);
			It->Tags.Remove(DeveloperSettings::GamePlay::FoW::TagUnitHiddenByFog);
			if (It->IsHidden())
			{
				It->SetActorHiddenInGame(false);
			}
		}
	}

	FString Reveal(AVelbertDirector& Director, const FWords&)
	{
		constexpr float EverySeconds = 1.f;
		constexpr bool bIsRepeated = true;
		UWorld* const World = Director.GetWorld();
		ShowAll(*World);
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(World, [World]()
		{
			ShowAll(*World);
		}), EverySeconds, bIsRepeated);
		return TEXT("Everybody sees everybody until the map loads again");
	}

	bool TryReadUnit(const FString& Name, FEnemyPlacementUnit& OutUnit)
	{
		const int64 Vehicle = StaticEnum<ETankSubtype>()->GetValueByNameString(Name);
		const int64 Squad = StaticEnum<ESquadSubtype>()->GetValueByNameString(Name);
		if (Vehicle == INDEX_NONE && Squad == INDEX_NONE)
		{
			return false;
		}
		OutUnit = Vehicle != INDEX_NONE ? FEnemyPlacementUnit::MakeVehicle(static_cast<ETankSubtype>(Vehicle))
			: FEnemyPlacementUnit::MakeSquad(static_cast<ESquadSubtype>(Squad));
		return true;
	}

	FString Spawn(AVelbertDirector& Director, const FWords& Words)
	{
		FVector Ground;
		if (not Words.IsValidIndex(2) || not TryReadPlace(Director, Words[1], Ground))
		{
			return TEXT("Needs a layout point and units: Spawn hq Tank_PzIII_M*2 Squad_Ger_LMGSquad");
		}
		TArray<FEnemyPlacementUnit> Units;
		for (int32 Index = 2; Index < Words.Num(); ++Index)
		{
			FString Name = Words[Index];
			FString Number;
			(void)Words[Index].Split(TEXT("*"), &Name, &Number);
			FEnemyPlacementUnit Unit;
			if (not TryReadUnit(Name, Unit))
			{
				return TEXT("No such unit: ") + Name;
			}
			constexpr int32 MostOfOne = 20;
			for (int32 Count = 0; Count < FMath::Clamp(FCString::Atoi(*Number), 1, MostOfOne); ++Count)
			{
				Units.Add(Unit);
			}
		}
		Director.GetPlayerPart()->SpawnForceAt(Units, Ground);
		return FString::Printf(TEXT("%d units on their way"), Units.Num());
	}

	/** Takes the army of a checkpoint away, so that Spawn can give another. */
	FString Disband(AVelbertDirector& Director, const FWords&)
	{
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
		int32 Count = 0;
		if (not IsValid(Manager))
		{
			return TEXT("No units");
		}
		for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UVelbertSitesPart::HumanPlayer))
		{
			(void)Unit->Destroy();
			++Count;
		}
		return FString::Printf(TEXT("%d units taken away"), Count);
	}

	/** Tells what the player has, and with Empty takes it away, so that a full store does not end the counting. */
	FString Bank(AVelbertDirector& Director, const FWords& Words)
	{
		UPlayerResourceManager* const Resources = FRTS_Statics::GetPlayerResourceManager(&Director);
		if (not IsValid(Resources))
		{
			return TEXT("No resources");
		}
		TMap<ERTSResourceType, int32> Stock;
		for (const ERTSResourceType Type : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
		                                    ERTSResourceType::Resource_VehicleParts})
		{
			Stock.Add(Type, Resources->GetResourceAmount(Type));
		}
		if (Words.Contains(TEXT("Empty")))
		{
			(void)Resources->PayForCosts(Stock);
		}
		if (Words.Contains(TEXT("Fill")))
		{
			// As much as the stores hold; for tests of the training only.
			constexpr int32 Plenty = 1500;
			for (const TPair<ERTSResourceType, int32>& Row : Stock)
			{
				(void)Resources->AddResource(Row.Key, Plenty);
			}
		}
		return FString::Printf(TEXT("radixite=%d metal=%d parts=%d"), Stock[ERTSResourceType::Resource_Radixite],
		                       Stock[ERTSResourceType::Resource_Metal], Stock[ERTSResourceType::Resource_VehicleParts]);
	}

	struct FBodyCount
	{
		int32 Living = 0;
		// Mean of those who live.
		float HealthPercent = 0.f;
	};

	/** @return One body for a vehicle, the living soldiers for a squad. */
	FBodyCount CountBodies(AActor& Unit)
	{
		constexpr float Percent = 100.f;
		ASquadController* const Squad = Cast<ASquadController>(&Unit);
		if (not Squad)
		{
			return {1, VelbertUnits::GetHealthShare(Unit) * Percent};
		}
		FBodyCount Bodies;
		for (const ASquadUnit* const Soldier : Squad->GetSquadUnitsChecked())
		{
			if (IsValid(Soldier))
			{
				++Bodies.Living;
				Bodies.HealthPercent += VelbertUnits::GetHealthShare(*Soldier) * Percent;
			}
		}
		Bodies.HealthPercent /= static_cast<float>(FMath::Max(1, Bodies.Living));
		return Bodies;
	}

	FString Army(AVelbertDirector& Director, const FWords&)
	{
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
		FString Text;
		if (not IsValid(Manager))
		{
			return Text;
		}
		for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UVelbertSitesPart::HumanPlayer))
		{
			const FBodyCount Bodies = CountBodies(*Unit);
			Text += FString::Printf(TEXT("%s at %s men=%d health=%.0f%% | "), *Unit->GetName(),
			                        *SkirmishUnitOrders::GetUnitLocation(*Unit).ToCompactString(), Bodies.Living, Bodies.HealthPercent);
		}
		return Text;
	}

	/** @return Why a vehicle column cannot drive this leg, or nothing. */
	FString FindFault(const UWorld* const World, const FVector& From, const FVector& To)
	{
		FVector Start, Goal;
		if (not UConvoyRouteLibrary::ProjectToVehicleNavmesh(World, From, Start))
		{
			return TEXT("start is off the vehicle navmesh");
		}
		if (not UConvoyRouteLibrary::ProjectToVehicleNavmesh(World, To, Goal))
		{
			return TEXT("end is off the vehicle navmesh");
		}
		TArray<FVector> Points;
		const bool bIsReached = UConvoyRouteLibrary::FindChainedVehiclePath(World, Start, Goal, Points);
		return bIsReached ? FString() : FString::Printf(TEXT("closed, the search ends at %s after %d points"),
			Points.IsEmpty() ? TEXT("its start") : *Points.Last().ToCompactString(), Points.Num());
	}

	struct FWayAnswer
	{
		// -1 when it cannot get there.
		int32 Metres = -1;
		// How near the way comes to the third point.
		int32 NearestMetres = -1;
	};

	FWayAnswer MeasureWay(UWorld& World, const FName TankClass, const FVector& From, const FVector& To, const FVector& Beside)
	{
		constexpr double ExtentCm = 800.0;
		constexpr double CmPerMetre = 100.0;
		UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		const ANavigationData* const Ground = IsValid(Navigation) ? Navigation->GetNavDataForAgentName(TankClass) : nullptr;
		FNavLocation Start, Goal;
		if (not IsValid(Ground) || not Navigation->ProjectPointToNavigation(From, Start, FVector(ExtentCm), Ground)
			|| not Navigation->ProjectPointToNavigation(To, Goal, FVector(ExtentCm), Ground))
		{
			return FWayAnswer();
		}
		FPathFindingQuery Query(&World, *Ground, Start.Location, Goal.Location);
		Query.SetAllowPartialPaths(false);
		const FPathFindingResult Result = Navigation->FindPathSync(Query);
		if (not Result.IsSuccessful() || not Result.Path.IsValid())
		{
			return FWayAnswer();
		}
		float Nearest = TNumericLimits<float>::Max();
		const TArray<FNavPathPoint>& Points = Result.Path->GetPathPoints();
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Nearest = FMath::Min(Nearest, FMath::PointDistToSegment(Beside, Points[Index - 1].Location, Points[Index].Location));
		}
		return {FMath::RoundToInt32(Result.Path->GetLength() / CmPerMetre), FMath::RoundToInt32(Nearest / CmPerMetre)};
	}

	/** For ground that opens or closes for some tanks only, such as the broken bridge. */
	FString Way(AVelbertDirector& Director, const FWords& Words)
	{
		FVector From, To;
		if (not Words.IsValidIndex(2) || not TryReadPlace(Director, Words[1], From) || not TryReadPlace(Director, Words[2], To))
		{
			return TEXT("Needs two layout points: Way bridge_side_a bridge_side_b");
		}
		UWorld& World = *Director.GetWorld();
		FVector Beside = From;
		(void)(Words.IsValidIndex(3) && TryReadPlace(Director, Words[3], Beside));
		const FWayAnswer Light = MeasureWay(World, TEXT("LightTank"), From, To, Beside);
		const FWayAnswer Medium = MeasureWay(World, TEXT("MediumTank"), From, To, Beside);
		const FWayAnswer Heavy = MeasureWay(World, TEXT("HeavyTank"), From, To, Beside);
		return FString::Printf(TEXT("light=%d medium=%d heavy=%d metres, straight=%.0f nearest=%d/%d/%d"), Light.Metres, Medium.Metres,
		                       Heavy.Metres, FVector::Dist2D(From, To) / 100.0, Light.NearestMetres, Medium.NearestMetres, Heavy.NearestMetres);
	}

	FString Roads(AVelbertDirector& Director, const FWords&)
	{
		FString Text;
		int32 Legs = 0;
		int32 Faults = 0;
		for (const TPair<FName, FVelbertPath>& Row : Director.GetLayout().Paths)
		{
			const FString Name = Row.Key.ToString();
			if (Name == TEXT("dark_zone"))
			{
				continue;
			}
			const TArray<FVector> Path = Director.GetGroundPath(Row.Key);
			for (int32 Index = 1; Index < Path.Num(); ++Index)
			{
				++Legs;
				const FString Fault = FindFault(Director.GetWorld(), Path[Index - 1], Path[Index]);
				if (Fault.IsEmpty())
				{
					continue;
				}
				++Faults;
				Text += FString::Printf(TEXT(" | %s leg %d from %s to %s: %s"), *Name, Index,
				                        *Path[Index - 1].ToCompactString(), *Path[Index].ToCompactString(), *Fault);
			}
		}
		return FString::Printf(TEXT("%d of %d legs closed"), Faults, Legs) + Text;
	}

	/** @return Metres from a point of the road to the nearest edge that a heavy tank cannot cross; -1 when none can stand there. */
	double MeasureRoom(UWorld& World, const FVector& Point)
	{
		constexpr double CmPerMetre = 100.0;
		constexpr double FarCm = 2000.0;
		const FVector Extent(50.0, 50.0, 800.0);
		UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		const ARecastNavMesh* const Ground = IsValid(Navigation)
			? Cast<ARecastNavMesh>(Navigation->GetNavDataForAgentName(TEXT("HeavyTank"))) : nullptr;
		FNavLocation Spot;
		if (not IsValid(Ground) || not Navigation->ProjectPointToNavigation(Point, Spot, Extent, Ground))
		{
			return -1.0;
		}
		FVector Wall = FVector::ZeroVector;
		const double Free = Ground->FindDistanceToWall(Spot.Location, nullptr, FarCm, &Wall);
		// Without a wall in the area the answer is 0 and Wall stays untouched.
		const double Room = Free > 0.0 || not Wall.IsZero() ? Free : FarCm;
		return (Room + Ground->GetConfig().AgentRadius) / CmPerMetre;
	}

	/** @return What a heavy tank finds wrong with this leg of a road: no way, or one much longer than the leg. */
	FString FindHeavyFault(UWorld& World, const FVector& From, const FVector& To)
	{
		constexpr double MostDetour = 1.6;
		constexpr double SpareMetres = 20.0;
		constexpr double CmPerMetre = 100.0;
		const int32 Metres = MeasureWay(World, TEXT("HeavyTank"), From, To, From).Metres;
		const double Straight = FVector::Dist2D(From, To) / CmPerMetre;
		if (Metres >= 0 && Metres <= Straight * MostDetour + SpareMetres)
		{
			return FString();
		}
		return FString::Printf(TEXT("the leg from %s takes %d m instead of %.0f"), *From.ToCompactString(), Metres, Straight);
	}

	/** A heavy tank sent to a point beside a wall has no way there: names the road points with less than four metres of room. */
	FString Tight(AVelbertDirector& Director, const FWords&)
	{
		constexpr double LeastMetres = 4.0;
		FString Text;
		int32 Points = 0;
		int32 Faults = 0;
		for (const TPair<FName, FVelbertPath>& Row : Director.GetLayout().Paths)
		{
			const TArray<FVector> Path = Row.Key == TEXT("dark_zone") || Row.Key == TEXT("repair_out") ? TArray<FVector>() : Director.GetGroundPath(Row.Key);
			Points += Path.Num();
			for (int32 Index = 0; Index < Path.Num(); ++Index)
			{
				UWorld& World = *Director.GetWorld();
				const double Room = MeasureRoom(World, Path[Index]);
				const FString Leg = Index > 0 ? FindHeavyFault(World, Path[Index - 1], Path[Index]) : FString();
				if (Room >= LeastMetres && Leg.IsEmpty())
				{
					continue;
				}
				++Faults;
				Text += FString::Printf(TEXT(" | %s point %d at %s: %.1f m %s"), *Row.Key.ToString(), Index + 1,
				                        *Path[Index].ToCompactString(), Room, *Leg);
			}
		}
		return FString::Printf(TEXT("%d of %d points tight"), Faults, Points) + Text;
	}

	FString Check(AVelbertDirector& Director, const FWords&)
	{
		const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&Director);
		if (not IsValid(Spawner))
		{
			return TEXT("No unit spawner on the map");
		}
		TSet<FString> Missing;
		const TArray<FEnemyPlacementUnit> Units = GetAllUnits(Director);
		for (const FEnemyPlacementUnit& Unit : Units)
		{
			const FTrainingOption Option = Unit.ToTrainingOption();
			if (not Spawner->GetHasClassForTrainingOption(Option))
			{
				Missing.Add(Option.GetTrainingName());
			}
		}
		return FString::Printf(TEXT("checked=%d missing=%d %s"), Units.Num(), Missing.Num(),
		                       *FString::Join(Missing.Array(), TEXT(",")));
	}

	FString Groups(AVelbertDirector& Director, const FWords&)
	{
		return Director.GetEnemyPart()->Describe();
	}

	struct FCommand
	{
		const TCHAR* Name;
		const TCHAR* Help;
		FString (*Run)(AVelbertDirector&, const FWords&);
	};

	const FCommand Commands[] = {
		{TEXT("List"), TEXT("shows the checkpoints"), &List},
		{TEXT("Go"), TEXT("<checkpoint> loads the map and starts there"), &Go},
		{TEXT("State"), TEXT("prints the mission state"), &State},
		{TEXT("Finish"), TEXT("fulfils the running stage"), &Finish},
		{TEXT("Speed"), TEXT("<times> speeds up the mission clock, units stay normal; 1 = normal"), &Speed},
		{TEXT("Skip"), TEXT("<seconds> lets mission time pass at once"), &Skip},
		{TEXT("Fly"), TEXT("[line 1-5] the spotter plane comes now"), &Fly},
		{TEXT("Aim"), TEXT("<Workshop|Lie1|Lie2|Lie3|Basket1 ...> the howitzers aim there now"), &Aim},
		{TEXT("Blackout"), TEXT("[Off] the switch of the valley"), &Blackout},
		{TEXT("Lie"), TEXT("[1-3] [Off] the switch of a lie"), &Lie},
		{TEXT("Dummy"), TEXT("<lie> <1-4> [Burn] raises a dummy for its price, or burns it"), &Dummy},
		{TEXT("Basket"), TEXT("[Off] the fire basket of this stage"), &Basket},
		{TEXT("Bridge"), TEXT("[Pay] mends the broken bridge; Pay = as the button does it"), &Bridge},
		{TEXT("Site"), TEXT("<ControlBunker|ObservationPost|BombGraveyard> does it"), &Site},
		{TEXT("Conviction"), TEXT("<0-100> sets how far Shield believes the lie of this stage"), &Conviction},
		{TEXT("Attack"), TEXT("[Clear] sends the next attack, or removes all attackers"), &Attack},
		{TEXT("Truck"), TEXT("[Kill] sends an ammunition truck, or destroys the one on the road"), &Truck},
		{TEXT("Guns"), TEXT("[Kill] tells where the howitzers are, or destroys them: the lie breaks"), &Guns},
		{TEXT("Nets"), TEXT("shoots at the howitzers from eight sides and names what stops the shots"), &Nets},
		{TEXT("Plane"), TEXT("tells where the spotter plane is"), &Plane},
		{TEXT("Column"), TEXT("[Order|Ground|Attack|Clue|Exit] tells where the inspection column is; Order = your army gets a real attack order on it, Ground = it fires at the ground there, Attack only hurts it, adds a clue, or puts it before its exit"), &Column},
		{TEXT("Strike"), TEXT("<layout point|column> <ability> what the player's click with a commander's ability does; without an ability: lists yours"), &Strike},
		{TEXT("Repair"), TEXT("[points] how far the workshop is with the next tank; adds repair points"), &Repair},
		{TEXT("Hold"), TEXT("<seconds> sets how long the workshop must still be held"), &Hold},
		{TEXT("Production"), TEXT("counts the queues that stand still in the dark"), &Production},
		{TEXT("Shell"), TEXT("<VEL_Mill_1 ...> destroys a thing of the mission with nobody near"), &Shell},
		{TEXT("Garrison"), TEXT("<g_control|g_guns|g_south|g_north|g_post> removes a garrison"), &Garrison},
		{TEXT("Groups"), TEXT("lists the enemy groups: units, what they do, metres from their post"), &Groups},
		{TEXT("Map"), TEXT("opens or closes the tactical map"), &Map},
		{TEXT("Plate"), TEXT("reads the control panel, and names mission widgets over the battlefield"), &Plate},
		{TEXT("Press"), TEXT("<blackout|lie|dummy|basket|bridge> presses that button"), &Press},
		{TEXT("Click"), TEXT("<blackout|lie|dummy|basket|bridge> the same with the mouse, the map must be open"), &Click},
		{TEXT("March"), TEXT("<layout point> [Guard] [Half] [Plan] sends your army there; Guard = units nearer to the headquarters than to that point stay; Plan = squads only, as a click with one squad selected"), &March},
		{TEXT("Deploy"), TEXT("orders the headquarters truck to become a building at the headquarters point"), &Deploy},
		{TEXT("Train"), TEXT("<unit> one click in the training menu, at the building with the shortest queue"), &VelbertTraining::Order},
		{TEXT("Trainers"), TEXT("[Menu] lists your trainers and their queues"), &VelbertTraining::ListTrainers},
		{TEXT("Unfold"), TEXT("<truck> <place> a trained truck becomes a building there"), &VelbertTraining::Unfold},
		{TEXT("Harvest"), TEXT("<Radixite|Metal> [number] sends idle harvesters to the nearest field"), &VelbertTraining::Harvest},
		{TEXT("Capture"), TEXT("<control|post> sends your squads in to take the bunker or the observation post"), &Capture},
		{TEXT("Camera"), TEXT("where the camera is and where it looks"), &Camera},
		{TEXT("Scroll"), TEXT("<north|south> scrolls until the camera stops"), &Scroll},
		{TEXT("HoldSpace"), TEXT("skips the running film the way the player does"), &HoldSpace},
		{TEXT("Look"), TEXT("<layout point|north,east in metres> moves the camera there"), &Look},
		{TEXT("Reinforce"), TEXT("<checkpoint> <layout point> [number] gives you the units of that checkpoint once more"), &Reinforce},
		{TEXT("Spawn"), TEXT("<layout point> <unit>[*number]... gives you these units"), &Spawn},
		{TEXT("Disband"), TEXT("takes your army away"), &Disband},
		{TEXT("Raze"), TEXT("shoots your drop-offs and all your units; the headquarters dies too"), &Raze},
		{TEXT("Bank"), TEXT("[Empty|Fill] tells your radixite, metal and vehicle parts; Empty = takes them away, Fill = fills your stores (tests only)"), &Bank},
		{TEXT("Army"), TEXT("lists your units and where they stand"), &Army},
		{TEXT("Units"), TEXT("counts the armies"), &Units},
		{TEXT("Film"), TEXT("<name> plays that film now"), &Film},
		{TEXT("Cut"), TEXT("ends the running film"), &Cut},
		{TEXT("Slomo"), TEXT("<times> speeds up the whole game"), &Slomo},
		{TEXT("Reveal"), TEXT("both armies see each other; for runs without a graphics card, where the fog does not start"), &Reveal},
		{TEXT("Way"), TEXT("<from> <to> [beside] measures the way for light, medium and heavy tanks; -1 = none; nearest = how near it comes to the third point"), &Way},
		{TEXT("Roads"), TEXT("names the legs of the roads that vehicles cannot drive"), &Roads},
		{TEXT("Tight"), TEXT("names the points of the roads with less than 4 m of room for a heavy tank; -1 = it cannot stand there"), &Tight},
		{TEXT("Check"), TEXT("names the unit types of the mission that the unit spawner does not know"), &Check}
	};
}

FString VelbertDeveloper::Run(AVelbertDirector& Director, const TArray<FString>& Words)
{
#if UE_BUILD_SHIPPING
	return FString();
#else
	using namespace VelbertDeveloperPrivate;
	if (Words.IsEmpty() || not Director.GetIsReady())
	{
		return TEXT("The mission has not started yet.");
	}
	for (const FCommand& Command : Commands)
	{
		if (Words[0].Equals(Command.Name, ESearchCase::IgnoreCase))
		{
			const FString Answer = Command.Run(Director, Words);
			// The events of the command go out now, so its result is there when the console closes.
			Director.SkipSeconds(0.f);
			UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT command %s: %s"), *FString::Join(Words, TEXT(" ")), *Answer);
			return Answer;
		}
	}
	return TEXT("Unknown command ") + Words[0];
#endif
}

FString VelbertDeveloper::Describe(const AVelbertDirector& Director)
{
	const FVelbertState& State = Director.GetState();
	FString Text = FString::Printf(
		TEXT("stage=%s clock=%.0f stageclock=%.0f hq=%d dark=%d mills=%d bridge=%d flightin=%.0f line=%d flying=%d guns=%d/%d howitzers=%d target=%s aim=%.0f trucks=%d column=%d/%d clues=%d hold=%.0f broken=%d won=%d"),
		*StaticEnum<EVelbertStageId>()->GetNameStringByValue(static_cast<int64>(State.Stage)), State.Clock, State.StageClock,
		State.bIsHqDeployed, State.bIsDark, State.CountStandingMills(), State.bIsBridgeMended, Director.GetRules().GetSecondsToFlight(),
		State.Flight.Line + 1, State.Flight.bIsFlying, State.Guns.Place + 1, State.Guns.bIsMoving, Director.GetGuns()->CountGuns(),
		*StaticEnum<EVelbertPlace>()->GetNameStringByValue(static_cast<int64>(State.Guns.Target)), State.Guns.AimLeft,
		Director.GetGuns()->GetTruckPlaces().Num(), State.Column.bIsOnMap, Director.GetColumn()->GetVehiclePlaces().Num(),
		State.Column.Clues, State.HoldLeft, State.bIsLieBroken, State.bIsWon);
	for (int32 Lie = 0; Lie < FVelbertState::LieCount; ++Lie)
	{
		const FVelbertLieState& Row = State.Lies[Lie];
		Text += FString::Printf(TEXT(" lie%d=%s/%.0f%%/%d%s"), Lie + 1, Row.bIsLit ? TEXT("lit") : TEXT("dark"), Row.Conviction,
		                        Row.CountStanding(), Row.bHasFallen ? TEXT("/fallen") : TEXT(""));
	}
	Text += TEXT(" sites=");
	for (const EVelbertSite Site : State.Sites)
	{
		Text += StaticEnum<EVelbertSite>()->GetNameStringByValue(static_cast<int64>(Site)) + TEXT(",");
	}
	Text += FString::Printf(TEXT(" repaired=%d/%.0f"), State.Repair.TanksDone, State.Repair.Points);
	Text += FString::Printf(TEXT(" enemies=%d"), Director.GetEnemyPart()->CountUnits());
	Text += TEXT(" world=") + VelbertDeveloperPrivate::DescribeWorld(Director);
	return Text;
}

#if !UE_BUILD_SHIPPING
namespace VelbertConsolePrivate
{
	void Print(FOutputDevice& Output)
	{
		for (const VelbertDeveloperPrivate::FCommand& Command : VelbertDeveloperPrivate::Commands)
		{
			Output.Logf(TEXT("Velbert %s %s"), Command.Name, Command.Help);
		}
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice Command(
		TEXT("Velbert"),
		TEXT("Skip-forward for Ger_Velbert. Type Velbert without words for the list."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(
			[](const TArray<FString>& Words, UWorld* const World, FOutputDevice& Output)
			{
				AVelbertDirector* const Director = AVelbertDirector::Get(World);
				if (not IsValid(Director))
				{
					Output.Log(TEXT("This map has no Velbert mission."));
					return;
				}
				if (Words.IsEmpty())
				{
					Print(Output);
					return;
				}
				Output.Log(VelbertDeveloper::Run(*Director, Words));
			}));
}
#endif
