// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/GameUI/TacticalIcons/TacticalIconCatalog.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingDescription/SideDescriptionSlide.h"
#include "RTS_Survival/GameUI/UnitDescription/UnitDescriptionContent.h"
#include "RTS_Survival/GameUI/UnitDescription/UnitDescriptionWeaponCycle.h"

namespace UnitDescriptionTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	FUnitDescriptionWeapon MakeWeapon(const TCHAR* Row, const float Damage, const float ArmorPen, const float Rounds)
	{
		FUnitDescriptionWeapon Weapon;
		Weapon.WeaponRow = Row;
		Weapon.Damage = Damage;
		Weapon.ArmorPen = ArmorPen;
		Weapon.RoundsPerMinute = Rounds;
		return Weapon;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnitDescriptionSideSlideTest, "RTS.UI.UnitDescription.SideSlide",
                                 UnitDescriptionTestsPrivate::Flags)

bool FUnitDescriptionSideSlideTest::RunTest(const FString& Parameters)
{
	constexpr float Frame = 1.f / 60.f;
	FSideDescriptionSlide Slide;
	TestTrue(TEXT("starts closed"), Slide.GetIsFullyClosed());
	TestFalse(TEXT("nothing moves while closed"), Slide.Advance(Frame));

	Slide.Open();
	TestFalse(TEXT("open from the first frame"), Slide.GetIsFullyClosed());
	TestEqual(TEXT("starts to the right"), Slide.GetOffset(), FSideDescriptionSlide::SlideDistance);
	float LastOffset = Slide.GetOffset();
	int32 MovingFrames = 0;
	while (MovingFrames < 60 && Slide.Advance(Frame))
	{
		++MovingFrames;
		TestTrue(TEXT("never moves back"), Slide.GetOffset() <= LastOffset);
		LastOffset = Slide.GetOffset();
	}
	TestEqual(TEXT("frames of the slide"), static_cast<float>(MovingFrames), FSideDescriptionSlide::OpenSeconds / Frame, 1.f);
	TestTrue(TEXT("rests exactly in place"), Slide.GetOffset() == 0.f && Slide.GetEasedAlpha() == 1.f);

	// From one training option to the next.
	Slide.Close();
	Slide.Advance(Frame);
	const float AlphaBetweenOptions = Slide.GetEasedAlpha();
	Slide.Open();
	TestEqual(TEXT("goes on from where it is"), Slide.GetEasedAlpha(), AlphaBetweenOptions);
	TestTrue(TEXT("stays readable between two options"), AlphaBetweenOptions > 0.9f);

	Slide.Close();
	Slide.Advance(1.f);
	TestTrue(TEXT("a hitch ends the slide"), Slide.GetIsFullyClosed());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnitDescriptionSwitchTimingTest, "RTS.UI.UnitDescription.SwitchTiming",
                                 UnitDescriptionTestsPrivate::Flags)

bool FUnitDescriptionSwitchTimingTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("switches every 4 seconds"), FUnitDescriptionWeaponCycle::SwitchIntervalSeconds, 4.f);
	constexpr float Frame = 1.f / 60.f;
	FUnitDescriptionWeaponCycle Cycle;
	Cycle.Start(3);
	TArray<float> SwitchTimes;
	TArray<int32> Order;
	int32 LastShown = Cycle.GetShownWeapon();
	TestEqual(TEXT("a hover starts at the main weapon"), LastShown, 0);
	TestEqual(TEXT("without a fade"), Cycle.GetFadeAlpha(), 1.f);
	int32 RedrawFrames = 0;
	for (int32 FrameIndex = 1; FrameIndex <= 60 * 17; ++FrameIndex)
	{
		RedrawFrames += Cycle.Advance(Frame) ? 1 : 0;
		if (Cycle.GetShownWeapon() != LastShown)
		{
			LastShown = Cycle.GetShownWeapon();
			SwitchTimes.Add(FrameIndex * Frame);
			Order.Add(LastShown);
		}
	}
	if (TestEqual(TEXT("switches in 17 seconds"), SwitchTimes.Num(), 4))
	{
		for (int32 SwitchIndex = 0; SwitchIndex < SwitchTimes.Num(); ++SwitchIndex)
		{
			TestEqual(TEXT("moment of the switch"), SwitchTimes[SwitchIndex], (SwitchIndex + 1) * 4.f, 2.f * Frame);
		}
		TestTrue(TEXT("every weapon in turn, then the main one again"), Order == TArray<int32>({1, 2, 0, 1}));
	}
	TestTrue(TEXT("only redraws during a fade"), RedrawFrames <= 4 * 9);
	TestEqual(TEXT("at rest between switches"), Cycle.GetFadeAlpha(), 1.f);

	Cycle.Start(3);
	TestEqual(TEXT("the next hover starts at the main weapon again"), Cycle.GetShownWeapon(), 0);
	Cycle.Advance(9.f);
	TestEqual(TEXT("a hitch does not skip a weapon"), Cycle.GetShownWeapon(), 1);

	Cycle.Start(1);
	TestFalse(TEXT("one weapon never switches"), Cycle.Advance(60.f));
	TestEqual(TEXT("one weapon stays"), Cycle.GetShownWeapon(), 0);
	Cycle.Start(0);
	TestFalse(TEXT("no weapon never switches"), Cycle.Advance(60.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnitDescriptionFadeTest, "RTS.UI.UnitDescription.Fade",
                                 UnitDescriptionTestsPrivate::Flags)

bool FUnitDescriptionFadeTest::RunTest(const FString& Parameters)
{
	FUnitDescriptionWeaponCycle Cycle;
	Cycle.Start(2);
	Cycle.Advance(FUnitDescriptionWeaponCycle::SwitchIntervalSeconds);
	TestEqual(TEXT("fades from the main weapon"), Cycle.GetPreviousWeapon(), 0);
	float LastAlpha = Cycle.GetFadeAlpha();
	TestTrue(TEXT("starts at the old weapon"), LastAlpha < 0.05f);
	bool bNeedsRedraw = true;
	float FadeSeconds = 0.f;
	while (bNeedsRedraw && FadeSeconds < 1.f)
	{
		bNeedsRedraw = Cycle.Advance(0.01f);
		FadeSeconds += 0.01f;
		TestTrue(TEXT("never runs back"), Cycle.GetFadeAlpha() >= LastAlpha);
		LastAlpha = Cycle.GetFadeAlpha();
	}
	TestEqual(TEXT("length of the fade"), FadeSeconds, FUnitDescriptionWeaponCycle::FadeSeconds, 0.025f);
	TestEqual(TEXT("the last drawing is the new weapon in full"), LastAlpha, 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnitDescriptionLevelsTest, "RTS.UI.UnitDescription.Levels",
                                 UnitDescriptionTestsPrivate::Flags)

bool FUnitDescriptionLevelsTest::RunTest(const FString& Parameters)
{
	using namespace UnitDescriptionLevels;
	TestEqual(TEXT("no armor has no dots"), GetArmorLevel(0.f), 0);
	TestEqual(TEXT("thin armor has one"), GetArmorLevel(8.f), 1);
	TestEqual(TEXT("250 mm has ten"), GetArmorLevel(250.f), 10);
	TestTrue(TEXT("a Tiger has more armor than a Panzer III"), GetArmorLevel(100.f) > GetArmorLevel(50.f));
	TestEqual(TEXT("a soldier's health"), GetHealthLevel(90.f), 1);
	TestEqual(TEXT("a flak bunker's health"), GetHealthLevel(4000.f), 10);
	TestTrue(TEXT("a mortar fires slower than a machine gun"), GetFireRateLevel(6.f) < GetFireRateLevel(300.f));
	TestEqual(TEXT("nothing is off the scale"), GetFireRateLevel(5000.f), 10);
	TestEqual(TEXT("slowest"), GetSpeedLevel(1.f), 1);
	TestEqual(TEXT("fastest"), GetSpeedLevel(90.f), 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnitDescriptionContentTest, "RTS.UI.UnitDescription.Content",
                                 UnitDescriptionTestsPrivate::Flags)

bool FUnitDescriptionContentTest::RunTest(const FString& Parameters)
{
	using namespace UnitDescriptionTestsPrivate;
	UUnitDescriptionCatalog* const Catalog = NewObject<UUnitDescriptionCatalog>();
	Catalog->CommonAbilities.Add(EAbilityID::IdMove);
	Catalog->WeaponNames.Add(TEXT("Gun"), FText::FromString(TEXT("8.8 cm Gun")));
	FUnitDescriptionStats Stats;
	Stats.Weapons.Add(MakeWeapon(TEXT("Gun"), 300.f, 160.f, 7.f));
	Stats.Health = 900.f;
	Stats.FrontArmorMm = 100.f;
	Stats.SpeedKmh = 26.f;
	for (const EAbilityID AbilityId : {EAbilityID::IdMove, EAbilityID::IdDigIn})
	{
		FUnitAbilityEntry Ability;
		Ability.AbilityId = AbilityId;
		Stats.Abilities.Add(Ability);
	}
	const FUnitDescriptionContent Tank = UnitDescriptionContentBuilder::BuildFromStats(*Catalog, Stats, nullptr);
	if (TestEqual(TEXT("weapons"), Tank.Weapons.Num(), 1))
	{
		TestEqual(TEXT("written weapon name"), Tank.Weapons[0].Name.ToString(), FString(TEXT("8.8 cm Gun")));
	}
	TestEqual(TEXT("orders every unit has are left out"), Tank.Abilities.Num(), 1);
	TestTrue(TEXT("a tank shows armor and speed"), Tank.ArmorLevel > 0 && Tank.SpeedLevel > 0);

	// A trench machine gun: weapon stats only.
	FUnitDescriptionNotes WeaponOnly;
	WeaponOnly.bShowsHealth = false;
	const FUnitDescriptionContent TrenchGun = UnitDescriptionContentBuilder::BuildFromStats(*Catalog, Stats, &WeaponOnly);
	TestEqual(TEXT("no health row"), TrenchGun.HealthLevel, FUnitDescriptionContent::NoRow);
	TestEqual(TEXT("no armor row"), TrenchGun.ArmorLevel, FUnitDescriptionContent::NoRow);
	TestEqual(TEXT("no speed row"), TrenchGun.SpeedLevel, FUnitDescriptionContent::NoRow);

	// An expansion does not move.
	Stats.SpeedKmh = 0.f;
	const FUnitDescriptionContent Bunker = UnitDescriptionContentBuilder::BuildFromStats(*Catalog, Stats, nullptr);
	TestTrue(TEXT("a bunker shows health"), Bunker.HealthLevel > 0);
	TestEqual(TEXT("a bunker shows no speed"), Bunker.SpeedLevel, FUnitDescriptionContent::NoRow);
	TestTrue(TEXT("nothing known is empty"), FUnitDescriptionContent().GetIsEmpty());
	return true;
}

/** The generated asset: every entry can be drawn. Catches a renamed weapon, ability or deleted icon. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnitDescriptionCatalogTest, "RTS.UI.UnitDescription.Catalog",
                                 UnitDescriptionTestsPrivate::Flags)

bool FUnitDescriptionCatalogTest::RunTest(const FString& Parameters)
{
	const UUnitDescriptionCatalog* const Catalog = LoadObject<UUnitDescriptionCatalog>(
		nullptr, TEXT("/Game/RTS_Survival/Blueprints/GameUI/UnitDescription/DA_UnitDescriptions.DA_UnitDescriptions"));
	if (not TestNotNull(TEXT("DA_UnitDescriptions"), Catalog))
	{
		return false;
	}
	TestNotNull(TEXT("weapon icon table"), Catalog->WeaponIconTable.Get());
	TestNotNull(TEXT("ability table"), Catalog->AbilityCardTable.Get());
	TestNotNull(TEXT("tactical icons"), Catalog->TacticalIcons.Get());
	// Only Polish squads carry these. Take a name out once DT weapon icons has its picture.
	const TSet<FName> WeaponsWithoutPicture = {TEXT("Blyskawica_9MM"), TEXT("PIAT_83MM")};
	for (const TPair<FName, FUnitDescriptionStats>& Entry : Catalog->Stats)
	{
		for (const FUnitDescriptionWeapon& Weapon : Entry.Value.Weapons)
		{
			TestTrue(FString::Printf(TEXT("%s: %s has a written name"), *Entry.Key.ToString(),
			                         *Weapon.WeaponRow.ToString()), Catalog->WeaponNames.Contains(Weapon.WeaponRow));
			TestTrue(FString::Printf(TEXT("%s: %s has an icon"), *Entry.Key.ToString(), *Weapon.WeaponRow.ToString()),
			         WeaponsWithoutPicture.Contains(Weapon.WeaponRow)
			         || Catalog->WeaponIconTable->FindRowUnchecked(Weapon.WeaponRow) != nullptr);
		}
	}
	for (const TPair<FName, FUnitDescriptionNotes>& Entry : Catalog->Notes)
	{
		for (const FUnitDescriptionEffect& Effect : Entry.Value.Effects)
		{
			TestTrue(FString::Printf(TEXT("%s: effect has icon and text"), *Entry.Key.ToString()),
			         IsValid(Effect.Icon) && not Effect.Text.IsEmpty());
		}
	}
	return true;
}

#endif
