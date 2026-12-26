// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderStatementTexts.h"

#include "Algo/AnyOf.h"
#include "RTS_Survival/GameUI/Portrait/PortraitWidget/W_Portrait.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTextCut.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderTimeTexts.h"
#include "WorldBuilderFormulaTexts.h"
#include "WorldBuilderTriggerChoices.h"

#define LOCTEXT_NAMESPACE "WorldBuilderStatementTexts"

namespace WorldBuilderStatementTextsPrivate
{
	using EField = EWorldBuilderField;

	const TCHAR* const PortraitWidgetPath =
		TEXT("/Game/RTS_Survival/Blueprints/GameUI/Announcer/W_BP_Portrait.W_BP_Portrait_C");

	FText GetSideName(const EWorldBuilderTriggerSide Side)
	{
		switch (Side)
		{
		case EWorldBuilderTriggerSide::FirstPlayer: return LOCTEXT("SideFirst", "the first player");
		case EWorldBuilderTriggerSide::SecondPlayer: return LOCTEXT("SideSecond", "the second player");
		case EWorldBuilderTriggerSide::Enemy: return LOCTEXT("SideEnemy", "the enemy");
		case EWorldBuilderTriggerSide::Everybody: return LOCTEXT("SideEverybody", "either side");
		default: return LOCTEXT("SidePlayers", "the players");
		}
	}

	FText GetResourceName(const EWorldBuilderTriggerResource Resource)
	{
		switch (Resource)
		{
		case EWorldBuilderTriggerResource::Metal: return LOCTEXT("Metal", "metal");
		case EWorldBuilderTriggerResource::VehicleParts: return LOCTEXT("VehicleParts", "vehicle parts");
		default: return LOCTEXT("Radixite", "radixite");
		}
	}

	FText GetDifficultyName(const ERTSGameDifficulty Difficulty)
	{
		switch (Difficulty)
		{
		case ERTSGameDifficulty::NewToRTS: return LOCTEXT("NewToRts", "New to RTS");
		case ERTSGameDifficulty::Normal: return LOCTEXT("Normal", "Normal");
		case ERTSGameDifficulty::Hard: return LOCTEXT("Hard", "Hard");
		case ERTSGameDifficulty::Brutal: return LOCTEXT("Brutal", "Brutal");
		default: return LOCTEXT("Ironman", "Ironman");
		}
	}

	FText GetLineName(const EWorldBuilderTriggerLine Line)
	{
		switch (Line)
		{
		case EWorldBuilderTriggerLine::HarvesterUnderFire: return LOCTEXT("LineHarvester", "Harvester under fire");
		case EWorldBuilderTriggerLine::LowEnergy: return LOCTEXT("LineEnergy", "Low energy");
		case EWorldBuilderTriggerLine::EnergyRestored: return LOCTEXT("LineRestored", "Energy restored");
		case EWorldBuilderTriggerLine::ResearchComplete: return LOCTEXT("LineResearch", "Research complete");
		case EWorldBuilderTriggerLine::NewBuilding: return LOCTEXT("LineBuilding", "New building is ready");
		case EWorldBuilderTriggerLine::HarvesterLost: return LOCTEXT("LineHarvesterLost", "Harvester lost");
		case EWorldBuilderTriggerLine::HeavyVehicleLost: return LOCTEXT("LineHeavyLost", "Heavy vehicle lost");
		case EWorldBuilderTriggerLine::RadixiteFull: return LOCTEXT("LineRadixiteFull", "Radixite storage is full");
		default: return LOCTEXT("LineReinforcements", "Reinforcements have arrived");
		}
	}

	FText GetStrikeName(const EWorldBuilderStrike Strike)
	{
		switch (Strike)
		{
		case EWorldBuilderStrike::ReconFlight: return LOCTEXT("StrikeRecon", "Recon flight");
		case EWorldBuilderStrike::Strafing: return LOCTEXT("StrikeStrafing", "Strafing run");
		case EWorldBuilderStrike::GroundAttack: return LOCTEXT("StrikeGroundAttack", "Ground attack planes");
		case EWorldBuilderStrike::CarpetBombing: return LOCTEXT("StrikeCarpet", "Carpet bombing");
		case EWorldBuilderStrike::LargeBarrage: return LOCTEXT("StrikeLargeBarrage", "Large artillery barrage");
		case EWorldBuilderStrike::RadixiteRocket: return LOCTEXT("StrikeRocket", "Radixite rocket");
		case EWorldBuilderStrike::FreezeStrike: return LOCTEXT("StrikeFreeze", "Freeze strike");
		case EWorldBuilderStrike::Minefield: return LOCTEXT("StrikeMines", "Minefield from the air");
		case EWorldBuilderStrike::FlareCurtain: return LOCTEXT("StrikeFlares", "Flare curtain");
		case EWorldBuilderStrike::FireBarrage: return LOCTEXT("StrikeFire", "Fire barrage");
		case EWorldBuilderStrike::Paratroopers: return LOCTEXT("StrikeParatroopers", "Paratroopers");
		default: return LOCTEXT("StrikeBarrage", "Artillery barrage");
		}
	}

