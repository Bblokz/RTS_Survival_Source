// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../RTSCoopLobby.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/VerticalBox.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"
#include "Blueprint/WidgetTree.h"
#include "Components/VerticalBoxSlot.h"
#include "W_CoopLobby.h"

#define LOCTEXT_NAMESPACE "RTSCoopLobby"

namespace RTSCoopLobbyCustomMaps
{
	constexpr int32 BerlinOption = 0;
	constexpr float ChoiceWidth = 300.f;
	constexpr float DifficultyWidth = 170.f;
	constexpr float ChoiceGap = 12.f;
	// Leaves room under the picture for the choice and three lines about the map.
	constexpr float PictureSizeWithChoice = 376.f;
}

bool UW_CoopLobby::LoadCustomMaps()
{
	M_CustomMaps = M_Seat == RTSLobby::Host ? FRTSCoopCustomMapSource::GetMaps() : TArray<FRTSCoopCustomMap>();
	return not M_CustomMaps.IsEmpty() || M_View.Setup.Shared.Map == ERTSCoopMap::Custom;
}

float UW_CoopLobby::GetPictureSize(const bool bHasMapChoice) const
{
	return bHasMapChoice ? RTSCoopLobbyCustomMaps::PictureSizeWithChoice : RTSSteel::MapPictureSize;
}

UWidget* UW_CoopLobby::MakeCustomPreview()
{
	const FRTSCoopShared& Shared = M_View.Setup.Shared;
	const FRTSCoopCustomMapSource& Source = FRTSCoopCustomMapSource::Get();
	if (Shared.Map != ERTSCoopMap::Custom || not Shared.Installed() || not Source.MakePicture)
	{
		return nullptr;
	}
	if (not (M_CustomPreviewMap == Shared.Custom))
	{
		M_CustomPreviewMap = Shared.Custom;
		M_CustomPreview.SetResourceObject(Source.MakePicture(Shared.Custom));
	}
	if (not IsValid(M_CustomPreview.GetResourceObject()))
	{
		return nullptr;
	}
	auto* const Image = WidgetTree->ConstructWidget<UImage>();
	Image->SetBrush(M_CustomPreview);
	return Shared.IsSkirmish() ? MarkStarts(*Image) : Image;
}

void UW_CoopLobby::AddMapChoice(UVerticalBox& Body)
{
	using namespace RTSCoopLobbyCustomMaps;
	const bool bEditable = M_Seat == RTSLobby::Host && not M_View.bLocked;
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	AddSetting(*Line, LOCTEXT("MapChoice", "MAP"), ERTSCoopButton::SetMap, 0, bEditable, ChoiceWidth);
	if (M_View.Setup.Shared.IsSkirmish())
	{
		AddSetting(*Line, LOCTEXT("MatchDifficulty", "DIFFICULTY"), ERTSCoopButton::SetDifficulty, 0, bEditable, DifficultyWidth);
	}
	Body.AddChildToVerticalBox(Line)->SetPadding(FMargin(ChoiceGap, ChoiceGap, 0.f, 0.f));
}

TArray<FRTSCoopOption> UW_CoopLobby::MapOptions() const
{
	using namespace RTSCoopLobbyCustomMaps;
	TArray<FRTSCoopOption> Result;
	Result.Add({BerlinOption, LOCTEXT("Berlin", "Berlin")});
	for (int32 Index = 0; Index < M_CustomMaps.Num(); ++Index)
	{
		Result.Add({BerlinOption + 1 + Index, FText::FromString(M_CustomMaps[Index].Name),
			M_CustomMaps[Index].bIsSkirmish
				? FText::Format(LOCTEXT("SkirmishKind", "Skirmish map for {0} players."), M_CustomMaps[Index].StartCount)
				: LOCTEXT("CoopKind", "Co-op map: both of you against its enemy.")});
	}
	if (ChosenMap() == Result.Num())
	{
		// The guest knows only the chosen map; the host may have deleted its file since.
		Result.Add({Result.Num(), FText::FromString(M_View.Setup.Shared.Custom.Name)});
	}
	return Result;
}

int32 UW_CoopLobby::ChosenMap() const
{
	using namespace RTSCoopLobbyCustomMaps;
	const auto& Shared = M_View.Setup.Shared;
	if (Shared.Map != ERTSCoopMap::Custom)
	{
		return BerlinOption;
	}
	const int32 Index = M_CustomMaps.Find(Shared.Custom);
	return BerlinOption + 1 + (Index == INDEX_NONE ? M_CustomMaps.Num() : Index);
}

void UW_CoopLobby::ChooseMap(const int32 Value, FRTSCoopShared& Shared) const
{
	// A skirmish has no use for the enemy's colour, so a player may have picked it meanwhile; the enemy then takes its camo.
	const bool bIsEnemyColourTaken = Shared.EnemyPalette == M_View.Setup.Host.Choices.Palette
		|| Shared.EnemyPalette == M_View.Setup.Guest.Choices.Palette;
	Shared.EnemyPalette = bIsEnemyColourTaken ? 0 : Shared.EnemyPalette;
	const int32 Index = Value - RTSCoopLobbyCustomMaps::BerlinOption - 1;
	if (M_CustomMaps.IsValidIndex(Index))
	{
		Shared.Map = ERTSCoopMap::Custom;
		Shared.Custom = M_CustomMaps[Index];
		Shared.Skirmish = FRTSCoopSkirmish::MakeFor(Shared.Custom.StartCount);
		return;
	}
	Shared.Map = ERTSCoopMap::Berlin;
	Shared.Custom = FRTSCoopCustomMap();
}

FText UW_CoopLobby::AboutMap() const
{
	const auto& Shared = M_View.Setup.Shared;
	if (Shared.Map != ERTSCoopMap::Custom)
	{
		return LOCTEXT("BerlinAbout", "Two commanders, two bases, one Soviet army. The match is lost "
			"if either headquarters falls.");
	}
	if (Shared.Installed() && Shared.IsSkirmish())
	{
		return LOCTEXT("SkirmishAbout", "A skirmish map. The host sets teams, starts and AI players. The last team "
			"with a headquarters, factory or truck wins.");
	}
	if (not Shared.Installed() && M_Seat == RTSLobby::Host)
	{
		return LOCTEXT("CustomChanged", "The file of this map was changed or removed on this PC. Choose the map again.");
	}
	return Shared.Installed()
		? LOCTEXT("CustomAbout", "A map made in the world builder. The match is lost when either headquarters falls.")
		: LOCTEXT("CustomMissing", "This PC does not have the same version of this map. Copy the host's map file to "
			"Saved/CustomMaps and join again.");
}

#undef LOCTEXT_NAMESPACE
