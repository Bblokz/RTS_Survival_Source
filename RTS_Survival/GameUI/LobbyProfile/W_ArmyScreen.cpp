#include "W_ArmyScreen.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/Image.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Sound/SoundAttenuation.h"
#include "RTS_Survival/FactionSystem/FactionSelection/TeamColorPicker/FactionTeamColorPickerLayout.h"
#include "RTS_Survival/Game/UserSettings/LobbyProfile/RTSLobbyProfile.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"

#define LOCTEXT_NAMESPACE "RTSCoopLobby"

namespace RTSArmy
{
	constexpr auto FacePath =
		TEXT("/Game/RTS_Survival/Textures/GameUI/Skins/13_Frontstahl_Gunmetal/Slice/Instances/Coop/T_CoopFace_");
	constexpr float PictureRim = 3.f;
	// The vehicle stands a little below the middle of its square picture.
	constexpr float PictureCentre = 0.54f;
	const FLinearColor DarkPicture(0.34f, 0.34f, 0.34f, 1.f);

	FLinearColor PaletteColour(const uint8 Index)
	{
		const auto Colours = FactionTeamColorPickerLayout::GetTeamColorOptions();
		return Colours.IsValidIndex(Index) ? Colours[Index].Color : FLinearColor::Transparent;
	}

	// Ability texts explain every number; the list has room for what the ability does.
	static FText FirstSentence(const FText& Text)
	{
		const FString All = Text.ToString();
		for (int32 Index = 1; Index + 2 < All.Len(); ++Index)
		{
			// A capital after the stop, so "Sd.Kfz. 7" does not end a sentence.
			if (All[Index] == TEXT('.') && FChar::IsWhitespace(All[Index + 1]) && FChar::IsUpper(All[Index + 2]))
			{
				return FText::FromString(All.Left(Index + 1));
			}
		}
		return Text;
	}

	FText FactionName(const ERTSFaction Faction)
	{
		// The enum names carry the nation; both players are German here.
		FString Name = UEnum::GetDisplayValueAsText(Faction).ToString();
		Name.RemoveFromStart(TEXT("Ger "));
		return FText::FromString(Name);
	}

	FText DifficultyName(const ERTSGameDifficulty Difficulty)
	{
		return Difficulty == ERTSGameDifficulty::NewToRTS ? LOCTEXT("NewToRTS", "New to RTS")
			: StaticEnum<ERTSGameDifficulty>()->GetDisplayNameTextByValue(int64(Difficulty));
	}

	// The part of a texture that fills the shape without stretching it.
	static FSlateBrush Cover(FSlateBrush Brush, const FVector2D& Shape)
	{
		const auto* const Texture = Cast<UTexture2D>(Brush.GetResourceObject());
		if (not IsValid(Texture) || Texture->GetSizeX() <= 0 || Texture->GetSizeY() <= 0 || Shape.Y <= 0.f)
		{
			return Brush;
		}
		const float TextureAspect = float(Texture->GetSizeX()) / Texture->GetSizeY();
		const float Aspect = Shape.X / Shape.Y;
		const FVector2f Part(FMath::Min(1.f, Aspect / TextureAspect), FMath::Min(1.f, TextureAspect / Aspect));
		const FVector2f Start((1.f - Part.X) / 2.f, FMath::Clamp(PictureCentre - Part.Y / 2.f, 0.f, 1.f - Part.Y));
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.Tiling = ESlateBrushTileType::NoTile;
		Brush.SetUVRegion(FBox2f(Start, Start + Part));
		return Brush;
	}
}

void UW_ArmyScreen::LoadArmy()
{
	M_Catalogue.Load();
	for (int32 Value = int32(ERTSCommander::BalancedCommander); Value <= int32(ERTSCommander::SkyDropQuartermaster); ++Value)
	{
		const FString Name = StaticEnum<ERTSCommander>()->GetNameStringByValue(Value);
		M_Faces.Add(ERTSCommander(Value), LoadObject<UTexture2D>(nullptr,
			*FString::Printf(TEXT("%s%s.T_CoopFace_%s"), RTSArmy::FacePath, *Name, *Name)));
	}
	const double Started = FPlatformTime::Seconds();
	M_Commanders = CommanderSelectionData::BuildCommanderEntries(
		GetDefault<URTSGlobalAbilitySettings>()->GlobalAbilityDataAsset.LoadSynchronous());
	UE_LOG(LogTemp, Log, TEXT("RTS_COOP_LOBBY commander abilities loaded in %.2f s"), FPlatformTime::Seconds() - Started);
}