	FText GetUnitKindName(const EWorldBuilderUnitKind Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderUnitKind::TeamWeapons: return LOCTEXT("KindTeamWeapons", "guns with a crew");
		case EWorldBuilderUnitKind::ArmoredCars: return LOCTEXT("KindArmoredCars", "armoured cars");
		case EWorldBuilderUnitKind::LightTanks: return LOCTEXT("KindLightTanks", "light tanks");
		case EWorldBuilderUnitKind::MediumTanks: return LOCTEXT("KindMediumTanks", "medium tanks");
		case EWorldBuilderUnitKind::HeavyTanks: return LOCTEXT("KindHeavyTanks", "heavy tanks");
		case EWorldBuilderUnitKind::Aircraft: return LOCTEXT("KindAircraft", "aircraft");
		default: return LOCTEXT("KindInfantry", "infantry");
		}
	}

	FText GetBuildingName(const EWorldBuilderBuilding Building)
	{
		switch (Building)
		{
		case EWorldBuilderBuilding::Refinery: return LOCTEXT("BuildingRefinery", "Refinery");
		case EWorldBuilderBuilding::MetalVault: return LOCTEXT("BuildingMetalVault", "Metal Vault");
		case EWorldBuilderBuilding::GammaFacility: return LOCTEXT("BuildingGamma", "Gamma Facility");
		case EWorldBuilderBuilding::LightFactory: return LOCTEXT("BuildingLightForge", "Light Forge");
		case EWorldBuilderBuilding::MechanizedDepot: return LOCTEXT("BuildingDepot", "Mechanized Depot");
		case EWorldBuilderBuilding::Armory: return LOCTEXT("BuildingArmory", "Armory");
		case EWorldBuilderBuilding::TrainingCentre: return LOCTEXT("BuildingTraining", "Training Centre");
		case EWorldBuilderBuilding::TankFactory: return LOCTEXT("BuildingTankFactory", "Medium Tank Factory");
		case EWorldBuilderBuilding::CommunicationCenter: return LOCTEXT("BuildingCommunication", "Communication Center");
		case EWorldBuilderBuilding::Airbase: return LOCTEXT("BuildingAirbase", "Airbase");
		case EWorldBuilderBuilding::ExperimentalFactory: return LOCTEXT("BuildingExperimental", "Experimental Units Factory");
		default: return LOCTEXT("BuildingBarracks", "Barracks");
		}
	}

	FText GetStageName(const EWorldBuilderStage Stage)
	{
		switch (Stage)
		{
		case EWorldBuilderStage::Started: return LOCTEXT("StageStarted", "started");
		case EWorldBuilderStage::Cancelled: return LOCTEXT("StageCancelled", "cancelled");
		default: return LOCTEXT("StageFinished", "finished");
		}
	}

	FText GetBuiltName(const EWorldBuilderBuiltKind Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderBuiltKind::Any: return LOCTEXT("BuiltAny", "anything");
		case EWorldBuilderBuiltKind::BaseBuilding: return LOCTEXT("BuiltBase", "a base building");
		case EWorldBuilderBuiltKind::Expansion: return LOCTEXT("BuiltExpansion", "an expansion");
		case EWorldBuilderBuiltKind::FieldDefense: return LOCTEXT("BuiltDefense", "a field defence");
		default:
			return GetBuildingName(static_cast<EWorldBuilderBuilding>(static_cast<uint8>(Kind) - static_cast<uint8>(EWorldBuilderBuiltKind::FirstBuilding)));
		}
	}

	FText GetTechnologyName(const ETechnology Technology)
	{
		return Technology == ETechnology::Tech_NONE ? LOCTEXT("TechnologyAny", "anything")
			: FText::FromString(Global_GetTechDisplayName(Technology));
	}

	FText GetMusicName(const EWorldBuilderMusic Music)
	{
		switch (Music)
		{
		case EWorldBuilderMusic::Calm: return LOCTEXT("MusicCalm", "Calm");
		case EWorldBuilderMusic::Combat: return LOCTEXT("MusicCombat", "Combat");
		case EWorldBuilderMusic::OrchestraTension: return LOCTEXT("MusicOrchestraTension", "Orchestra, tension");
		case EWorldBuilderMusic::OrchestraCombat: return LOCTEXT("MusicOrchestraCombat", "Orchestra, combat");
		default: return LOCTEXT("MusicTension", "Tension");
		}
	}

	FText GetExplosionName(const EWorldBuilderExplosionSize Size)
	{
		switch (Size)
		{
		case EWorldBuilderExplosionSize::Small: return LOCTEXT("SizeSmall", "Small");
		case EWorldBuilderExplosionSize::Large: return LOCTEXT("SizeLarge", "Large");
		case EWorldBuilderExplosionSize::Huge: return LOCTEXT("SizeHuge", "Huge");
		default: return LOCTEXT("SizeMedium", "Medium");
		}
	}

	FText GetFireName(const EWorldBuilderFireSize Size)
	{
		switch (Size)
		{
		case EWorldBuilderFireSize::Small: return LOCTEXT("SizeSmall", "Small");
		case EWorldBuilderFireSize::Large: return LOCTEXT("SizeLarge", "Large");
		default: return LOCTEXT("SizeMedium", "Medium");
		}
	}

	FText GetIconName(const EWorldBuilderMarkIcon Icon)
	{
		switch (Icon)
		{
		case EWorldBuilderMarkIcon::Objective: return LOCTEXT("IconObjective", "Objective");
		case EWorldBuilderMarkIcon::Target: return LOCTEXT("IconTarget", "Target");
		case EWorldBuilderMarkIcon::StrongEnemy: return LOCTEXT("IconStrongEnemy", "Strong enemy");
		case EWorldBuilderMarkIcon::Convoy: return LOCTEXT("IconConvoy", "Convoy");
		case EWorldBuilderMarkIcon::Tanks: return LOCTEXT("IconTanks", "Tanks");
		case EWorldBuilderMarkIcon::Supplies: return LOCTEXT("IconSupplies", "Supply truck");
		case EWorldBuilderMarkIcon::Train: return LOCTEXT("IconTrain", "Train");
		default: return LOCTEXT("IconWarning", "Warning");
		}
	}

	FText GetCompareName(const EWorldBuilderCompare Compare)
	{
		switch (Compare)
		{
		case EWorldBuilderCompare::AtMost: return LOCTEXT("AtMost", "at most");
		case EWorldBuilderCompare::Exactly: return LOCTEXT("Exactly", "exactly");
		default: return LOCTEXT("AtLeast", "at least");
		}
	}

	FText GetSpeakerName(const ERTSPortraitTypes Speaker)
	{
		const UW_Portrait* const Portraits = WorldBuilderStatementTexts::GetPortraits();
		return IsValid(Portraits) ? Portraits->GetNameOfSpeaker(Speaker) : LOCTEXT("SomeSpeaker", "The announcer");
	}

	bool GetHasOwner(const uint8 Owners, const EWorldBuilderOwner Owner)
	{
		return (Owners & WorldBuilderFields::GetOwnerBit(Owner)) != 0;
	}

	/** @return An owner as sentences name them; no sentence begins with one. */
	FText GetOwnerInLine(const EWorldBuilderOwner Owner, const EWorldBuilderMapType Type)
	{
		switch (Owner)
		{
		case EWorldBuilderOwner::Player1:
			return Type == EWorldBuilderMapType::Coop ? LOCTEXT("OwnerFirst", "the first player") : LOCTEXT("OwnerPlayer", "the player");
		case EWorldBuilderOwner::Player2: return LOCTEXT("OwnerSecond", "the second player");
		case EWorldBuilderOwner::Enemy: return LOCTEXT("OwnerEnemy", "the enemy");
		default: return WorldBuilderOwners::GetName(Owner, Type);
		}
	}

	/** @return The names of the chosen owners that this kind of map knows, such as "the first player or the enemy". */
	FText GetOwnersText(const FWorldBuilderDocument& Document, const uint8 Owners)
	{
		FText Names;
		for (const EWorldBuilderOwner Owner : WorldBuilderOwners::Get(Document.Header.Type))
		{
			if (GetHasOwner(Owners, Owner))
			{
				const FText Name = GetOwnerInLine(Owner, Document.Header.Type);
				Names = Names.IsEmpty() ? Name : FText::Format(LOCTEXT("OwnerOr", "{0} or {1}"), Names, Name);
			}
		}
		return Names;
	}

	FText GetPlaceKindName(const EWorldBuilderPlaceKind Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderPlaceKind::RandomInRegion: return LOCTEXT("PlaceInRegion", "A random place in a region");
		case EWorldBuilderPlaceKind::RandomBetween: return LOCTEXT("PlaceBetween", "A random place between two points");
		case EWorldBuilderPlaceKind::ClosestOnLine: return LOCTEXT("PlaceOnLine", "The closest place on a line");
		case EWorldBuilderPlaceKind::PlacedUnit: return LOCTEXT("PlaceOfUnit", "The place of a unit on the map");
		case EWorldBuilderPlaceKind::FoundUnit: return LOCTEXT("PlaceOfFound", "The place of a unit that fits");
		case EWorldBuilderPlaceKind::SameAsBefore: return LOCTEXT("PlaceBefore", "The same place as the action before");
		default: return LOCTEXT("PlacePoint", "A point");
		}
	}

	FText GetNearName(const EWorldBuilderNearKind Near)
	{
		switch (Near)
		{
		case EWorldBuilderNearKind::PlacedUnit: return LOCTEXT("NearPlaced", "A unit on the map");
		case EWorldBuilderNearKind::FoundUnit: return LOCTEXT("NearFound", "A unit that fits");
		default: return LOCTEXT("PlacePoint", "A point");
		}
	}

	FText GetSearchTypeName(const EWorldBuilderSearchType Type)
	{
		switch (Type)
		{
		case EWorldBuilderSearchType::Infantry: return LOCTEXT("KindInfantry", "infantry");
		case EWorldBuilderSearchType::TeamWeapons: return LOCTEXT("KindTeamWeapons", "guns with a crew");
		case EWorldBuilderSearchType::ArmoredCars: return LOCTEXT("KindArmoredCars", "armoured cars");
		case EWorldBuilderSearchType::LightTanks: return LOCTEXT("KindLightTanks", "light tanks");
		case EWorldBuilderSearchType::MediumTanks: return LOCTEXT("KindMediumTanks", "medium tanks");
		case EWorldBuilderSearchType::HeavyTanks: return LOCTEXT("KindHeavyTanks", "heavy tanks");
		case EWorldBuilderSearchType::Aircraft: return LOCTEXT("KindAircraft", "aircraft");
		case EWorldBuilderSearchType::OneUnit: return LOCTEXT("SearchOneUnit", "one type of unit");
		case EWorldBuilderSearchType::Vehicles: return LOCTEXT("KindVehicles", "vehicles");
		case EWorldBuilderSearchType::Tanks: return LOCTEXT("KindTanks", "tanks");
		case EWorldBuilderSearchType::Buildings: return LOCTEXT("KindBuildings", "buildings");
		default: return LOCTEXT("SearchAny", "all units");
		}
	}

	FText GetSearchStateName(const EWorldBuilderSearchState State)
	{
		switch (State)
		{
		case EWorldBuilderSearchState::Fighting: return LOCTEXT("StateFighting", "Yes");
		case EWorldBuilderSearchState::NotFighting: return LOCTEXT("StateQuiet", "No");
		default: return LOCTEXT("StateAny", "Either");
		}
	}

	FText GetSearchPickName(const EWorldBuilderSearchPick Pick)
	{
		switch (Pick)
		{
		case EWorldBuilderSearchPick::Nearest: return LOCTEXT("PickNearest", "The nearest");
		case EWorldBuilderSearchPick::MostDamaged: return LOCTEXT("PickDamaged", "The most damaged");
		case EWorldBuilderSearchPick::LeastDamaged: return LOCTEXT("PickHealthy", "The least damaged");
		default: return LOCTEXT("PickRandom", "A random one");
		}
	}

	FText GetTimerOrderName(const EWorldBuilderTimerOrder Order)
	{
		switch (Order)
		{
		case EWorldBuilderTimerOrder::Resume: return LOCTEXT("TimerResume", "Resume");
		case EWorldBuilderTimerOrder::Restart: return LOCTEXT("TimerRestart", "Restart");
		case EWorldBuilderTimerOrder::Stop: return LOCTEXT("TimerStop", "Stop");
		default: return LOCTEXT("TimerPause", "Pause");
		}
	}

	FText GetTimerStateName(const EWorldBuilderTimerState State)
	{
		switch (State)
		{
		case EWorldBuilderTimerState::Paused: return LOCTEXT("TimerPaused", "paused");
		case EWorldBuilderTimerState::Stopped: return LOCTEXT("TimerStopped", "stopped");
		default: return LOCTEXT("TimerRunning", "running");
		}
	}

	/** @return A calculated number with what it counts, such as "Wave × 10 s". */
	FText GetCalculatedText(const EField Field, const FText& Formula)
	{
		switch (Field)
		{
		case EField::Minutes: return FText::Format(LOCTEXT("CalculatedMinutes", "{0} min"), Formula);
		case EField::Seconds: return FText::Format(LOCTEXT("CalculatedSeconds", "{0} s"), Formula);
		case EField::SunHeight:
		case EField::SunYaw: return FText::Format(LOCTEXT("Degrees", "{0}°"), Formula);
		case EField::SunBrightness:
		case EField::MapFog:
		case EField::SearchHealth:
		case EField::Percent: return FText::Format(LOCTEXT("Percent", "{0} %"), Formula);
		default: return Formula;
		}
	}

	/** @return The longest time of a wait as a piece of its sentence. */
	FText GetLongestWait(const FText& Time)
	{
		return FText::Format(LOCTEXT("LongestWait", "at most {0}"), Time);
	}

	FText GetNumberText(const FWorldBuilderStatement& Statement, const EField Field)
	{
		if (Statement.Kind == EWorldBuilderStatementKind::WaitUntil && Field == EField::Seconds)
		{
			const int32 Seconds = FMath::RoundToInt32(Statement.Seconds);
			return Seconds <= 0 ? LOCTEXT("NoLongestWait", "however long it takes") : GetLongestWait(WorldBuilderTimeTexts::FormatSeconds(Seconds));
		}
		const float Value = Statement.GetNumber(Field);
		if (Statement.Kind == EWorldBuilderStatementKind::SetEnemyArmyLimit && Value <= 0.f)
		{
			return LOCTEXT("NoArmyLimit", "no limit");
		}
		switch (Field)
		{
		case EField::Minutes: return WorldBuilderTimeTexts::FormatMinutes(Value);
		case EField::Seconds: return WorldBuilderTimeTexts::FormatSeconds(FMath::RoundToInt32(Value));
		case EField::SunHeight:
		case EField::SunYaw: return FText::Format(LOCTEXT("Degrees", "{0}°"), FMath::RoundToInt32(Value));
		case EField::SunBrightness:
		case EField::MapFog:
		case EField::SearchHealth:
		case EField::Percent: return FText::Format(LOCTEXT("Percent", "{0} %"), FMath::RoundToInt32(Value));
		// As it is typed, so that the search finds it.
		default: return FText::AsNumber(FMath::RoundToInt32(Value), &FNumberFormattingOptions::DefaultNoGrouping());
		}
	}

	/** @return What stands in the place of a value that is missing, such as "choose region". */
	FText GetRequest(const FWorldBuilderStatement& Statement, const EField Field)
	{
		if (Field == EField::Text)
		{
			return LOCTEXT("WriteText", "write the words");
		}
		if (Field == EField::DateText)
		{
			return LOCTEXT("WriteDate", "write the date");
		}
		const bool bIsPoint = Field == EField::SecondPoint || Field == EField::NearPoint
			|| (Field == EField::Place && Statement.Place.Kind != EWorldBuilderPlaceKind::Point);
		if (bIsPoint)
		{
			// The labels of these are no names of things.
			return LOCTEXT("ChoosePoint", "choose point");
		}
		if (Field == EField::PlacedUnit)
		{
			return LOCTEXT("ChooseUnit", "choose unit");
		}
		const FWorldBuilderFieldInfo* const Info = WorldBuilderStatements::FindField(Statement, Field);
		return Info ? FText::Format(LOCTEXT("Choose", "choose {0}"), Info->Label.ToLower()) : FText();
	}

	/** @return The value of a field in the middle of a sentence, where our own words have no capital. */
	FText GetValueInLine(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                     const FWorldBuilderStatement& Statement, const EField Field, const FWorldBuilderTrigger* const Trigger)
	{
		const bool bNamesSomething = WorldBuilderFields::GetType(Field) == EWorldBuilderFieldType::Key
			&& not WorldBuilderStatementTexts::GetIsMissing(Document, Catalog, Statement, Field, Trigger);
		const FText Name = bNamesSomething
			                   ? WorldBuilderTriggerChoices::Get(Document, Catalog, Field, Statement.GetKey(Field), Trigger).NameInLine
			                   : FText();
		return Name.IsEmpty() ? WorldBuilderStatementTexts::GetValue(Document, Catalog, Statement, Field, Trigger) : Name;
	}

	/** The place of an action in words. */
	struct FPlaceTexts
	{
		const FWorldBuilderDocument& Document;
		const UWorldBuilderCatalog& Catalog;
		const FWorldBuilderStatement& Statement;
		const FWorldBuilderTrigger* Trigger;

		FText Get(const EField Field) const { return GetValueInLine(Document, Catalog, Statement, Field, Trigger); }

		/** @return Which units the search looks at, such as "light tanks of the enemy in Village that are in a fight". */
		FText GetSearched() const
		{
			const FWorldBuilderPlace& Search = Statement.Place;
			const FText Type = Search.Type == EWorldBuilderSearchType::OneUnit ? Get(EField::SearchUnit)
				: Search.Type == EWorldBuilderSearchType::Any ? LOCTEXT("SearchedAny", "units") : GetSearchTypeName(Search.Type);
			FText Units = FText::Format(LOCTEXT("SearchedOf", "{0} of {1}"), Type, GetSideName(Search.Side));
			if (Search.RegionKey != INDEX_NONE)
			{
				Units = FText::Format(LOCTEXT("SearchedIn", "{0} in {1}"), Units, Get(EField::SearchRegion));
			}
			if (Search.State != EWorldBuilderSearchState::Any)
			{
				Units = FText::Format(Search.State == EWorldBuilderSearchState::Fighting
					? LOCTEXT("SearchedFighting", "{0} that are in a fight") : LOCTEXT("SearchedQuiet", "{0} that are not in a fight"), Units);
			}
			constexpr int32 WholePercent = 100;
			return Search.MaxHealthPercent >= WholePercent ? Units
				: FText::Format(LOCTEXT("SearchedHealth", "{0} with at most {1} % health"), Units, Search.MaxHealthPercent);
		}

		FText GetFound() const
		{
			switch (Statement.Place.Pick)
			{
			case EWorldBuilderSearchPick::Nearest:
				return FText::Format(LOCTEXT("FoundNearest", "the one nearest to {0} among the {1}"), Get(EField::NearPoint), GetSearched());
			case EWorldBuilderSearchPick::MostDamaged: return FText::Format(LOCTEXT("FoundDamaged", "the most damaged of the {0}"), GetSearched());
			case EWorldBuilderSearchPick::LeastDamaged: return FText::Format(LOCTEXT("FoundHealthy", "the least damaged of the {0}"), GetSearched());
			default: return FText::Format(LOCTEXT("FoundRandom", "a random one of the {0}"), GetSearched());
			}
		}

		FText GetNear() const
		{
			switch (Statement.Place.Near)
			{
			case EWorldBuilderNearKind::PlacedUnit: return Get(EField::PlacedUnit);
			case EWorldBuilderNearKind::FoundUnit: return GetFound();
			default: return Get(EField::NearPoint);
			}
		}

		FText GetPlace() const
		{
			switch (Statement.Place.Kind)
			{
			case EWorldBuilderPlaceKind::RandomInRegion:
				return FText::Format(LOCTEXT("InRegion", "a random place in {0}"), Get(EField::Region));
			case EWorldBuilderPlaceKind::RandomBetween:
				return FText::Format(LOCTEXT("Between", "a random place between {0} and {1}"), Get(EField::Place), Get(EField::SecondPoint));
			case EWorldBuilderPlaceKind::ClosestOnLine:
				return FText::Format(LOCTEXT("OnLine", "the place on the line from {0} to {1} that is closest to {2}"), Get(EField::Place),
				                     Get(EField::SecondPoint), GetNear());
			case EWorldBuilderPlaceKind::PlacedUnit: return FText::Format(LOCTEXT("OfUnit", "the place of {0}"), Get(EField::PlacedUnit));
			case EWorldBuilderPlaceKind::FoundUnit: return FText::Format(LOCTEXT("OfUnit", "the place of {0}"), GetFound());
			case EWorldBuilderPlaceKind::SameAsBefore: return LOCTEXT("SamePlace", "the same place as before");
			default: return Get(EField::Place);
			}
		}

		bool GetIsPlaceMissing() const
		{
			bool bIsMissing = false;
			WorldBuilderStatements::ForEachField(Statement, [this, &bIsMissing](const FWorldBuilderFieldInfo& Info)
			{
				const bool bIsOfPlace = not WorldBuilderStatements::Get(Statement.Kind).FindField(Info.Field) || Info.Field == EField::Place;
				bIsMissing |= bIsOfPlace && WorldBuilderStatementTexts::GetIsMissing(Document, Catalog, Statement, Info.Field, Trigger);
			});
			return bIsMissing;
		}
	};

	/** @return A single unit of a type, in the middle of a sentence. */
	FText GetOneOfType(const EWorldBuilderSearchType Type)
	{
		switch (Type)
		{
		case EWorldBuilderSearchType::Infantry: return LOCTEXT("OneInfantry", "a squad of infantry");
		case EWorldBuilderSearchType::TeamWeapons: return LOCTEXT("OneTeamWeapon", "a gun with a crew");
		case EWorldBuilderSearchType::ArmoredCars: return LOCTEXT("OneArmoredCar", "an armoured car");
		case EWorldBuilderSearchType::LightTanks: return LOCTEXT("OneLightTank", "a light tank");
		case EWorldBuilderSearchType::MediumTanks: return LOCTEXT("OneMediumTank", "a medium tank");
		case EWorldBuilderSearchType::HeavyTanks: return LOCTEXT("OneHeavyTank", "a heavy tank");
		case EWorldBuilderSearchType::Aircraft: return LOCTEXT("OneAircraft", "an aircraft");
		case EWorldBuilderSearchType::Vehicles: return LOCTEXT("OneVehicle", "a vehicle");
		case EWorldBuilderSearchType::Tanks: return LOCTEXT("OneTank", "a tank");
		case EWorldBuilderSearchType::Buildings: return LOCTEXT("OneBuilding", "a building");
		default: return LOCTEXT("OneAny", "a unit");
		}
	}

	/** The same at the beginning of a sentence. */
	/** @return What a value of the match is called in a line, with a capital: "The unit that set this off". */
	FText MakeBeginning(const FText& InLine)
	{
		const FString Words = InLine.ToString();
		return FText::FromString(Words.Left(1).ToUpper() + Words.RightChop(1));
	}

	FText GetOneAtStart(const EWorldBuilderSearchType Type)
	{
		const FString Name = GetOneOfType(Type).ToString();
		return FText::FromString(Name.Left(1).ToUpper() + Name.RightChop(1));
	}

	/** @return Which units a line looks at when it asks for all of them, as a piece of its sentence. */
	FText GetAnyUnits(const EWorldBuilderStatementKind Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderStatementKind::MatchingUnitsInRegion: return LOCTEXT("MatchingAny", "Units");
		case EWorldBuilderStatementKind::RepeatForUnits: return LOCTEXT("SearchAny", "all units");
		default: return LOCTEXT("SearchedAny", "units");
		}
	}

	/**
	 * @param Value Of the field, in the middle of a sentence.
	 * @param bBegins Whether the sentence begins with the piece.
	 * @return What a line about units that match says about them, as a piece of its sentence; unset for its other fields.
	 */
	TOptional<FText> GetSearchPiece(const FWorldBuilderStatement& Statement, const EField Field, const FText& Value, const bool bBegins)
	{
		const bool bIsOne = WorldBuilderStatements::GetIsAboutOne(Statement.Kind);
		const bool bIsOnMap = Statement.Kind == EWorldBuilderStatementKind::NumberOfMatching
			|| Statement.Kind == EWorldBuilderStatementKind::RepeatForUnits;
		if (Statement.Kind != EWorldBuilderStatementKind::MatchingUnitsInRegion && not bIsOnMap && not bIsOne)
		{
			return {};
		}
		const FWorldBuilderPlace& Search = Statement.Place;
		switch (Field)
		{
		case EField::SearchType:
			if (bIsOne)
			{
				return bBegins ? GetOneAtStart(Search.Type) : GetOneOfType(Search.Type);
			}
			return Search.Type == EWorldBuilderSearchType::Any ? GetAnyUnits(Statement.Kind) : GetSearchTypeName(Search.Type);
		case EField::SearchRegion:
			return Search.RegionKey == INDEX_NONE ? FText() : FText::Format(LOCTEXT("MatchingIn", " in {0}"), Value);
		case EField::SearchState:
			if (bIsOne && Search.State != EWorldBuilderSearchState::Any)
			{
				return Search.State == EWorldBuilderSearchState::Fighting ? LOCTEXT("OneFighting", ", in a fight") : LOCTEXT("OneQuiet", ", not in a fight");
			}
			return Search.State == EWorldBuilderSearchState::Any ? FText()
				: Search.State == EWorldBuilderSearchState::Fighting ? LOCTEXT("MatchingFighting", " that are in a fight")
				: LOCTEXT("MatchingQuiet", " that are not in a fight");
		case EField::SearchHealth:
		{
			constexpr int32 WholePercent = 100;
			return Search.MaxHealthPercent >= WholePercent
				       ? FText() : FText::Format(LOCTEXT("MatchingHealth", " with at most {0} % health"), Search.MaxHealthPercent);
		}
		default: return {};
		}
	}

	/** @return Whether the word for a mark in a text is the name of a unit that only the match knows. */
	bool GetIsUnitWord(const FWorldBuilderDocument& Document, const int32 MarkId)
	{
		const FWorldBuilderVariable* const Variable = WorldBuilderVariables::Find(Document.Mission.Variables, MarkId);
		return WorldBuilderVariableTexts::GetEventKey(MarkId) != INDEX_NONE
			|| (Variable && Variable->Type == EWorldBuilderVariableType::Unit);
	}

	/** The beginning of a message, with the names of units as pieces of their own. */
	void AddMessagePieces(const FWorldBuilderDocument& Document, const FWorldBuilderStatement& Statement,
	                      const FWorldBuilderTrigger* const Trigger, TArray<FWorldBuilderSentencePart>& Pieces)
	{
		constexpr int32 LongestMessage = 48;
		// Nobody can type it.
		constexpr TCHAR Edge = 0x1D;
		const TArray<FWorldBuilderVariable>& Variables = Document.Mission.Variables;
		const FString Marked = WorldBuilderVariableTexts::Replace(Statement.Text, [&](int32, const int32 Id) -> TOptional<FString>
		{
			const FString Name = WorldBuilderVariableTexts::FillNames(WorldBuilderVariableTexts::MakeMark(Id), Variables, Trigger);
			return GetIsUnitWord(Document, Id) ? FString::Chr(Edge) + Name + FString::Chr(Edge) : Name;
		});
		TArray<FString> Texts;
		constexpr bool bLeavesEmptyOut = false;
		Marked.Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT("")).ParseIntoArray(Texts, *FString::Chr(Edge), bLeavesEmptyOut);
		int32 Room = LongestMessage;
		for (int32 Index = 0; Index < Texts.Num() && Room >= 0; ++Index)
		{
			if (Texts[Index].IsEmpty())
			{
				continue;
			}
			FWorldBuilderSentencePart& Piece = Pieces.AddDefaulted_GetRef();
			Piece.Field = EField::Text;
			Piece.Text = FText::FromString(Texts[Index].Len() > Room ? WorldBuilderTextCut::Left(Texts[Index], Room) + TEXT("...") : Texts[Index]);
			// Every second one stood between two edges.
			Piece.Value = Index % 2 == 1 ? EWorldBuilderSentenceValue::Units : EWorldBuilderSentenceValue::None;
			Room -= Texts[Index].Len();
		}
	}

	/** @return What the field names that only the match knows; for a place that is searched or drawn by lot, any point or unit of it. */
	EWorldBuilderSentenceValue GetValueKind(const FWorldBuilderStatement& Statement, const EField Field)
	{
		bool bIsOfMatch = false;
		const auto Look = [&Statement, &bIsOfMatch](const EField Each)
		{
			const int32 Key = Statement.GetKey(Each);
			bIsOfMatch |= WorldBuilderFields::GetIsValue(Each, Key) || WorldBuilderFields::GetIsOfVariable(Each, Key);
		};
		if (Field != EField::PlaceKind)
		{
			if (WorldBuilderFields::GetType(Field) == EWorldBuilderFieldType::Key)
			{
				Look(Field);
			}
			const bool bIsPlace = WorldBuilderFields::GetIsPlace(Field);
			return not bIsOfMatch ? EWorldBuilderSentenceValue::None : bIsPlace ? EWorldBuilderSentenceValue::Place : EWorldBuilderSentenceValue::Units;
		}
		WorldBuilderStatements::ForEachField(Statement, [&Look](const FWorldBuilderFieldInfo& Info)
		{
			if (WorldBuilderFields::GetIsPlace(Info.Field) || Info.Field == EField::PlacedUnit)
			{
				Look(Info.Field);
			}
		});
		return bIsOfMatch ? EWorldBuilderSentenceValue::Place : EWorldBuilderSentenceValue::None;
	}

	/** @return The number between braces at the start of the text, or INDEX_NONE; and how many letters it takes. */
	int32 ReadPlace(const FStringView Text, int32& OutLength)
	{
		int32 End = INDEX_NONE;
		if (not Text.StartsWith(TEXT('{')) || not Text.FindChar(TEXT('}'), End))
		{
			return INDEX_NONE;
		}
		OutLength = End + 1;
		return FCString::Atoi(*FString(Text.Mid(1, End - 1)));
	}
}

