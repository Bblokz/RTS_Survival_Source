// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerEffects.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconDataAsset.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/RTSMinimapDeveloperSettings.h"
#include "RTS_Survival/GameUI/MiniMap/RouteHighlights/RTSMiniMapRouteHighlightSubsystem.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GlobalAbilityVisionBubble.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderAtmosphere.h"
#include "WorldBuilderMissionSubsystem.h"
#include "WorldBuilderRegionMarks.h"

namespace WorldBuilderTriggerEffectsPrivate
{
	using EKind = EWorldBuilderStatementKind;

	const FLinearColor MarkColor(1.f, 0.62f, 0.12f);

	UPlayerResourceManager* GetWallet(const UObject& WorldContext, const uint8 Player)
	{
		return FRTSPlayers::HasMatchRoles() ? FRTSPlayerStates::GetResourceManagerOfPlayer(&WorldContext, Player)
		                                    : FRTS_Statics::GetPlayerResourceManager(&WorldContext);
	}

	EAnnouncerVoiceLineType GetGameLine(const EWorldBuilderTriggerLine Line)
	{
		switch (Line)
		{
		case EWorldBuilderTriggerLine::HarvesterUnderFire: return EAnnouncerVoiceLineType::HarvesterTakingFire;
		case EWorldBuilderTriggerLine::LowEnergy: return EAnnouncerVoiceLineType::LowBaseEnergy;
		case EWorldBuilderTriggerLine::EnergyRestored: return EAnnouncerVoiceLineType::BaseEnergyRestored;
		case EWorldBuilderTriggerLine::ResearchComplete: return EAnnouncerVoiceLineType::ResearchComplete;
		case EWorldBuilderTriggerLine::NewBuilding: return EAnnouncerVoiceLineType::NewExpansionConstructed;
		case EWorldBuilderTriggerLine::HarvesterLost: return EAnnouncerVoiceLineType::LostHarvester;
		case EWorldBuilderTriggerLine::HeavyVehicleLost: return EAnnouncerVoiceLineType::LostHeavyVehicle;
		case EWorldBuilderTriggerLine::RadixiteFull: return EAnnouncerVoiceLineType::RadixiteStorageFull;
		default: return EAnnouncerVoiceLineType::ReinforcementsHaveArrived;
		}
	}

	/** @return The icon of a warning, or that of a target as long as the game has no picture of a warning: such a mark would not show. */
	EMinimapIconType GetWarningIcon()
	{
		const UMinimapIconDataAsset* const Icons = GetDefault<URTSMinimapDeveloperSettings>()->M_MinimapIconDataAsset.LoadSynchronous();
		const FMinimapIcon* const Warning = IsValid(Icons) ? Icons->FindMinimapIcon(EMinimapIconType::Warning) : nullptr;
		const bool bHasPicture = Warning && Warning->M_SizeXY > 0.f && IsValid(Warning->M_Texture);
		return bHasPicture ? EMinimapIconType::Warning : EMinimapIconType::AttackTarget;
	}

	EMinimapIconType GetGameIcon(const EWorldBuilderMarkIcon Icon)
	{
		switch (Icon)
		{
		case EWorldBuilderMarkIcon::Objective: return EMinimapIconType::Objective;
		case EWorldBuilderMarkIcon::Target: return EMinimapIconType::AttackTarget;
		case EWorldBuilderMarkIcon::StrongEnemy: return EMinimapIconType::EnemyBoss;
		case EWorldBuilderMarkIcon::Convoy: return EMinimapIconType::Convoy;
		case EWorldBuilderMarkIcon::Tanks: return EMinimapIconType::HeavyTankBattalion;
		case EWorldBuilderMarkIcon::Supplies: return EMinimapIconType::SupplyTruck;
		case EWorldBuilderMarkIcon::Train: return EMinimapIconType::Train;
		default: return GetWarningIcon();
		}
	}

	/** @return The radius of the circle around the whole region. */
	float GetOuterRadius(const FWorldBuilderPoint& Region)
	{
		const bool bIsCircle = Region.Shape == EWorldBuilderRegionShape::Circle;
		return static_cast<float>(bIsCircle ? Region.HalfSize.X : Region.HalfSize.Size());
	}