TArray<FRTSCoopOption> UW_ArmyScreen::ArmyOptions(const ERTSCoopButton Kind) const
{
	using EButton = ERTSCoopButton;
	TArray<FRTSCoopOption> Result;
	switch (Kind)
	{
	case EButton::SetFaction:
		for (const auto Faction : {ERTSFaction::GerBreakthroughDoctrine, ERTSFaction::GerStrikeDivision,
			ERTSFaction::GerItalianFaction})
		{
			Result.Add({int32(Faction), RTSArmy::FactionName(Faction)});
		}
		break;
	case EButton::SetCommander:
		for (const auto& Commander : M_Commanders)
		{
			auto& Option = Result.Add_GetRef({int32(Commander.Commander), Commander.Title, Commander.Description, {},
				M_Faces.FindRef(Commander.Commander).Get()});
			for (const auto& Ability : Commander.AbilitySlots)
			{
				Option.Details.Add({Ability.Title, RTSArmy::FirstSentence(Ability.Description), Ability.Icon.Get()});
			}
		}
		break;
	case EButton::SetSupport:
		Result.Add({int32(ERTSCard::Card_Train_Scavengers), LOCTEXT("Scavengers", "Scavengers")});
		Result.Add({int32(ERTSCard::Card_Train_JagerKar98), LOCTEXT("Jaeger", "J\u00E4ger Kar98k")});
		break;
	default:
		break;
	}
	return Result;
}

bool UW_ArmyScreen::TryChangeProfile(const ERTSCoopButton Action, const int32 Value)
{
	FRTSLobbyProfile Profile = RTSLobbyProfile::Get();
	switch (Action)
	{
	case ERTSCoopButton::SetColour: Profile.Palette = uint8(Value); break;
	case ERTSCoopButton::SetFaction: Profile.Faction = ERTSFaction(Value); break;
	case ERTSCoopButton::SetCommander: Profile.Commander = ERTSCommander(Value); break;
	case ERTSCoopButton::SetSupport: Profile.Support = ERTSCard(Value); break;
	default: return false;
	}
	StoreProfile(Profile);
	return true;
}

void UW_ArmyScreen::StoreProfile(const FRTSLobbyProfile& Profile) const
{
	RTSLobbyProfile::Save(Profile);
	auto* const Service = Lobby();
	if (Service && Service->State() == ERTSLobbyState::Lobby)
	{
		Service->SendProfile();
	}
}

UWidget* UW_ArmyScreen::MakePicture(const FTrainingOption& Unit, const EUnitVariant Variant, const FVector2D& Size,
	const bool bLit)
{
	using namespace RTSArmy;
	FSlateBrush Brush = Cover(M_Catalogue.Picture(Unit, Variant), Size);
	Brush.TintColor = FSlateColor(bLit ? FLinearColor::White : DarkPicture);
	auto* const Inset = WidgetTree->ConstructWidget<UBorder>();
	Inset->SetBrush(RTSSteel::EmptyBrush());
	Inset->SetPadding(FMargin(PictureRim));
	Inset->SetHorizontalAlignment(HAlign_Fill);
	Inset->SetVerticalAlignment(VAlign_Fill);
	// The lobby thumbnails are too small for the words; they stay an empty plate.
	constexpr float WordsFrom = 90.f;
	if (Brush.DrawAs == ESlateBrushDrawType::NoDrawType && Size.X < WordsFrom)
	{
		Inset->SetContent(nullptr);
	}
	else if (Brush.DrawAs == ESlateBrushDrawType::NoDrawType)
	{
		// DA_UnitVariants and the training table have nothing for this version.
		auto* const Missing = MakeText(LOCTEXT("NoPicture", "No picture"), RTSSteel::SmallSize, Muted());
		Missing->SetJustification(ETextJustify::Center);
		Inset->SetHorizontalAlignment(HAlign_Center);
		Inset->SetVerticalAlignment(VAlign_Center);
		Inset->SetContent(Missing);
	}
	else
	{
		Inset->SetContent(Parts().MakeImage(Brush));
	}
	return Parts().MakeLayers({Inset, Parts().MakeImage(RTSSteel::SliceBrush(M_Skin.IconFrame))}, Size);
}

UWidget* UW_ArmyScreen::MakeChangedUnits(const TArray<FUnitVariantSelection>& Changed, const uint8 Seat)
{
	constexpr int32 MaxThumbs = 8;
	constexpr float ThumbGap = 4.f;
	const FVector2D ThumbSize(56.f, 38.f);
	auto* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->AddChildToVerticalBox(MakeText(LOCTEXT("Variants", "UNIT VARIANTS"), RTSSteel::SmallSize, Muted()))
		->SetPadding(FMargin(0.f, 0.f, 0.f, ThumbGap));
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	const int32 Shown = FMath::Min(Changed.Num(), MaxThumbs);
	// The name carries the count for the lobby tests; the screen shows only the pictures.
	auto* const Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),
		*FString::Printf(TEXT("CoThumbs_S%d_N%d"), Seat, Changed.Num()));
	Box->SetHeightOverride(ThumbSize.Y);
	Box->SetClipping(EWidgetClipping::ClipToBounds);
	Box->SetContent(Line);
	Column->AddChildToVerticalBox(Box);
	for (int32 Index = 0; Index < Shown; ++Index)
	{
		constexpr bool bLit = true;
		Line->AddChildToHorizontalBox(MakePicture(Changed[Index].Unit, Changed[Index].Variant, ThumbSize, bLit))
			->SetPadding(FMargin(0.f, 0.f, ThumbGap, 0.f));
	}
	if (Changed.IsEmpty())
	{
		Line->AddChildToHorizontalBox(MakeText(LOCTEXT("AllStandard", "All standard"), RTSSteel::SmallSize, Bright()))
			->SetVerticalAlignment(VAlign_Center);
	}
	return Column;
}

#undef LOCTEXT_NAMESPACE