FText WorldBuilderStatementTexts::GetChoiceName(const EWorldBuilderField Field, const uint8 Value)
{
	using namespace WorldBuilderStatementTextsPrivate;
	switch (Field)
	{
	case EField::Side:
	case EField::SearchSide: return GetSideName(static_cast<EWorldBuilderTriggerSide>(Value));
	case EField::Resource: return GetResourceName(static_cast<EWorldBuilderTriggerResource>(Value));
	case EField::Compare: return GetCompareName(static_cast<EWorldBuilderCompare>(Value));
	case EField::Needs:
		return static_cast<EWorldBuilderNeeds>(Value) == EWorldBuilderNeeds::AnyCondition ? LOCTEXT("AnyIsTrue", "any is true")
		                                                                                   : LOCTEXT("AllAreTrue", "all are true");
	case EField::Difficulty: return GetDifficultyName(static_cast<ERTSGameDifficulty>(Value));
	case EField::Speaker: return GetSpeakerName(static_cast<ERTSPortraitTypes>(Value));
	case EField::Line: return GetLineName(static_cast<EWorldBuilderTriggerLine>(Value));
	case EField::Strike: return GetStrikeName(static_cast<EWorldBuilderStrike>(Value));
	case EField::UnitKind: return GetUnitKindName(static_cast<EWorldBuilderUnitKind>(Value));
	case EField::Building: return GetBuildingName(static_cast<EWorldBuilderBuilding>(Value));
	case EField::Music: return GetMusicName(static_cast<EWorldBuilderMusic>(Value));
	case EField::Icon: return GetIconName(static_cast<EWorldBuilderMarkIcon>(Value));
	case EField::Ambience: return GetAmbienceName(static_cast<EWorldBuilderAmbience>(Value));
	case EField::Switch: return Value == static_cast<uint8>(EWorldBuilderSwitch::On) ? LOCTEXT("On", "On") : LOCTEXT("Off", "Off");
	case EField::ExplosionSize: return GetExplosionName(static_cast<EWorldBuilderExplosionSize>(Value));
	case EField::FireSize: return GetFireName(static_cast<EWorldBuilderFireSize>(Value));
	case EField::PlaceKind: return GetPlaceKindName(static_cast<EWorldBuilderPlaceKind>(Value));
	case EField::NearKind: return GetNearName(static_cast<EWorldBuilderNearKind>(Value));
	case EField::SearchType: return GetSearchTypeName(static_cast<EWorldBuilderSearchType>(Value));
	case EField::SearchState: return GetSearchStateName(static_cast<EWorldBuilderSearchState>(Value));
	case EField::SearchPick: return GetSearchPickName(static_cast<EWorldBuilderSearchPick>(Value));
	case EField::TimerOrder: return GetTimerOrderName(static_cast<EWorldBuilderTimerOrder>(Value));
	case EField::TimerState: return GetTimerStateName(static_cast<EWorldBuilderTimerState>(Value));
	case EField::TimerRepeat:
		return static_cast<EWorldBuilderTimerRepeat>(Value) == EWorldBuilderTimerRepeat::Again ? LOCTEXT("TimerAgain", "again and again")
		                                                                                       : LOCTEXT("TimerOnce", "once");
	case EField::TimerPart:
		return static_cast<EWorldBuilderTimerPart>(Value) == EWorldBuilderTimerPart::Passed ? LOCTEXT("TimePassed", "the time passed")
		                                                                                    : LOCTEXT("TimeLeft", "the time left");
	case EField::Stage: return GetStageName(static_cast<EWorldBuilderStage>(Value));
	case EField::BuiltKind: return GetBuiltName(static_cast<EWorldBuilderBuiltKind>(Value));
	case EField::Technology: return GetTechnologyName(static_cast<ETechnology>(Value));
	case EField::CalledStrike:
		return Value == 0 ? LOCTEXT("StrikeAny", "any strike") : GetStrikeName(static_cast<EWorldBuilderStrike>(Value - 1));
	case EField::OrderTiming:
		return static_cast<EWorldBuilderOrderTiming>(Value) == EWorldBuilderOrderTiming::After ? LOCTEXT("AfterOrders", "after their other orders")
		                                                                                       : LOCTEXT("InsteadOfOrders", "at once");
	default: return FText();
	}
}