	void ShowMessage(const UWorld& World, const FWorldBuilderStatement& Action)
	{
		UPlayerPortraitManager* const Portraits = FRTS_Statics::GetPlayerPortraitManager(&World);
		if (not IsValid(Portraits))
		{
			RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not show its message."));
			return;
		}
		Portraits->PlayTextMessage(Action.Speaker, Action.Text);
	}

	void PlayLine(const UWorld& World, const EWorldBuilderTriggerLine Line)
	{
		UPlayerAudioController* const Audio = FRTS_Statics::GetPlayerAudioController(&World);
		const EAnnouncerVoiceLineType Type = GetGameLine(Line);
		if (IsValid(Audio) && Audio->GetHasAnnouncerVoiceLine(Type))
		{
			(void)Audio->PlayAnnouncerVoiceLine(Type);
		}
	}

	void MarkObjective(UWorld& World, const FWorldBuilderMission& Mission, const int32 Objective)
	{
		const TActorIterator<AWorldBuilderRegionMarks> Marks(&World);
		if (Marks && Mission.Objectives.IsValidIndex(Objective))
		{
			Marks->ShowObjective(Mission, Mission.Objectives[Objective]);
		}
	}

	/** @return A number that no point of the map has, for the mark of an action whose place only the match knows. */
	int32 GetKeyOfAction(const int32 Trigger, const int32 Action)
	{
		constexpr int32 Actions = WorldBuilderTriggerLimits::MaxActions * static_cast<int32>(EWorldBuilderTriggerPart::Count);
		return WorldBuilderFields::Cause + 1 + Trigger * Actions + Action;
	}

	/** @return The place that the match has found for an action, as a point without a name. */
	FWorldBuilderPoint MakePointOfCause(const FWorldBuilderShownAction& Shown)
	{
		FWorldBuilderPoint Point;
		Point.Key = GetKeyOfAction(Shown.Trigger, Shown.Action);
		if (Shown.Numbers.Num() >= 2)
		{
			Point.Position = FVector2D(Shown.Numbers[0], Shown.Numbers[1]);
		}
		return Point;
	}

	FName GetMarkId(const FWorldBuilderPoint& Point)
	{
		return FName(TEXT("CustomMapMark"), Point.Key);
	}

	void MarkPoint(const UWorld& World, const FWorldBuilderPoint& Point, const EWorldBuilderMarkIcon Icon, const bool bIsMarked)
	{
		AFowManager* const Minimap = FRTS_Statics::GetFowManager(&World);
		if (not IsValid(Minimap))
		{
			return;
		}
		// Marking twice would be refused as a second icon with the same name.
		(void)Minimap->RemoveCustomMiniMapIcon(GetMarkId(Point));
		if (not bIsMarked)
		{
			return;
		}
		FMinimapIconTextPayload Label;
		// The minimap refuses an icon with an empty text.
		Label.bAlsoWriteText = not Point.Name.TrimStartAndEnd().IsEmpty();
		Label.Text = FText::FromString(Point.Name);
		Label.TextColor = MarkColor;
		(void)Minimap->AddCustomMiniMapIcon(GetMarkId(Point), GetGameIcon(Icon), FVector(Point.Position, 0.0),
		                                    FRotator::ZeroRotator, Label);
	}

	/** Removes every mark that a trigger has put at a place that only the match knows. */
	void RemoveMarksOf(const UWorld& World, const FWorldBuilderMission& Mission, const int32 Trigger)
	{
		if (not Mission.Triggers.IsValidIndex(Trigger))
		{
			return;
		}
		for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
		{
			const TArray<FWorldBuilderStatement>& Lines = Mission.Triggers[Trigger].GetStatements(List.Role, List.Part);
			for (int32 Line = 0; List.Role == EWorldBuilderStatementRole::Action && Line < Lines.Num(); ++Line)
			{
				FWorldBuilderPoint Point;
				Point.Key = GetKeyOfAction(Trigger, FWorldBuilderTrigger::GetActionNumber(List.Part, Line));
				constexpr bool bIsMarked = false;
				if (Lines[Line].Kind == EKind::MarkPlace)
				{
					MarkPoint(World, Point, Lines[Line].Icon, bIsMarked);
				}
			}
		}
	}

