// Copyright (C) Bas Blokzijl - All rights reserved.

// The triggers panel of UW_WorldBuilder.

#include "W_WorldBuilder.h"

#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/GameUI/Portrait/PortraitWidget/W_Portrait.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Slate/SlateBrushAsset.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderTimeTexts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerPanels"

namespace WorldBuilderTriggerPanelsPrivate
{
	constexpr float MostMinutes = 30.f;
	constexpr float PortraitHeight = 96.f;
	constexpr float MessageHeight = 112.f;
	constexpr float SpeakerGap = 10.f;
	constexpr int32 ButtonsPerRow = 2;
	const TCHAR* const PortraitWidgetPath =
		TEXT("/Game/RTS_Survival/Blueprints/GameUI/Announcer/W_BP_Portrait.W_BP_Portrait_C");

	/** @return The portrait of the game's interface, which knows every speaker; the class default object. */
	const UW_Portrait* GetPortraits()
	{
		const UClass* const PortraitClass = LoadClass<UW_Portrait>(nullptr, PortraitWidgetPath);
		return PortraitClass ? PortraitClass->GetDefaultObject<UW_Portrait>() : nullptr;
	}

	/** @return The speaker some steps further in the list, around its ends; only those with a picture. */
	ERTSPortraitTypes GetNextSpeaker(const UW_Portrait& Portraits, const ERTSPortraitTypes Speaker, const int32 Step)
	{
		const int32 Count = static_cast<int32>(ERTSPortraitTypes::SovietSturmovikPilot);
		int32 Index = static_cast<int32>(Speaker) - 1;
		for (int32 Tried = 0; Tried < Count; ++Tried)
		{
			Index = (Index + Step + Count) % Count;
			const ERTSPortraitTypes Next = static_cast<ERTSPortraitTypes>(Index + 1);
			if (not Portraits.GetPortraitBrush(Next).IsNull())
			{
				return Next;
			}
		}
		return Speaker;
	}

	FText GetCauseName(const EWorldBuilderTriggerCause Cause)
	{
		switch (Cause)
		{
		case EWorldBuilderTriggerCause::EnterRegion: return LOCTEXT("CauseRegion", "Region entered");
		case EWorldBuilderTriggerCause::Destroyed: return LOCTEXT("CauseDestroyed", "Target destroyed");
		case EWorldBuilderTriggerCause::ObjectiveDone: return LOCTEXT("CauseObjective", "Objective done");
		default: return LOCTEXT("CauseTime", "Time passed");
		}
	}
}

FText UW_WorldBuilder::GetTargetName(const int32 Key) const
{
	const FWorldBuilderObject* const Object = M_Editor->GetDocument()->FindObject(Key);
	const FWorldBuilderCatalogEntry* const Entry = Object ? M_Editor->GetCatalog()->FindEntry(Object->CatalogId) : nullptr;
	return Entry ? Entry->DisplayName : GetGroupName(Key);
}

FText UW_WorldBuilder::GetTriggerName(const FWorldBuilderTrigger& Trigger) const
{
	const FText Open = LOCTEXT("NotChosen", "...");
	switch (Trigger.Cause)
	{
	case EWorldBuilderTriggerCause::EnterRegion:
		return FText::Format(LOCTEXT("NameRegion", "{0} is entered"), Trigger.PointKey == INDEX_NONE ? Open : GetPointName(Trigger.PointKey));
	case EWorldBuilderTriggerCause::Destroyed:
		return FText::Format(LOCTEXT("NameDestroyed", "{0} is destroyed"),
		                     Trigger.TargetKey == INDEX_NONE ? Open : GetTargetName(Trigger.TargetKey));
	case EWorldBuilderTriggerCause::ObjectiveDone:
		return FText::Format(LOCTEXT("NameObjective", "Objective {0} is done"),
		                     Trigger.Objective == INDEX_NONE ? Open : FText::AsNumber(Trigger.Objective + 1));
	default:
		return FText::Format(LOCTEXT("NameTime", "After {0}"), WorldBuilderTimeTexts::FormatMinutes(Trigger.Minutes));
	}
}