FText WorldBuilderStatementTexts::GetChoiceName(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field, const uint8 Value)
{
	const bool bIsOfVariable = Field == EWorldBuilderField::Switch
		&& WorldBuilderStatements::Get(Statement.Kind).FindField(EWorldBuilderField::SwitchVariable);
	return bIsOfVariable ? FText::FromString(WorldBuilderVariables::GetYesNo(Value == static_cast<uint8>(EWorldBuilderSwitch::On)))
	                     : GetChoiceName(Field, Value);
}

FText WorldBuilderStatementTexts::GetAmbienceName(const EWorldBuilderAmbience Ambience)
{
	switch (Ambience)
	{
	case EWorldBuilderAmbience::Desert: return LOCTEXT("AmbienceDesert", "Desert");
	case EWorldBuilderAmbience::RuinedCity: return LOCTEXT("AmbienceCity", "Ruined city");
	case EWorldBuilderAmbience::Horror: return LOCTEXT("AmbienceHorror", "Eerie");
	case EWorldBuilderAmbience::Greenhouse: return LOCTEXT("AmbienceGreenhouse", "Greenhouse");
	default: return LOCTEXT("AmbienceNone", "None");
	}
}

TArray<EWorldBuilderOwner> WorldBuilderStatementTexts::ListBases(const FWorldBuilderDocument& Document)
{
	TArray<EWorldBuilderOwner> Owners(WorldBuilderOwners::Get(Document.Header.Type));
	if (not Document.GetHasEnemyBase())
	{
		Owners.Remove(EWorldBuilderOwner::Enemy);
	}
	return Owners;
}