	/** @param Stops X and Y of each stop. */
	void ShowRoute(const UWorld& World, const TArray<int32>& Stops)
	{
		using namespace RTSMiniMapRouteHighlightConstants;
		TArray<FVector> Points;
		for (int32 Index = 0; Index + 1 < Stops.Num(); Index += 2)
		{
			Points.Add(FVector(Stops[Index], Stops[Index + 1], 0.0));
		}
		URTSMiniMapRouteHighlightSubsystem* const Routes = World.GetSubsystem<URTSMiniMapRouteHighlightSubsystem>();
		if (IsValid(Routes) && Points.Num() > 1)
		{
			(void)Routes->AddRouteHighlight(Points, DefaultDrawSeconds, DefaultHoldSeconds, DefaultColor, DefaultThickness);
		}
	}

	/** @return Whether the action takes the whole screen for a while. */
	bool GetIsFilm(const EKind Kind)
	{
		return Kind == EKind::FlyCamera || Kind == EKind::ShowTitle;
	}

	/** Does what is about the clock, the music and routes. @return Whether the action is one of these. */
	bool TryShowWithoutPlace(UWorld& World, const FWorldBuilderStatement& Action, const FWorldBuilderShownAction& Shown)
	{
		UWorldBuilderMissionSubsystem* const Mission = World.GetSubsystem<UWorldBuilderMissionSubsystem>();
		if (not IsValid(Mission))
		{
			return false;
		}
		FWorldBuilderPlayerScreen& Screen = Mission->GetScreen();
		switch (Action.Kind)
		{
		case EKind::ShowCountdown:
			Screen.ShowCountdown(World, Action.Text, Shown.Numbers.IsEmpty() ? 0 : Shown.Numbers.Last());
			return true;
		case EKind::HideCountdown:
			Screen.HideCountdown();
			return true;
		case EKind::PlayMusic:
			Screen.PlayMusic(World, Action.Music);
			return true;
		case EKind::StopMusic:
			Screen.StopMusic(World);
			return true;
		case EKind::ShowRoute:
			ShowRoute(World, Shown.Numbers);
			return true;
		default:
			return false;
		}
	}

	void ShowAtPoint(UWorld& World, const UWorldBuilderTerrain& Terrain, const FWorldBuilderPoint& Point,
	                 const FWorldBuilderStatement& Action)
	{
		const EKind Kind = Action.Kind;
		const FVector Place(Point.Position, Terrain.GetGroundZ(FVector(Point.Position, 0.0)));
		if (WorldBuilderAtmosphere::TryShowAt(World, Place, Action))
		{
			return;
		}
		if (Kind == EKind::MoveCamera)
		{
			const ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
			if (IsValid(Controller))
			{
				Controller->FocusCameraOnLocation(Place);
			}
			return;
		}
		URTSCombatPingSubsystem* const Pings = World.GetSubsystem<URTSCombatPingSubsystem>();
		if (Kind == EKind::PingPlace && IsValid(Pings))
		{
			Pings->AddNoticePing(Place);
		}
		if (Kind == EKind::ShowReinforcements && IsValid(Pings))
		{
			Pings->AddReinforcementsPing(Place, Action.Seconds);
		}
		if (Kind == EKind::MarkPlace || Kind == EKind::UnmarkPlace)
		{
			MarkPoint(World, Point, Action.Icon, Kind == EKind::MarkPlace);
		}
	}
}

