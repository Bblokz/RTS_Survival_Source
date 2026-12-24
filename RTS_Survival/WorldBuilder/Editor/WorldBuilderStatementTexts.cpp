// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderStatementTexts.h"

#include "RTS_Survival/GameUI/Portrait/PortraitWidget/W_Portrait.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderTimeTexts.h"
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

	FText GetNumberText(const FWorldBuilderStatement& Statement, const EField Field)
	{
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
		case EField::Percent: return FText::Format(LOCTEXT("Percent", "{0} %"), FMath::RoundToInt32(Value));
		default: return FText::AsNumber(FMath::RoundToInt32(Value));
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
		const FWorldBuilderFieldInfo* const Info = WorldBuilderStatements::Get(Statement.Kind).FindField(Field);
		return Info ? FText::Format(LOCTEXT("Choose", "choose {0}"), Info->Label.ToLower()) : FText();
	}

	/** @return The value of a field in the middle of a sentence, where our own words have no capital. */
	FText GetValueInLine(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                     const FWorldBuilderStatement& Statement, const EField Field)
	{
		const bool bNamesSomething = WorldBuilderFields::GetType(Field) == EWorldBuilderFieldType::Key
			&& not WorldBuilderStatementTexts::GetIsMissing(Document, Catalog, Statement, Field);
		const FText Name = bNamesSomething
			                   ? WorldBuilderTriggerChoices::Get(Document, Catalog, Field, Statement.GetKey(Field)).NameInLine
			                   : FText();
		return Name.IsEmpty() ? WorldBuilderStatementTexts::GetValue(Document, Catalog, Statement, Field) : Name;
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
	case EField::Side: return GetSideName(static_cast<EWorldBuilderTriggerSide>(Value));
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
	default: return FText();
	}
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
                                              const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	if (WorldBuilderStatements::GetIsEmpty(Statement, Field))
	{
		return true;
	}
	switch (WorldBuilderFields::GetType(Field))
	{
	case EWorldBuilderFieldType::Key:
		return not WorldBuilderTriggerChoices::GetFits(Document, Catalog, Field, Statement.GetKey(Field));
	case EWorldBuilderFieldType::Unit:
		return Catalog.FindUnit(Statement.UnitId) == nullptr;
	case EWorldBuilderFieldType::Owners:
		return not ListBases(Document).ContainsByPredicate([&Statement](const EWorldBuilderOwner Owner)
		{
			return WorldBuilderStatementTextsPrivate::GetHasOwner(Statement.Bases, Owner);
		});
	default:
		return false;
	}
}

FText WorldBuilderStatementTexts::GetValue(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                           const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	using namespace WorldBuilderStatementTextsPrivate;
	if (GetIsMissing(Document, Catalog, Statement, Field))
	{
		return GetRequest(Statement, Field);
	}
	switch (WorldBuilderFields::GetType(Field))
	{
	case EWorldBuilderFieldType::Key:
		return WorldBuilderTriggerChoices::Get(Document, Catalog, Field, Statement.GetKey(Field)).Name;
	case EWorldBuilderFieldType::Choice:
		return GetChoiceName(Field, Statement.GetChoice(Field));
	case EWorldBuilderFieldType::Text:
		return FText::FromString(WorldBuilderVariableTexts::FillNames(Statement.GetText(Field), Document.Mission.Variables)
		                         .Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT("")));
	case EWorldBuilderFieldType::Unit:
		return Catalog.FindUnit(Statement.UnitId)->DisplayName;
	case EWorldBuilderFieldType::Owners:
		return GetOwnersText(Document, Statement.Bases);
	default:
		return GetNumberText(Statement, Field);
	}
}

TArray<FWorldBuilderSentencePart> WorldBuilderStatementTexts::GetParts(const FWorldBuilderDocument& Document,
                                                                       const UWorldBuilderCatalog& Catalog,
                                                                       const FWorldBuilderStatement& Statement)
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
		Part.Text = bBegins ? GetValue(Document, Catalog, Statement, Info.Fields[Place].Field)
		                    : GetValueInLine(Document, Catalog, Statement, Info.Fields[Place].Field);
		Part.bIsEmpty = GetIsMissing(Document, Catalog, Statement, Info.Fields[Place].Field);
		Index += Length;
	}
	EndWords();
	return Parts;
}

FText WorldBuilderStatementTexts::GetSentence(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                              const FWorldBuilderStatement& Statement)
{
	constexpr int32 LongestValue = 48;
	FString Sentence;
	for (const FWorldBuilderSentencePart& Part : GetParts(Document, Catalog, Statement))
	{
		const FString Text = Part.Text.ToString();
		const bool bIsLong = Part.Field == EWorldBuilderField::Text && Text.Len() > LongestValue;
		Sentence += bIsLong ? Text.Left(LongestValue) + TEXT("...") : Text;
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