bool WorldBuilderStatementTexts::GetIsMissing(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                              const FWorldBuilderStatement& Statement, const EWorldBuilderField Field,
                                              const FWorldBuilderTrigger* const Trigger)
{
	if (WorldBuilderStatements::GetIsEmpty(Statement, Field))
	{
		return true;
	}
	switch (WorldBuilderFields::GetType(Field))
	{
	case EWorldBuilderFieldType::Key:
		return not WorldBuilderTriggerChoices::GetFits(Document, Catalog, Field, Statement.GetKey(Field), Trigger);
	case EWorldBuilderFieldType::Unit:
		return Catalog.FindUnit(Statement.GetUnit(Field)) == nullptr;
	case EWorldBuilderFieldType::Owners:
		return not ListBases(Document).ContainsByPredicate([&Statement](const EWorldBuilderOwner Owner)
		{
			return WorldBuilderStatementTextsPrivate::GetHasOwner(Statement.Bases, Owner);
		});
	case EWorldBuilderFieldType::Number:
		return Algo::AnyOf(Statement.Numbers, [&](const FWorldBuilderNumberStep& Step)
		{
			return Step.Field == Field && GetIsSourceMissing(Document, Catalog, Step.Source, Trigger);
		});
	default:
		return false;
	}
}

bool WorldBuilderStatementTexts::GetIsSourceMissing(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                                    const FWorldBuilderStatement& Source, const FWorldBuilderTrigger* const Trigger)
{
	bool bIsMissing = false;
	WorldBuilderStatements::ForEachField(Source, [&](const FWorldBuilderFieldInfo& Info)
	{
		bIsMissing |= GetIsMissing(Document, Catalog, Source, Info.Field, Trigger);
	});
	return bIsMissing;
}