bool WorldBuilderTriggerEffects::GetIsShown(const EWorldBuilderStatementKind Kind)
{
	switch (Kind)
	{
	case EWorldBuilderStatementKind::ShowMessage:
	case EWorldBuilderStatementKind::PlayLine:
	case EWorldBuilderStatementKind::StartObjective:
	case EWorldBuilderStatementKind::PingPlace:
	case EWorldBuilderStatementKind::MarkPlace:
	case EWorldBuilderStatementKind::UnmarkPlace:
	case EWorldBuilderStatementKind::MoveCamera:
	case EWorldBuilderStatementKind::SetObjectiveTitle:
	case EWorldBuilderStatementKind::SetObjectiveDescription:
	case EWorldBuilderStatementKind::ShowReinforcements:
	case EWorldBuilderStatementKind::ShowRoute:
	case EWorldBuilderStatementKind::ShowCountdown:
	case EWorldBuilderStatementKind::HideCountdown:
	case EWorldBuilderStatementKind::PlayMusic:
	case EWorldBuilderStatementKind::StopMusic:
	case EWorldBuilderStatementKind::MarkTarget:
	case EWorldBuilderStatementKind::PlayAmbience:
	case EWorldBuilderStatementKind::StopAmbience:
	case EWorldBuilderStatementKind::BattleMusic:
	case EWorldBuilderStatementKind::ChangeLight:
	case EWorldBuilderStatementKind::TurnLightsOn:
	case EWorldBuilderStatementKind::TurnLightsOff:
	case EWorldBuilderStatementKind::ShowFog:
	case EWorldBuilderStatementKind::RemoveFog:
	case EWorldBuilderStatementKind::ShowExplosion:
	case EWorldBuilderStatementKind::ShakeCamera:
	case EWorldBuilderStatementKind::ShowFire:
	case EWorldBuilderStatementKind::HoldCamera:
	case EWorldBuilderStatementKind::FlyCamera:
	case EWorldBuilderStatementKind::ShowTitle:
	// The list of a co-op match says these when it is over.
	case EWorldBuilderStatementKind::SetEndText:
	case EWorldBuilderStatementKind::LoseMatch:
		return true;
	default:
		return false;
	}
}

bool WorldBuilderTriggerEffects::GetIsNews(const EWorldBuilderStatementKind Kind, const int32 ObjectiveLeft)
{
	const bool bStartsAgain = Kind == EWorldBuilderStatementKind::StartObjective && ObjectiveLeft != FWorldBuilderObjectiveProgress::Waiting;
	return GetIsShown(Kind) && not bStartsAgain;
}

bool WorldBuilderTriggerEffects::GetStaysVisible(const EWorldBuilderStatementKind Kind)
{
	switch (Kind)
	{
	case EWorldBuilderStatementKind::StartObjective:
	case EWorldBuilderStatementKind::MarkPlace:
	case EWorldBuilderStatementKind::UnmarkPlace:
	case EWorldBuilderStatementKind::SetObjectiveTitle:
	case EWorldBuilderStatementKind::SetObjectiveDescription:
	case EWorldBuilderStatementKind::ShowCountdown:
	case EWorldBuilderStatementKind::HideCountdown:
	case EWorldBuilderStatementKind::PlayMusic:
	case EWorldBuilderStatementKind::StopMusic:
	case EWorldBuilderStatementKind::MarkTarget:
	case EWorldBuilderStatementKind::PlayAmbience:
	case EWorldBuilderStatementKind::StopAmbience:
	case EWorldBuilderStatementKind::BattleMusic:
	case EWorldBuilderStatementKind::ChangeLight:
	case EWorldBuilderStatementKind::TurnLightsOn:
	case EWorldBuilderStatementKind::TurnLightsOff:
	case EWorldBuilderStatementKind::ShowFog:
	case EWorldBuilderStatementKind::RemoveFog:
	case EWorldBuilderStatementKind::SetEndText:
	case EWorldBuilderStatementKind::LoseMatch:
		return true;
	default:
		return false;
	}
}

