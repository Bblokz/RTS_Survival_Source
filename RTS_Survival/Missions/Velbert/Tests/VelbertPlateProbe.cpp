// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertPlateProbe.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Components/RichTextBlock.h"
#include "Components/WidgetComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/MiniMap/FullMapView/TacticalMapMissionWidgetSubsystem.h"
#include "RTS_Survival/GameUI/MiniMap/FullMapView/W_FullMapView.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertMapPlate.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertScreenPart.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UObject/UObjectIterator.h"

namespace VelbertPlateProbePrivate
{
	struct FButtonWord
	{
		const TCHAR* Word;
		EVelbertPlateButton Button;
	};

	const FButtonWord ButtonWords[] = {
		{TEXT("blackout"), EVelbertPlateButton::Blackout}, {TEXT("lie"), EVelbertPlateButton::SwitchLie},
		{TEXT("dummy"), EVelbertPlateButton::RaiseDummy}, {TEXT("basket"), EVelbertPlateButton::Basket},
		{TEXT("bridge"), EVelbertPlateButton::MendBridge}
	};

	/** The classes of this mission lie in its folder and carry its name. */
	bool GetIsOfMission(const UObject& Widget)
	{
		return Widget.GetClass()->GetName().Contains(TEXT("Velbert"));
	}