FText WorldBuilderStatementTexts::GetValue(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                           const FWorldBuilderStatement& Statement, const EWorldBuilderField Field,
                                           const FWorldBuilderTrigger* const Trigger)
{
	using namespace WorldBuilderStatementTextsPrivate;
	if (WorldBuilderNumbers::GetIsCalculated(Statement, Field))
	{
		// It asks for what is missing itself.
		const FText Number = GetCalculatedText(Field, WorldBuilderFormulaTexts::Get(Document, Catalog, Statement, Field, Trigger));
		const bool bIsLongest = Statement.Kind == EWorldBuilderStatementKind::WaitUntil && Field == EWorldBuilderField::Seconds;
		return bIsLongest ? GetLongestWait(Number) : Number;
	}
	if (GetIsMissing(Document, Catalog, Statement, Field, Trigger))
	{
		return GetRequest(Statement, Field);
	}
	switch (WorldBuilderFields::GetType(Field))
	{
	case EWorldBuilderFieldType::Key:
		return WorldBuilderTriggerChoices::Get(Document, Catalog, Field, Statement.GetKey(Field), Trigger).Name;
	case EWorldBuilderFieldType::Choice:
		return GetChoiceName(Statement, Field, Statement.GetChoice(Field));
	case EWorldBuilderFieldType::Text:
		return FText::FromString(WorldBuilderVariableTexts::FillNames(Statement.GetText(Field), Document.Mission.Variables, Trigger)
		                         .Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT("")));
	case EWorldBuilderFieldType::Unit:
		return Catalog.FindUnit(Statement.GetUnit(Field))->DisplayName;
	case EWorldBuilderFieldType::Owners:
		return GetOwnersText(Document, Statement.Bases);
	default:
		return GetNumberText(Statement, Field);
	}
}