int32 WorldBuilderTriggerEffects::GetTopic(const FWorldBuilderStatement& Action)
{
	enum ETopic { Countdown, Music, BattleMusic, Ambience, Light, EndText, Count };
	// Below INDEX_NONE, two for each region; those of the objectives go up.
	const auto GetOfRegion = [&Action](const int32 First) { return Action.PointKey > 0 ? First - Action.PointKey * 2 : INDEX_NONE; };
	switch (Action.Kind)
	{
	case EWorldBuilderStatementKind::ShowCountdown:
	case EWorldBuilderStatementKind::HideCountdown: return Countdown;
	case EWorldBuilderStatementKind::PlayMusic:
	case EWorldBuilderStatementKind::StopMusic: return Music;
	case EWorldBuilderStatementKind::BattleMusic: return BattleMusic;
	case EWorldBuilderStatementKind::PlayAmbience:
	case EWorldBuilderStatementKind::StopAmbience: return Ambience;
	case EWorldBuilderStatementKind::ChangeLight: return Light;
	case EWorldBuilderStatementKind::SetEndText: return EndText;
	case EWorldBuilderStatementKind::TurnLightsOn:
	case EWorldBuilderStatementKind::TurnLightsOff: return GetOfRegion(0);
	case EWorldBuilderStatementKind::ShowFog:
	case EWorldBuilderStatementKind::RemoveFog: return GetOfRegion(-1);
	// Two for each objective.
	case EWorldBuilderStatementKind::SetObjectiveTitle: return Count + Action.Objective * 2;
	case EWorldBuilderStatementKind::SetObjectiveDescription: return Count + Action.Objective * 2 + 1;
	default: return INDEX_NONE;
	}
}

void WorldBuilderTriggerEffects::ShowMark(const UWorld& World, const int32 Trigger, const int32 Action,
                                          const EWorldBuilderMarkIcon Icon, const TArray<int32>& Place)
{
	using namespace WorldBuilderTriggerEffectsPrivate;
	AFowManager* const Minimap = FRTS_Statics::GetFowManager(&World);
	if (not IsValid(Minimap))
	{
		return;
	}
	const FName Name(*FString::Printf(TEXT("CustomMapUnit_%d_%d"), Trigger, Action));
	if (Place.Num() != 2)
	{
		(void)Minimap->RemoveCustomMiniMapIcon(Name);
		return;
	}
	const FVector Location(Place[0], Place[1], 0.0);
	if (not Minimap->SetCustomMiniMapIconTransform(Name, Location, FRotator::ZeroRotator))
	{
		(void)Minimap->AddCustomMiniMapIcon(Name, GetGameIcon(Icon), Location, FRotator::ZeroRotator, FMinimapIconTextPayload());
	}
}

FWorldBuilderStatement WorldBuilderTriggerEffects::Fill(const FWorldBuilderStatement& Action, const FWorldBuilderShownAction& Shown)
{
	FWorldBuilderStatement Filled = Action.Numbers.IsEmpty() ? Action : WorldBuilderNumbers::FillResults(Action, Shown.Results);
	Filled.Text = WorldBuilderStatements::FillText(Action, Shown.Words);
	return Filled;
}

void WorldBuilderTriggerEffects::Show(UWorld& World, const UWorldBuilderTerrain& Terrain, const FWorldBuilderMission& Mission,
                                      const FWorldBuilderStatement& Action, const FWorldBuilderShownAction& Shown)
{
	using namespace WorldBuilderTriggerEffectsPrivate;
	UWorldBuilderMissionSubsystem* const Match = World.GetSubsystem<UWorldBuilderMissionSubsystem>();
	if (GetIsFilm(Action.Kind) && IsValid(Match))
	{
		Match->PlayFilm(Mission, Terrain, Action);
		return;
	}
	switch (Action.Kind)
	{
	case EKind::ShowMessage:
		ShowMessage(World, Action);
		return;
	case EKind::PlayLine:
		PlayLine(World, Action.Line);
		return;
	case EKind::StartObjective:
		MarkObjective(World, Mission, Action.Objective);
		return;
	case EKind::SetObjectiveTitle:
	case EKind::SetObjectiveDescription:
	case EKind::SetEndText:
	case EKind::LoseMatch:
		// UWorldBuilderMissionSubsystem and the list of a co-op match show these.
		return;
	default:
		break;
	}
	const bool bIsShown = GetIsShown(Action.Kind);
	if (not bIsShown || TryShowWithoutPlace(World, Action, Shown) || WorldBuilderAtmosphere::TryShow(World, Mission, Action, Shown))
	{
		return;
	}
	constexpr int32 NumbersOfPoint = 3;
	const bool bHasPoint = Shown.Numbers.Num() == NumbersOfPoint && WorldBuilderStatements::GetHasPlace(Action.Kind);
	const FWorldBuilderPoint* const Point = Mission.FindPoint(bHasPoint ? Shown.Numbers.Last() : Action.PointKey);
	if (bHasPoint && Point)
	{
		ShowAtPoint(World, Terrain, *Point, Action);
		return;
	}
	// On the host the match has put its own number there, which is below those of the map, or the key of a unit.
	const bool bIsOfMatch = not Point || WorldBuilderFields::GetIsOfMatch(EWorldBuilderField::Place, Action.PointKey)
		|| (Action.Place.Kind != EWorldBuilderPlaceKind::Point && WorldBuilderStatements::GetHasPlace(Action.Kind));
	if (bIsOfMatch && Action.Kind == EKind::UnmarkPlace)
	{
		RemoveMarksOf(World, Mission, Shown.Trigger);
		return;
	}
	constexpr int32 NumbersOfPlace = 2;
	if (bIsOfMatch && Shown.Numbers.Num() < NumbersOfPlace)
	{
		// The match did not know the place.
		return;
	}
	if (bIsOfMatch)
	{
		ShowAtPoint(World, Terrain, MakePointOfCause(Shown), Action);
		return;
	}
	ShowAtPoint(World, Terrain, *Point, Action);
}