	const UW_FullMapView* FindOpenMap(const UWorld& World)
	{
		for (TObjectIterator<UW_FullMapView> It; It; ++It)
		{
			if (It->GetWorld() == &World && It->IsInViewport() && It->IsVisible())
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** @return The mission's own widgets that lie over the battlefield; none is right. */
	FString ListInBattlefield(const UWorld& World)
	{
		FString Names;
		for (TObjectIterator<UUserWidget> It; It; ++It)
		{
			const bool bIsThere = It->GetWorld() == &World && It->IsInViewport() && GetIsOfMission(**It);
			Names += bIsThere ? It->GetClass()->GetName() + TEXT(",") : FString();
		}
		for (TObjectIterator<UWidgetComponent> It; It; ++It)
		{
			const UUserWidget* const Widget = It->GetWorld() == &World ? It->GetUserWidgetObject() : nullptr;
			Names += IsValid(Widget) && GetIsOfMission(*Widget) ? Widget->GetClass()->GetName() + TEXT(",") : FString();
		}
		return Names.IsEmpty() ? TEXT("none") : Names;
	}

	/** @return How many texts show the placeholder of the map key instead of the key; none is right. */
	int32 CountRawKeys(const UWorld& World)
	{
		int32 Count = 0;
		for (TObjectIterator<URichTextBlock> It; It; ++It)
		{
			Count += It->GetWorld() == &World && It->GetText().ToString().Contains(TEXT("{MapKey}")) ? 1 : 0;
		}
		return Count;
	}

	/** @return The key that the objective texts name, as the player reads it. */
	FString FindMapKey(const UWorld& World)
	{
		const FString Before = TEXT("tactical map (");
		for (TObjectIterator<URichTextBlock> It; It; ++It)
		{
			const FString Text = It->GetWorld() == &World ? It->GetText().ToString() : FString();
			const int32 Start = Text.Find(Before);
			if (Start != INDEX_NONE)
			{
				const FString Rest = Text.Mid(Start + Before.Len());
				return Rest.Left(Rest.Find(TEXT(")")));
			}
		}
		return TEXT("none");
	}

	/** @return The names on the tactical map, with the colour that tells the state of the place. */
	FString ListPlaces(const UWorld& World)
	{
		const UTacticalMapMissionWidgetSubsystem* const Map = UTacticalMapMissionWidgetSubsystem::Get(&World);
		FString Names;
		for (int32 Index = 0; IsValid(Map) && Index < Map->GetPlaceMarks().Num(); ++Index)
		{
			const FTacticalMapPlaceMark& Mark = Map->GetPlaceMarks()[Index];
			Names += Mark.Name.ToString() + TEXT(":") + Mark.Colour.ToFColorSRGB().ToHex().Left(6) + TEXT(",");
		}
		return Names.IsEmpty() ? TEXT("none") : Names;
	}

	const UVelbertMapPlate* GetPlate(const AVelbertDirector& Director)
	{
		const UVelbertScreenPart* const Screen = Director.GetScreen();
		const UVelbertMapPlate* const Plate = IsValid(Screen) ? Screen->GetPlate() : nullptr;
		return IsValid(Plate) ? Plate : nullptr;
	}

	/** @return What is wrong; empty when the button got the click. */
	FString ClickWithMouse(const UButton& Button)
	{
		const TSharedPtr<SWidget> Body = Button.GetCachedWidget();
		if (not Body.IsValid() || not FSlateApplication::IsInitialized())
		{
			return TEXT("the button is not on the screen");
		}
		FSlateApplication& Slate = FSlateApplication::Get();
		const FVector2D Middle(Button.GetCachedGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
		const FWidgetPath Under = Slate.LocateWindowUnderMouse(Middle, Slate.GetInteractiveTopLevelWindows());
		if (not Under.IsValid() || not Under.ContainsWidget(Body.Get()))
		{
			return FString::Printf(TEXT("at (%.0f, %.0f) the mouse meets %s"), Middle.X, Middle.Y,
			                       Under.IsValid() ? *Under.GetLastWidget()->ToString() : TEXT("nothing"));
		}
		const auto MakeEvent = [&Middle](const TSet<FKey>& Held, const FKey& Key)
		{
			return FPointerEvent(FSlateApplicationBase::CursorPointerIndex, Middle, Middle, Held, Key, 0.f, FModifierKeysState());
		};
		(void)Slate.ProcessMouseMoveEvent(MakeEvent({}, EKeys::Invalid));
		(void)Slate.ProcessMouseButtonDownEvent(nullptr, MakeEvent({EKeys::LeftMouseButton}, EKeys::LeftMouseButton));
		(void)Slate.ProcessMouseButtonUpEvent(MakeEvent({}, EKeys::LeftMouseButton));
		return FString();
	}

	/** @param Use Works the button. @return What is wrong, or what the panel says afterwards. */
	FString UseButton(const AVelbertDirector& Director, const EVelbertPlateButton Which, const TCHAR* const Word,
	                  const TFunctionRef<FString(const UButton&)> Use)
	{
		const UVelbertMapPlate* const Plate = GetPlate(Director);
		if (Plate == nullptr)
		{
			return FString::Printf(TEXT("%s FAILED: no panel"), Word);
		}
		const UButton* const Button = Plate->FindButton(Which);
		const FString Wrong = IsValid(Button) ? Use(*Button) : FString(TEXT("no button to press"));
		if (not Wrong.IsEmpty())
		{
			return FString::Printf(TEXT("%s FAILED: %s"), Word, *Wrong);
		}
		return FString::Printf(TEXT("%s button=%d reads %s"), Word, static_cast<int32>(Which), *Plate->ReadAloud());
	}
}

FString VelbertPlateProbe::Describe(const AVelbertDirector& Director)
{
	using namespace VelbertPlateProbePrivate;
	const UWorld& World = *Director.GetWorld();
	const UVelbertMapPlate* const Plate = GetPlate(Director);
	const UW_FullMapView* const Map = FindOpenMap(World);
	const bool bIsInMap = Map != nullptr && Plate != nullptr && Plate->GetParent() != nullptr;
	return FString::Printf(TEXT("places=%s battlefield=%s map=%d plate_in_map=%d raw_keys=%d key=%s reads %s"),
	                       *ListPlaces(World), *ListInBattlefield(World), Map != nullptr ? 1 : 0, bIsInMap ? 1 : 0, CountRawKeys(World),
	                       *FindMapKey(World), Plate ? *Plate->ReadAloud() : TEXT("nothing"));
}

FString VelbertPlateProbe::ToggleMap(const AVelbertDirector& Director)
{
	const ACPPController* const Viewer = FRTS_Statics::GetRTSController(&Director);
	UMainGameUI* const Hud = IsValid(Viewer) ? Viewer->GetMainMenuUI() : nullptr;
	if (not IsValid(Hud))
	{
		return TEXT("No HUD");
	}
	if (VelbertPlateProbePrivate::FindOpenMap(*Director.GetWorld()) != nullptr)
	{
		Hud->CloseFullMapView();
		return TEXT("Tactical map closed");
	}
	Hud->OpenFullMapView();
	return TEXT("Tactical map opened");
}

bool VelbertPlateProbe::TryParse(const FString& Word, EVelbertPlateButton& OutButton)
{
	for (const VelbertPlateProbePrivate::FButtonWord& Row : VelbertPlateProbePrivate::ButtonWords)
	{
		if (Word.Equals(Row.Word, ESearchCase::IgnoreCase))
		{
			OutButton = Row.Button;
			return true;
		}
	}
	return false;
}

FString VelbertPlateProbe::Press(const AVelbertDirector& Director, const EVelbertPlateButton Button)
{
	return VelbertPlateProbePrivate::UseButton(Director, Button, TEXT("press"), [](const UButton& Found)
	{
		Found.OnClicked.Broadcast();
		return FString();
	});
}

FString VelbertPlateProbe::Click(const AVelbertDirector& Director, const EVelbertPlateButton Button)
{
	return VelbertPlateProbePrivate::UseButton(Director, Button, TEXT("click"), &VelbertPlateProbePrivate::ClickWithMouse);
}