TArray<FWorldBuilderSentencePart> WorldBuilderStatementTexts::GetParts(const FWorldBuilderDocument& Document,
                                                                       const UWorldBuilderCatalog& Catalog,
                                                                       const FWorldBuilderStatement& Statement,
                                                                       const FWorldBuilderTrigger* const Trigger)
{
	using namespace WorldBuilderStatementTextsPrivate;
	const FWorldBuilderStatementInfo& Info = WorldBuilderStatements::Get(Statement.Kind);
	const FString Sentence = Info.Sentence.ToString();
	TArray<FWorldBuilderSentencePart> Parts;
	if (Statement.bIsNegated)
	{
		Parts.AddDefaulted_GetRef().Text = LOCTEXT("Not", "Not true: ");
	}
	FString Words;
	const auto EndWords = [&Parts, &Words]
	{
		if (not Words.IsEmpty())
		{
			Parts.AddDefaulted_GetRef().Text = FText::FromString(Words);
			Words.Reset();
		}
	};
	for (int32 Index = 0; Index < Sentence.Len();)
	{
		int32 Length = 0;
		const int32 Place = ReadPlace(FStringView(Sentence).RightChop(Index), Length);
		if (not Info.Fields.IsValidIndex(Place))
		{
			Words.AppendChar(Sentence[Index++]);
			continue;
		}
		EndWords();
		const bool bBegins = Parts.IsEmpty();
		FWorldBuilderSentencePart& Part = Parts.AddDefaulted_GetRef();
		Part.Field = Info.Fields[Place].Field;
		const bool bIsOneUnit = Part.Field == EField::SearchType && Statement.Place.Type == EWorldBuilderSearchType::OneUnit;
		Part.Field = bIsOneUnit ? EField::SearchUnit : *Part.Field;
		const FText InLine = GetValueInLine(Document, Catalog, Statement, *Part.Field, Trigger);
		const bool bIsOfMatch = WorldBuilderFields::GetIsValue(*Part.Field, Statement.GetKey(*Part.Field));
		const FText Beginning = bIsOfMatch ? MakeBeginning(InLine) : GetValue(Document, Catalog, Statement, *Part.Field, Trigger);
		const FText Value = bBegins ? Beginning : InLine;
		Part.Text = GetSearchPiece(Statement, *Part.Field, Value, bBegins).Get(Value);
		Part.bIsEmpty = GetIsMissing(Document, Catalog, Statement, *Part.Field, Trigger);
		if (Part.Field == EField::Place && Statement.Place.Kind != EWorldBuilderPlaceKind::Point)
		{
			const FPlaceTexts Texts{Document, Catalog, Statement, Trigger};
			Part.Field = EField::PlaceKind;
			Part.Text = Texts.GetPlace();
			Part.bIsEmpty = Texts.GetIsPlaceMissing();
		}
		Part.Value = GetValueKind(Statement, *Part.Field);
		const EField Else = WorldBuilderStatements::GetElseField(Statement.Kind, Info.Fields[Place].Field);
		const bool bHasElse = Part.Value != EWorldBuilderSentenceValue::None && Else != EField::Count && Statement.GetKey(Else) != INDEX_NONE;
		if (bHasElse)
		{
			Parts.AddDefaulted_GetRef().Text = LOCTEXT("OrElse", ", or else ");
			FWorldBuilderSentencePart& Instead = Parts.AddDefaulted_GetRef();
			Instead.Field = Else;
			Instead.Text = GetValueInLine(Document, Catalog, Statement, Else, Trigger);
			Instead.bIsEmpty = GetIsMissing(Document, Catalog, Statement, Else, Trigger);
			Instead.Value = GetValueKind(Statement, Else);
		}
		Index += Length;
	}
	EndWords();
	if (Statement.OrderTiming == EWorldBuilderOrderTiming::After && Info.FindField(EField::OrderTiming))
	{
		Parts.AddDefaulted_GetRef().Text = LOCTEXT("BeforeTiming", ", ");
		FWorldBuilderSentencePart& Timing = Parts.AddDefaulted_GetRef();
		Timing.Field = EField::OrderTiming;
		Timing.Text = GetValueInLine(Document, Catalog, Statement, EField::OrderTiming, Trigger);
	}
	// A search says nothing about what it leaves open, such as a region or the health.
	Parts.RemoveAll([](const FWorldBuilderSentencePart& Part) { return Part.Text.IsEmpty(); });
	return Parts;
}