void UW_WorldBuilder::BuildTriggersPanel(UPanelWidget& Body)
{
	const TArray<FWorldBuilderTrigger>& Triggers = M_Editor->GetDocument()->Mission.Triggers;
	const int32 Selected = M_Editor->GetMission().GetSelectedTrigger();
	M_PanelNote->SetText(FText::Format(LOCTEXT("TriggerCount", "{0} / {1}"), Triggers.Num(), WorldBuilderTriggerLimits::MaxTriggers));
	Parts().AddNote(Body, LOCTEXT("TriggersNote", "When something happens in the match, something else follows. Each trigger works once."));
	for (int32 Index = 0; Index < Triggers.Num(); ++Index)
	{
		const FText Label = FText::Format(LOCTEXT("TriggerLine", "{0}. {1}"), Index + 1, GetTriggerName(Triggers[Index]));
		Parts().AddButtonRow(Body, {Parts().MakeButton(Label, Index == Selected, [this, Index]
		{
			M_Editor->GetMission().FinishEdit();
			M_Editor->GetMission().SelectTrigger(Index);
			bM_NeedsRefresh = true;
		})});
	}
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("AddTrigger", "Add a trigger"), false, [this]
	{
		M_Editor->GetMission().FinishEdit();
		M_Editor->GetMission().AddTrigger();
	})});
	if (not Triggers.IsValidIndex(Selected))
	{
		return;
	}
	const FWorldBuilderTrigger& Trigger = Triggers[Selected];
	AddTriggerCause(Body, Trigger);
	AddTriggerMessage(Body, Trigger);
	AddTriggerForces(Body, Trigger);
	AddTriggerObjective(Body, Trigger);
	AddTriggerReveal(Body, Trigger);
	AddTriggerResources(Body, Trigger);
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("RemoveTrigger", "Remove this trigger"), false, [this, Selected]
	{
		M_Editor->GetMission().FinishEdit();
		M_Editor->GetMission().RemoveTrigger(Selected);
	})});
}

void UW_WorldBuilder::AddTriggerCause(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger)
{
	using namespace WorldBuilderTriggerPanelsPrivate;
	Parts().AddHeading(Body, LOCTEXT("When", "When"));
	const auto MakeCause = [this, &Trigger](const EWorldBuilderTriggerCause Cause)
	{
		return Parts().MakeButton(GetCauseName(Cause), Trigger.Cause == Cause, [this, Cause]
		{
			M_Editor->GetMission().SetTriggerCause(Cause);
		});
	};
	Parts().AddButtonRow(Body, {MakeCause(EWorldBuilderTriggerCause::Time), MakeCause(EWorldBuilderTriggerCause::EnterRegion)});
	Parts().AddButtonRow(Body, {MakeCause(EWorldBuilderTriggerCause::Destroyed), MakeCause(EWorldBuilderTriggerCause::ObjectiveDone)});
	switch (Trigger.Cause)
	{
	case EWorldBuilderTriggerCause::EnterRegion:
		Parts().AddNote(Body, LOCTEXT("RegionNote", "Happens as soon as a squad or vehicle of the player is in the region."));
		AddRegionChoice(Body, Trigger.PointKey, [this](const int32 Key)
		{
			EditTrigger([Key](FWorldBuilderTrigger& Changed) { Changed.PointKey = Key; });
		});
		break;
	case EWorldBuilderTriggerCause::Destroyed:
		Parts().AddNote(Body, Trigger.TargetKey == INDEX_NONE
			                      ? LOCTEXT("PickTarget", "Click an enemy building, guard or patrol on the map.")
			                      : FText::Format(LOCTEXT("PickedTarget", "Happens when nothing is left of {0}. Click another target on "
			                                              "the map to change it."), GetTargetName(Trigger.TargetKey)));
		break;
	case EWorldBuilderTriggerCause::ObjectiveDone:
		AddObjectiveChoice(Body, Trigger.Objective, &FWorldBuilderTrigger::Objective);
		break;
	default:
		Parts().AddSlider(Body, {LOCTEXT("After", "After the start of the match"), 0.f, MostMinutes, Trigger.Minutes,
			[](const float Value) { return WorldBuilderTimeTexts::FormatMinutes(WorldBuilderTimeTexts::RoundMinutes(Value)); },
			[this](const float Value, const bool bIsFinal)
			{
				EditTrigger([Value](FWorldBuilderTrigger& Changed) { Changed.Minutes = WorldBuilderTimeTexts::RoundMinutes(Value); }, bIsFinal);
			}});
		break;
	}
}

void UW_WorldBuilder::EditTrigger(const TFunctionRef<void(FWorldBuilderTrigger&)> Change, const bool bIsFinal)
{
	M_Editor->GetMission().EditTrigger(LOCTEXT("TriggerEdit", "Change trigger"), Change, bIsFinal);
}