ERTSResourceType WorldBuilderTriggerEffects::GetGameResource(const EWorldBuilderTriggerResource Resource)
{
	switch (Resource)
	{
	case EWorldBuilderTriggerResource::Metal: return ERTSResourceType::Resource_Metal;
	case EWorldBuilderTriggerResource::VehicleParts: return ERTSResourceType::Resource_VehicleParts;
	default: return ERTSResourceType::Resource_Radixite;
	}
}

int32 WorldBuilderTriggerEffects::GetResource(const UObject& WorldContext, const EWorldBuilderTriggerResource Resource,
                                              const uint8 Player)
{
	const UPlayerResourceManager* const Wallet = WorldBuilderTriggerEffectsPrivate::GetWallet(WorldContext, Player);
	return IsValid(Wallet) ? Wallet->GetResourceAmount(GetGameResource(Resource)) : 0;
}

bool WorldBuilderTriggerEffects::GetIsShortOfEnergy(const UObject& WorldContext, const uint8 Player)
{
	const UPlayerResourceManager* const Wallet = WorldBuilderTriggerEffectsPrivate::GetWallet(WorldContext, Player);
	return IsValid(Wallet) && Wallet->GetPlayerEnergySupply() < Wallet->GetPlayerEnergyDemand();
}

void WorldBuilderTriggerEffects::ChangeResource(const UObject& WorldContext, const EWorldBuilderTriggerResource Resource,
                                                const int32 Amount, const uint8 Player)
{
	UPlayerResourceManager* const Wallet = WorldBuilderTriggerEffectsPrivate::GetWallet(WorldContext, Player);
	if (not IsValid(Wallet))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not change resources, the player has no storage."));
		return;
	}
	const ERTSResourceType Type = GetGameResource(Resource);
	if (Amount >= 0)
	{
		// Whether all of it fits is up to the player.
		(void)Wallet->AddResource(Type, Amount);
		return;
	}
	const int32 Taken = FMath::Min(-Amount, Wallet->GetResourceAmount(Type));
	if (Taken > 0)
	{
		Wallet->SubtractResource(Type, Taken);
	}
}

void WorldBuilderTriggerEffects::RevealRegion(UWorld& World, const UWorldBuilderTerrain& Terrain,
                                              const FWorldBuilderPoint& Region, const float Seconds, const uint8 Player)
{
	constexpr double HeightCm = 200.0;
	const FVector Place(Region.Position, Terrain.GetGroundZ(FVector(Region.Position, 0.0)) + HeightCm);
	AGlobalAbilityVisionBubble* const Bubble = World.SpawnActor<AGlobalAbilityVisionBubble>(Place, FRotator::ZeroRotator);
	if (not IsValid(Bubble))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not reveal its region."));
		return;
	}
	Bubble->StartVision(WorldBuilderTriggerEffectsPrivate::GetOuterRadius(Region), Seconds, Player);
}