TArray<FWorldBuilderSentencePart> WorldBuilderStatementTexts::GetLine(const FWorldBuilderDocument& Document,
                                                                      const UWorldBuilderCatalog& Catalog,
                                                                      const FWorldBuilderStatement& Statement,
                                                                      const FWorldBuilderTrigger* const Trigger)
{
	TArray<FWorldBuilderSentencePart> Pieces;
	for (const FWorldBuilderSentencePart& Part : GetParts(Document, Catalog, Statement, Trigger))
	{
		if (Part.Field != EWorldBuilderField::Text || Part.bIsEmpty)
		{
			Pieces.Add(Part);
			continue;
		}
		WorldBuilderStatementTextsPrivate::AddMessagePieces(Document, Statement, Trigger, Pieces);
	}
	return Pieces;
}

FText WorldBuilderStatementTexts::GetSentence(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                              const FWorldBuilderStatement& Statement, const FWorldBuilderTrigger* const Trigger)
{
	FString Sentence;
	for (const FWorldBuilderSentencePart& Piece : GetLine(Document, Catalog, Statement, Trigger))
	{
		Sentence += Piece.Text.ToString();
	}
	return FText::FromString(Sentence);
}

const UW_Portrait* WorldBuilderStatementTexts::GetPortraits()
{
	const UClass* const PortraitClass = LoadClass<UW_Portrait>(nullptr, WorldBuilderStatementTextsPrivate::PortraitWidgetPath);
	return PortraitClass ? PortraitClass->GetDefaultObject<UW_Portrait>() : nullptr;
}

TArray<ERTSPortraitTypes> WorldBuilderStatementTexts::ListSpeakers()
{
	TArray<ERTSPortraitTypes> Speakers;
	const UW_Portrait* const Portraits = GetPortraits();
	for (int32 Value = 0; IsValid(Portraits) && Value < WorldBuilderFields::GetChoiceCount(EWorldBuilderField::Speaker); ++Value)
	{
		const ERTSPortraitTypes Speaker = static_cast<ERTSPortraitTypes>(Value);
		if (WorldBuilderFields::GetIsChoice(EWorldBuilderField::Speaker, Value) && not Portraits->GetPortraitBrush(Speaker).IsNull())
		{
			Speakers.Add(Speaker);
		}
	}
	return Speakers;
}

#undef LOCTEXT_NAMESPACE