void UW_WorldBuilder::AddRegionChoice(UPanelWidget& Body, const int32 ChosenKey, TFunction<void(int32)> Choose)
{
	const bool bHasRegions = M_Editor->GetDocument()->Mission.Points.ContainsByPredicate([](const FWorldBuilderPoint& Point)
	{
		return Point.GetIsRegion();
	});
	if (not bHasRegions)
	{
		Parts().AddNote(Body, LOCTEXT("NoRegions", "This map has no regions yet. Place a circle or a box with Points (7) in the bar above."));
		return;
	}
	constexpr bool bOnlyRegions = true;
	AddPointButtons(Body, ChosenKey, MoveTemp(Choose), bOnlyRegions);
}

void UW_WorldBuilder::AddObjectiveChoice(UPanelWidget& Body, const int32 Chosen, int32 FWorldBuilderTrigger::* const Field)
{
	const TArray<FWorldBuilderObjective>& Objectives = M_Editor->GetDocument()->Mission.Objectives;
	if (Objectives.IsEmpty())
	{
		Parts().AddNote(Body, LOCTEXT("NoObjectives", "This map has no objectives yet. Add them with Objectives (9) in the bar above."));
	}
	for (int32 Index = 0; Index < Objectives.Num(); ++Index)
	{
		const FText Label = FText::Format(LOCTEXT("ObjectiveLine", "{0}. {1}"), Index + 1, FText::FromString(Objectives[Index].Title));
		Parts().AddButtonRow(Body, {Parts().MakeButton(Label, Index == Chosen, [this, Index, Chosen, Field]
		{
			EditTrigger([Index, Chosen, Field](FWorldBuilderTrigger& Changed) { Changed.*Field = Index == Chosen ? INDEX_NONE : Index; });
		})});
	}
}

void UW_WorldBuilder::AddTriggerMessage(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger)
{
	using namespace WorldBuilderTriggerPanelsPrivate;
	Parts().AddHeading(Body, LOCTEXT("Message", "Then: show a message"));
	AddSpeakerRow(Body, Trigger.Speaker);
	UWorldBuilderTextArea* const Area = Parts().MakeTextArea(FText::FromString(Trigger.Message),
	                                                         LOCTEXT("MessageHint", "What the portrait says. Leave empty for no message."));
	Area->InitAction(WorldBuilderTriggerLimits::MaxMessageLength, [this](const FText& Text)
	{
		constexpr bool bIsFinal = false;
		EditTrigger([&Text](FWorldBuilderTrigger& Changed) { Changed.Message = Text.ToString(); }, bIsFinal);
	}, [this] { M_Editor->GetMission().FinishEdit(); });
	constexpr float WholeWidth = 0.f;
	Parts().AddSpaced(Body, *Parts().MakeSized(*Area, WholeWidth, MessageHeight), RTSSteel::SectionGap);
}

void UW_WorldBuilder::AddSpeakerRow(UPanelWidget& Body, const ERTSPortraitTypes Speaker)
{
	using namespace WorldBuilderTriggerPanelsPrivate;
	const UW_Portrait* const Portraits = GetPortraits();
	if (not IsValid(Portraits))
	{
		RTSFunctionLibrary::ReportError(TEXT("World builder: the portraits of the game could not be loaded."));
		return;
	}
	const auto Step = [this, Speaker, Portraits](const int32 Way)
	{
		return [this, Next = GetNextSpeaker(*Portraits, Speaker, Way)]
		{
			M_Editor->GetMission().FinishEdit();
			EditTrigger([Next](FWorldBuilderTrigger& Changed) { Changed.Speaker = Next; });
		};
	};
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	const auto Add = [Row](UWidget& Child)
	{
		UHorizontalBoxSlot* const ChildSlot = Row->AddChildToHorizontalBox(&Child);
		ChildSlot->SetVerticalAlignment(VAlign_Center);
		ChildSlot->SetPadding(FMargin(0.f, 0.f, SpeakerGap, 0.f));
		return ChildSlot;
	};
	Add(*Parts().MakeSignButton(LOCTEXT("PreviousSign", "<"), LOCTEXT("PreviousSpeaker", "Previous speaker"), Step(-1)));
	if (const USlateBrushAsset* const Picture = Portraits->GetPortraitBrush(Speaker).LoadSynchronous())
	{
		const FVector2D Size(Picture->Brush.ImageSize);
		const float Aspect = Size.Y > 0.0 ? static_cast<float>(Size.X / Size.Y) : 1.f;
		Add(*Parts().MakeSized(*Parts().Steel().MakeImage(Picture->Brush), PortraitHeight * Aspect, PortraitHeight));
	}
	UTextBlock* const Name = Parts().Steel().MakeText(Portraits->GetNameOfSpeaker(Speaker), RTSSteel::ValueSize, M_Skin.Bright(), true);
	Name->SetAutoWrapText(true);
	Add(*Name)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Add(*Parts().MakeSignButton(LOCTEXT("NextSign", ">"), LOCTEXT("NextSpeaker", "Next speaker"), Step(1)));
	Parts().AddSpaced(Body, *Row, RTSSteel::SectionGap);
}

