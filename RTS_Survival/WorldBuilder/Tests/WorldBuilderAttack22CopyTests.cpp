// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on copies and templates: where Ctrl + D puts them, copies that go to another map one after the other, and templates that are
// added while a trigger is chosen.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLamp.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderCopyPlace.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFogEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderLampEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerClipboard.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerTemplates.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack22CopyPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using ETemplate = EWorldBuilderTriggerTemplate;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Copies = 4;
	constexpr int32 First = 1;
	constexpr int32 Second = 2;
	constexpr int32 CountId = 1;

	/** @return The smallest distance between two of the places. */
	double GetClosest(const TArray<FVector2D>& Places)
	{
		double Closest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Places.Num(); ++Index)
		{
			for (int32 Other = 0; Other < Index; ++Other)
			{
				Closest = FMath::Min(Closest, FVector2D::Distance(Places[Index], Places[Other]));
			}
		}
		return Closest;
	}

	template <typename ElementType>
	TArray<FVector2D> ListPlaces(const TArray<ElementType>& Things)
	{
		TArray<FVector2D> Places;
		for (const ElementType& Thing : Things)
		{
			Places.Add(Thing.Position);
		}
		return Places;
	}

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		return Map;
	}

	/** Presses Ctrl + D some times on a square of fog; each copy is chosen when it is there. */
	TArray<FVector2D> DuplicateFog(const FVector2D& Place)
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		FWorldBuilderFog& Square = Map->Fog.AddDefaulted_GetRef();
		Square.Key = Map->TakeKey();
		Square.Position = Place;
		const int32 Key = Square.Key;
		FWorldBuilderFogEditor Editor;
		Editor.Begin(*Map, [](FWorldBuilderEdit&&) {}, [] {});
		Editor.Select(Key);
		for (int32 Copy = 0; Copy < Copies; ++Copy)
		{
			Editor.DuplicateSelected();
		}
		return ListPlaces(Map->Fog);
	}

	TArray<FVector2D> DuplicateLamp(const FVector2D& Place)
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		FWorldBuilderLamp& Lamp = Map->Lamps.AddDefaulted_GetRef();
		Lamp.Key = Map->TakeKey();
		Lamp.Position = Place;
		const int32 Key = Lamp.Key;
		FWorldBuilderLampEditor Editor;
		Editor.Begin(*Map, [](const FVector2D&) { return 0.0; }, [](FWorldBuilderEdit&&) {}, [] {});
		Editor.Select(Key);
		for (int32 Copy = 0; Copy < Copies; ++Copy)
		{
			Editor.DuplicateSelected();
		}
		return ListPlaces(Map->Lamps);
	}

	/** The same for an object, with the function that the editor asks and the distance that it uses. */
	TArray<FVector2D> DuplicateObject(const FVector2D& Place, const double HalfCm)
	{
		constexpr double OffsetCm = 400.0;
		TArray<FVector2D> Places = {Place};
		for (int32 Copy = 0; Copy < Copies; ++Copy)
		{
			const FVector2D Chosen = Places.Last();
			const auto GetIsTaken = [&Places, &Chosen](const FVector2D& Offset)
			{
				return Places.ContainsByPredicate([Place = Chosen + Offset](const FVector2D& Each)
				{
					return FVector2D::Distance(Each, Place) <= WorldBuilderCopyPlace::SeenApartCm;
				});
			};
			Places.Add(Chosen + WorldBuilderCopyPlace::FindFreeBeside(FBox2D(Chosen, Chosen), OffsetCm, HalfCm, GetIsTaken));
		}
		return Places;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22CornerTest, "RTS.WorldBuilder.Attack22.DuplicateAgainNearTheCorner",
	WorldBuilderAttack22CopyPrivate::Flags)

/**
 * Ctrl + D four times near the north-east corner. "A copy beside the selected one": the second copy may not land on the first thing,
 * where nobody sees that there are two.
 */
bool FWorldBuilderAttack22CornerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22CopyPrivate;
	constexpr double SeenApartCm = 50.0;
	constexpr double FromEdgeCm = 200.0;
	const double Half = MakeMap()->Header.GetHalfExtentCm();
	const TPair<const TCHAR*, FVector2D> Places[] = {
		{TEXT("in the middle"), FVector2D::ZeroVector},
		{TEXT("in the north"), FVector2D(Half - FromEdgeCm, 0.0)},
		{TEXT("near the north-east corner"), FVector2D(Half - FromEdgeCm, Half - FromEdgeCm)}
	};
	for (const TPair<const TCHAR*, FVector2D>& Place : Places)
	{
		const TPair<const TCHAR*, TArray<FVector2D>> Kinds[] = {
			{TEXT("objects"), DuplicateObject(Place.Value, Half)},
			{TEXT("squares of fog"), DuplicateFog(Place.Value)},
			{TEXT("lights"), DuplicateLamp(Place.Value)}
		};
		for (const TPair<const TCHAR*, TArray<FVector2D>>& Kind : Kinds)
		{
			const FString Name = FString::Printf(TEXT("Ctrl + D %d times on %s %s"), Copies, Kind.Key, Place.Key);
			TestEqual(Name + TEXT(": how many there are"), Kind.Value.Num(), Copies + 1);
			const double Closest = GetClosest(Kind.Value);
			TestTrue(FString::Printf(TEXT("%s: the two closest lie %.0f cm apart, expected more than %.0f"), *Name, Closest, SeenApartCm),
			         Closest > SeenApartCm);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22CounterTest, "RTS.WorldBuilder.Attack22.PasteTwoTriggersOfOneCounter",
	WorldBuilderAttack22CopyPrivate::Flags)

/**
 * One trigger adds to the variable Points and another one shows it. The player copies both to another map, one after the other. There
 * the name Points is taken by a yes/no variable. Both pasted triggers still have to use one and the same number.
 */
bool FWorldBuilderAttack22CounterTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22CopyPrivate;
	const TSharedRef<FWorldBuilderDocument> From = MakeMap();
	From->Mission.Variables = {{CountId, TEXT("Points"), EWorldBuilderVariableType::Number, 0}};
	From->Mission.Triggers = {
		MakeTrigger(First, {}, {MakeStatement(EKind::ChangeVariable, CountId)}),
		MakeTrigger(Second, {}, {MakeStatement(EKind::SetVariable, CountId)})
	};
	for (const bool bIsNameTaken : {false, true})
	{
		const TSharedRef<FWorldBuilderDocument> To = MakeMap();
		if (bIsNameTaken)
		{
			To->Mission.Variables = {{CountId, TEXT("Points"), EWorldBuilderVariableType::YesNo, 0}};
		}
		const int32 Before = To->Mission.Variables.Num();
		FWorldBuilderTriggerClipboard Clipboard;
		TArray<int32> Used;
		for (const FWorldBuilderTrigger& Trigger : From->Mission.Triggers)
		{
			Clipboard.EnterMap(From);
			Clipboard.Take(Trigger, From->Mission);
			Clipboard.EnterMap(To);
			FWorldBuilderTrigger Pasted = Clipboard.GetTrigger().GetValue();
			To->Mission.Variables.Append(Clipboard.FitVariables(To->Mission.Variables, Pasted));
			Used.Add(Pasted.Actions[0].VariableId);
		}
		const FString Name = bIsNameTaken ? TEXT("The name Points is taken") : TEXT("The name Points is free");
		TestEqual(Name + TEXT(": variables that two pasted triggers about one variable add"), To->Mission.Variables.Num() - Before, 1);
		TestEqual(Name + TEXT(": the second trigger uses the variable of the first"), Used[1], Used[0]);
	}
	return true;
}

namespace WorldBuilderAttack22CopyPrivate
{
	/**
	 * @param bIsChosen Whether the trigger that the map has already is chosen when the template is added.
	 * @return What the template added.
	 */
	TArray<FWorldBuilderTrigger> AddTemplate(const ETemplate Template, const bool bIsChosen)
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		Map->Mission.Triggers = {
			MakeTrigger(First, {MakeStatement(EKind::UnitsEnter), MakeStatement(EKind::TargetDestroyed)}, {MakeMessage(TEXT("Hold on!"))})
		};
		FWorldBuilderMissionEditor Editor;
		Editor.Begin(*Map, *NewObject<UWorldBuilderCatalog>(GetTransientPackage()), [](FWorldBuilderEdit&&) {});
		Editor.GetTriggers().SelectTrigger(bIsChosen ? First : INDEX_NONE);
		(void)Editor.GetTriggers().AddTemplate(Template);
		return Map->Mission.Triggers.FilterByPredicate([](const FWorldBuilderTrigger& Trigger) { return Trigger.Id != First; });
	}

	/** @return The places that the actions of a trigger name, one after the other. */
	FString DescribePlaces(const TArray<FWorldBuilderTrigger>& Triggers)
	{
		FString Text;
		for (const FWorldBuilderTrigger& Trigger : Triggers)
		{
			for (const FWorldBuilderStatement& Action : Trigger.Actions)
			{
				Text += FString::Printf(TEXT("%d/%d "), Action.PointKey, Action.TargetKey);
			}
		}
		return Text;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22TemplateTest, "RTS.WorldBuilder.Attack22.TemplateWhileATriggerIsChosen",
	WorldBuilderAttack22CopyPrivate::Flags)

/**
 * A map without points. A trigger about a destroyed target is chosen, and the player adds "Reinforcements at a set time": "Needs a
 * point". The new trigger may not say "where it happened", because nothing happened: that is of the trigger that was chosen. Whether
 * one is chosen makes no difference for any template.
 */
bool FWorldBuilderAttack22TemplateTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22CopyPrivate;
	for (int32 Index = 0; Index < static_cast<int32>(ETemplate::Count); ++Index)
	{
		const ETemplate Template = static_cast<ETemplate>(Index);
		const TArray<FWorldBuilderTrigger> Plain = AddTemplate(Template, false);
		const TArray<FWorldBuilderTrigger> Chosen = AddTemplate(Template, true);
		const FString Name = WorldBuilderTriggerTemplates::GetName(Template).ToString();
		TestFalse(Name + TEXT(": the template makes triggers"), Plain.IsEmpty());
		TestTrue(FString::Printf(TEXT("%s: point/target of the actions with a trigger chosen: %s, with none: %s"), *Name,
		                         *DescribePlaces(Chosen), *DescribePlaces(Plain)), Chosen == Plain);
	}
	return true;
}

#endif