void UW_WorldBuilder::AddTriggerForces(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger)
{
	using namespace WorldBuilderTriggerPanelsPrivate;
	Parts().AddHeading(Body, LOCTEXT("Forces", "Then: send enemy forces"));
	TArray<UWorldBuilderButton*> Row;
	int32 Count = 0;
	for (const FWorldBuilderGroup& Group : M_Editor->GetDocument()->Mission.Groups)
	{
		if (not Group.GetHasTiming())
		{
			continue;
		}
		++Count;
		const int32 Key = Group.Key;
		Row.Add(Parts().MakeButton(GetGroupName(Key), Trigger.Forces.Contains(Key), [this, Key]
		{
			M_Editor->GetMission().ToggleTriggerForce(Key);
		}));
		if (Row.Num() == ButtonsPerRow)
		{
			Parts().AddButtonRow(Body, Row);
			Row.Reset();
		}
	}
	if (not Row.IsEmpty())
	{
		Parts().AddButtonRow(Body, Row);
	}
	Parts().AddNote(Body, Count == 0
		                      ? LOCTEXT("NoForces", "This map has no attack waves or air drops yet. Place them with Enemy (8) in the bar above.")
		                      : LOCTEXT("ForcesNote", "A chosen force waits for this trigger instead of the start of the match."));
}

void UW_WorldBuilder::AddTriggerObjective(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger)
{
	Parts().AddHeading(Body, LOCTEXT("StartObjective", "Then: start an objective"));
	AddObjectiveChoice(Body, Trigger.StartedObjective, &FWorldBuilderTrigger::StartedObjective);
	if (Trigger.StartedObjective != INDEX_NONE)
	{
		Parts().AddNote(Body, LOCTEXT("StartObjectiveNote", "The player does not see this objective before the trigger, and still has to "
		                              "complete it to win."));
	}
}

void UW_WorldBuilder::AddTriggerReveal(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger)
{
	Parts().AddHeading(Body, LOCTEXT("Reveal", "Then: reveal a region"));
	const int32 Chosen = Trigger.RevealedKey;
	AddRegionChoice(Body, Chosen, [this, Chosen](const int32 Key)
	{
		EditTrigger([Key, Chosen](FWorldBuilderTrigger& Changed) { Changed.RevealedKey = Key == Chosen ? INDEX_NONE : Key; });
	});
	Parts().AddNote(Body, LOCTEXT("RevealNote", "The player sees everything in it for one minute."));
}

void UW_WorldBuilder::AddTriggerResources(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger)
{
	Parts().AddHeading(Body, LOCTEXT("Give", "Then: give resources"));
	constexpr float Step = 50.f;
	const auto Round = [](const float Value) { return FMath::RoundToInt32(Value / Step) * static_cast<int32>(Step); };
	const auto AddAmount = [&](const FText& Label, int32 FWorldBuilderTrigger::* const Amount)
	{
		Parts().AddSlider(Body, {Label, 0.f, static_cast<float>(WorldBuilderTriggerLimits::MaxResource), static_cast<float>(Trigger.*Amount),
			[Round](const float Value) { return FText::AsNumber(Round(Value)); },
			[this, Round, Amount](const float Value, const bool bIsFinal)
			{
				EditTrigger([Value, Round, Amount](FWorldBuilderTrigger& Changed) { Changed.*Amount = Round(Value); }, bIsFinal);
			}});
	};
	AddAmount(LOCTEXT("Radixite", "Radixite"), &FWorldBuilderTrigger::Radixite);
	AddAmount(LOCTEXT("Metal", "Metal"), &FWorldBuilderTrigger::Metal);
	AddAmount(LOCTEXT("VehicleParts", "Vehicle parts"), &FWorldBuilderTrigger::VehicleParts);
	Parts().AddNote(Body, M_Editor->GetDocument()->Header.Type == EWorldBuilderMapType::Coop
		                      ? LOCTEXT("GiveCoop", "Both players get this much. What does not fit in their storage is lost.")
		                      : LOCTEXT("GiveNote", "What does not fit in the player's storage is lost."));
}

#undef LOCTEXT_NAMESPACE
