// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: the tables hold the units, the plates close round the hull, and the growth knows its own.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevourVehicles.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawler.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDBurster.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCarrier.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCloud.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDFloatGround.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDFloatMotion.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDFootMarks.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDHeightCells.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDHuskSoldier.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDHuskSquad.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDLatcher.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDMortarBloom.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDSporeFog.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDSwarm.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleDamageEvent.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponNameConversion.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

namespace PDUnitTestsPrivate
{
	constexpr float Exact = 0.01f;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	ACPPGameState* GetTables()
	{
		// The constructor of the game state fills every table, so its defaults need no world.
		return GetMutableDefault<ACPPGameState>();
	}

	/** @return Armour of the first plate that holds the place, or -1 when no plate does. */
	float FindArmorAt(const TArray<FArmorSettings>& Plates, const FVector& Place)
	{
		const FArmorSettings* const Plate = Plates.FindByPredicate([&Place](const FArmorSettings& Candidate)
		{
			return Candidate.ArmorBox.IsInsideOrOn(Place);
		});
		return Plate != nullptr ? Plate->ArmorValue : -1.f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDUnitTablesTest, "RTS.PurpleDeath.Units.Tables", PDUnitTestsPrivate::Flags)

bool FPDUnitTablesTest::RunTest(const FString& Parameters)
{
	using namespace PDUnitTestsPrivate;
	ACPPGameState* const Tables = GetTables();
	for (const int32 Player : {1, 2})
	{
		const FTankData Ram = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_PD_Ram);
		const FTankData Jagdpanzer = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_PzIV_70);
		TestTrue(TEXT("Ram: more health than a Jagdpanzer IV/70, less than a quarter more"),
		         Ram.MaxHealth > Jagdpanzer.MaxHealth && Ram.MaxHealth < Jagdpanzer.MaxHealth * 1.25f);
		TestEqual(TEXT("Ram speed"), Ram.VehicleMaxSpeedKmh, PDUnitNumbers::Ram::MaxSpeedKmh, Exact);
		const FTankData Walker = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_PD_QuillWalker);
		const FTankData Marder = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_Marder);
		TestEqual(TEXT("Quill Walker health as a Marder"), Walker.MaxHealth, Marder.MaxHealth, Exact);
		const FTankData Husk = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_PD_HuskTank);
		const FTankData Host = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_T34_85);
		TestTrue(TEXT("The Husk Tank is a T-34/85"), Husk.MaxHealth == Host.MaxHealth
		         && Husk.VehicleMaxSpeedKmh == Host.VehicleMaxSpeedKmh && Host.MaxHealth > 0.f);
		const FTankData Light = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_PzII_F);
		for (const ETankSubtype Soft : {ETankSubtype::Tank_PD_Latcher, ETankSubtype::Tank_PD_Burster})
		{
			const FTankData Runner = Tables->GetTankDataOfPlayer(Player, Soft);
			TestTrue(TEXT("The runners are faster and softer than a Panzer II F"), Runner.MaxHealth > 0.f
			         && Runner.MaxHealth < Light.MaxHealth && Runner.VehicleMaxSpeedKmh > Light.VehicleMaxSpeedKmh);
		}
		const FTankData Bloom = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_PD_MortarBloom);
		TestEqual(TEXT("Mortar Bloom speed"), Bloom.VehicleMaxSpeedKmh, PDUnitNumbers::MortarBloom::MaxSpeedKmh, Exact);
		const FTankData Carrier = Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_PD_Carrier);
		TestTrue(TEXT("The Carrier has more health than a Panzer II F and can move"),
		         Carrier.MaxHealth > Light.MaxHealth && Carrier.VehicleMaxSpeedKmh > 0.f);
		for (const ETankSubtype Kind : {ETankSubtype::Tank_PD_PurpleSwarm, ETankSubtype::Tank_PD_RustSwarm, ETankSubtype::Tank_PD_SporeFog})
		{
			const FTankData Cloud = Tables->GetTankDataOfPlayer(Player, Kind);
			TestTrue(TEXT("The clouds have health and can move"), Cloud.MaxHealth > Light.MaxHealth && Cloud.VehicleMaxSpeedKmh > 0.f);
		}
		// The looks come apart above 150 cm/s.
		TestTrue(TEXT("The fog is slow enough for its look"),
		         Tables->GetTankDataOfPlayer(Player, ETankSubtype::Tank_PD_SporeFog).VehicleMaxSpeedKmh <= 5.4f);
		const FSquadData Husks = Tables->GetSquadDataOfPlayer(Player, ESquadSubtype::Squad_PD_HuskSquad);
		const FSquadData Mosins = Tables->GetSquadDataOfPlayer(Player, ESquadSubtype::Squad_Rus_Mosin);
		TestTrue(TEXT("The Husk Squad is tougher and slower than the Mosin squad"), Mosins.MaxHealth > 0.f
		         && Husks.MaxHealth > Mosins.MaxHealth && Husks.MaxWalkSpeedCms < Mosins.MaxWalkSpeedCms);
		const FSquadData Pack = Tables->GetSquadDataOfPlayer(Player, ESquadSubtype::Squad_PD_Crawlers);
		TestEqual(TEXT("Crawler health"), Pack.MaxHealth, PDUnitNumbers::Crawler::MaxHealth, Exact);
		TestEqual(TEXT("Crawler speed"), Pack.MaxWalkSpeedCms, PDUnitNumbers::Crawler::WalkSpeedCms, Exact);
	}
	TestTrue(TEXT("Every name the units use for a weapon is a weapon"),
	         Global_GetWeaponNameFromFName(TEXT("PD_Quill")) == EWeaponName::PD_Quill
	         && Global_GetWeaponNameFromFName(TEXT("PD_PurpleSwarmBite")) == EWeaponName::PD_PurpleSwarmBite
	         && Global_GetWeaponNameFromFName(TEXT("PD_RustSwarmBite")) == EWeaponName::PD_RustSwarmBite
	         && Global_GetWeaponNameFromFName(TEXT("PD_RamDrill")) == EWeaponName::PD_RamDrill
	         && Global_GetWeaponNameFromFName(TEXT("PD_LatcherSting")) == EWeaponName::PD_LatcherSting
	         && Global_GetWeaponNameFromFName(TEXT("PD_BursterBurst")) == EWeaponName::PD_BursterBurst
	         && Global_GetWeaponNameFromFName(TEXT("PD_SporePod")) == EWeaponName::PD_SporePod
	         && Global_GetWeaponNameFromFName(TEXT("PD_CrawlerSting")) == EWeaponName::PD_CrawlerSting);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDUnitWeaponsTest, "RTS.PurpleDeath.Units.Weapons", PDUnitTestsPrivate::Flags)

bool FPDUnitWeaponsTest::RunTest(const FString& Parameters)
{
	using namespace PDUnitTestsPrivate;
	ACPPGameState* const Tables = GetTables();
	for (const int32 Player : {1, 2})
	{
		const FWeaponData* const Sting = Tables->GetWeaponDataOfPlayer(Player, EWeaponName::PD_CrawlerSting);
		const FWeaponData* const Drill = Tables->GetWeaponDataOfPlayer(Player, EWeaponName::PD_RamDrill);
		const FWeaponData* const Quill = Tables->GetWeaponDataOfPlayer(Player, EWeaponName::PD_Quill);
		const FWeaponData* const Pak = Tables->GetWeaponDataOfPlayer(Player, EWeaponName::Pak40_3_L46_75MM);
		if (not Sting || not Drill || not Quill || not Pak)
		{
			AddError(FString::Printf(TEXT("A weapon is missing for player %d"), Player));
			return false;
		}
		TestTrue(TEXT("A Crawler's sting goes through no tank, not even the rear of the softest new unit"),
		         Sting->ArmorPen < PDUnitNumbers::QuillWalker::ArmorRear);
		TestTrue(TEXT("The sting has to touch"), Sting->Range < 300.f);
		TestTrue(TEXT("The drill goes through its own kind's front"), Drill->ArmorPen > PDUnitNumbers::Ram::ArmorFront);
		TestTrue(TEXT("The quill reaches further and hits harder than a Pak 40"),
		         Quill->Range > Pak->Range && Quill->BaseDamage > Pak->BaseDamage && Quill->ArmorPen > Pak->ArmorPen);
		TestTrue(TEXT("and takes longer for the next shot"), Quill->ReloadSpeed > Pak->ReloadSpeed);
		const FWeaponData* const Pod = Tables->GetWeaponDataOfPlayer(Player, EWeaponName::PD_SporePod);
		const FWeaponData* const Mortar = Tables->GetWeaponDataOfPlayer(Player, EWeaponName::Mortar_120MM);
		TestTrue(TEXT("The pod reaches as far as the 120 mm mortar, and past its own dead ground"), Pod && Mortar
		         && Pod->Range == Mortar->Range && Pod->Range > PDUnitNumbers::MortarBloom::PodMinimumRangeCm * 2.f
		         && Pod->ShrapnelDamage > 0.f && Pod->ShrapnelRange > 0.f);
		const FWeaponData* const Leap = Tables->GetWeaponDataOfPlayer(Player, EWeaponName::PD_LatcherSting);
		const FWeaponData* const Charge = Tables->GetWeaponDataOfPlayer(Player, EWeaponName::PD_BursterBurst);
		TestTrue(TEXT("Sting and burst have numbers"), Leap && Charge && Leap->BaseDamage > 0.f && Charge->BaseDamage > 0.f);
		TestTrue(TEXT("The quill can fire at all"), Quill->Range > PDUnitNumbers::QuillWalker::QuillMinimumRangeCm);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDUnitPlatesTest, "RTS.PurpleDeath.Units.Plates", PDUnitTestsPrivate::Flags)

bool FPDUnitPlatesTest::RunTest(const FString& Parameters)
{
	using namespace PDUnitTestsPrivate;
	const FBox Box(FVector(-300.f, -150.f, 20.f), FVector(250.f, 150.f, 220.f));
	const FPDHull Hull{ETankSubtype::Tank_PD_Ram, 110.f, 45.f, 18.f};
	const TArray<FArmorSettings> Plates = PDVehicleArmor::MakePlates(Box, Hull);
	TestEqual(TEXT("bow"), FindArmorAt(Plates, FVector(250.f, 0.f, 100.f)), Hull.ArmorFront, Exact);
	TestEqual(TEXT("stern"), FindArmorAt(Plates, FVector(-300.f, 0.f, 100.f)), Hull.ArmorRear, Exact);
	TestEqual(TEXT("left"), FindArmorAt(Plates, FVector(0.f, -150.f, 100.f)), Hull.ArmorSide, Exact);
	TestEqual(TEXT("right"), FindArmorAt(Plates, FVector(0.f, 150.f, 100.f)), Hull.ArmorSide, Exact);
	constexpr int32 Steps = 10;
	int32 NumOpen = 0;
	for (int32 X = 0; X <= Steps; ++X)
	{
		for (int32 Y = 0; Y <= Steps; ++Y)
		{
			for (int32 Z = 0; Z <= Steps; ++Z)
			{
				const FVector Share(float(X) / Steps, float(Y) / Steps, float(Z) / Steps);
				NumOpen += FindArmorAt(Plates, Box.Min + Share * Box.GetSize()) < 0.f ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("places of the hull without a plate"), NumOpen, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDUnitOfGrowthTest, "RTS.PurpleDeath.Units.OfGrowth", PDUnitTestsPrivate::Flags)

bool FPDUnitOfGrowthTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Crawler"), PDUnits::GetIsOfGrowth(GetDefault<APDCrawler>()));
	TestTrue(TEXT("Pack"), PDUnits::GetIsOfGrowth(GetDefault<APDCrawlerSquad>()));
	TestTrue(TEXT("Ram"), PDUnits::GetIsOfGrowth(GetDefault<APDRam>()));
	TestTrue(TEXT("Quill Walker"), PDUnits::GetIsOfGrowth(GetDefault<APDQuillWalker>()));
	TestTrue(TEXT("Latcher"), PDUnits::GetIsOfGrowth(GetDefault<APDLatcher>()));
	TestTrue(TEXT("Burster"), PDUnits::GetIsOfGrowth(GetDefault<APDBurster>()));
	TestTrue(TEXT("Mortar Bloom"), PDUnits::GetIsOfGrowth(GetDefault<APDMortarBloom>()));
	TestTrue(TEXT("Carrier"), PDUnits::GetIsOfGrowth(GetDefault<APDCarrier>()));
	TestTrue(TEXT("Husk Squad"), PDUnits::GetIsOfGrowth(GetDefault<APDHuskSquad>()));
	TestTrue(TEXT("Husk soldier"), PDUnits::GetIsOfGrowth(GetDefault<APDHuskSoldier>()));
	TestFalse(TEXT("A husk is no creature"), PDUnits::GetIsCreature(GetDefault<APDHuskSoldier>()));
	TestFalse(TEXT("Soldier"), PDUnits::GetIsOfGrowth(GetDefault<ASquadUnit>()));
	TestFalse(TEXT("Tank"), PDUnits::GetIsOfGrowth(GetDefault<ATrackedTankMaster>()));
	TestFalse(TEXT("Nothing"), PDUnits::GetIsOfGrowth(nullptr));
	TestFalse(TEXT("The cover never takes a Ram"),
	          FPurpleDeathDevourVehicles::GetSize(*GetDefault<APDRam>()).IsSet());
	TestTrue(TEXT("It still takes a tank"),
	         FPurpleDeathDevourVehicles::GetSize(*GetDefault<ATrackedTankMaster>()).IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDCloudDamageTest, "RTS.PurpleDeath.Units.CloudDamage", PDUnitTestsPrivate::Flags)

bool FPDCloudDamageTest::RunTest(const FString& Parameters)
{
	const FPDCloudWeakness Weakness = {2.f, 1.f, 0.15f};
	const AActor* const Shell = GetDefault<AActor>();
	const FDamageEvent Fire = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Fire);
	const FDamageEvent Kinetic = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	TestEqual(TEXT("Fire"), PDClouds::GetShareFelt(Weakness, Fire, nullptr), Weakness.Fire);
	TestEqual(TEXT("Fire on the ground"), PDClouds::GetShareFelt(Weakness, Fire, Shell), Weakness.Fire);
	TestEqual(TEXT("A bullet"), PDClouds::GetShareFelt(Weakness, Kinetic, nullptr), Weakness.Direct);
	TestEqual(TEXT("A grenade"), PDClouds::GetShareFelt(Weakness, Kinetic, Shell), Weakness.Blast);
	const FVehicleModuleDamageEvent Burst = FVehicleModuleDamageEvent::MakeExplosionEvent(
		nullptr, EVehicleModuleDelivery::Splash, FVector::ZeroVector, 1.f, 0, Kinetic.DamageTypeClass,
		EWeaponShellType::Shell_HE);
	TestEqual(TEXT("A shell that bursts"), PDClouds::GetShareFelt(Weakness, Burst, Shell), Weakness.Blast);
	FVehicleModuleDamageEvent Through = Burst;
	Through.HitContext.DeliveryType = EVehicleModuleDelivery::Ballistic;
	TestEqual(TEXT("A shell that flies through"), PDClouds::GetShareFelt(Weakness, Through, Shell), Weakness.Direct);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDHeightCellsTest, "RTS.PurpleDeath.Units.HeightCells", PDUnitTestsPrivate::Flags)

bool FPDHeightCellsTest::RunTest(const FString& Parameters)
{
	constexpr int32 NumCells = 32;
	constexpr float CellCm = 100.f;
	// A hill of its own for each place, so that a cell in the wrong texel shows.
	const auto HillAt = [](const FIntPoint& Cell) { return 3.f * Cell.X - 7.f * Cell.Y; };
	FPDHeightCells Cells;
	Cells.Setup(NumCells, CellCm);
	FVector2D Middle(-1234.0, 777.0);
	const auto Fill = [&]()
	{
		int32 NumNew = 0;
		(void)Cells.MoveTo(Middle);
		for (FIntPoint Cell; Cells.TakeUnknown(Cell); ++NumNew)
		{
			Cells.SetHeight(Cell, HillAt(Cell));
		}
		return NumNew;
	};
	TestEqual(TEXT("All cells are new at first"), Fill(), NumCells * NumCells);
	TestEqual(TEXT("None without a move"), Fill(), 0);
	Middle.X += CellCm;
	TestEqual(TEXT("One row after one cell"), Fill(), NumCells);
	Middle.X -= CellCm * 5.f;
	Middle.Y += CellCm * 3.f;
	(void)Fill();
	int32 NumWrong = 0;
	for (int32 Index = 0; Index < NumCells * NumCells; ++Index)
	{
		// As the shader reads it: texel = floor(world / cell) mod cells, never below zero.
		const FVector2D Place = Middle + FVector2D(Index % NumCells - NumCells / 2, Index / NumCells - NumCells / 2) * CellCm;
		const FIntPoint Cell(FMath::FloorToInt32(Place.X / CellCm), FMath::FloorToInt32(Place.Y / CellCm));
		const FIntPoint Texel(((Cell.X % NumCells) + NumCells) % NumCells, ((Cell.Y % NumCells) + NumCells) % NumCells);
		NumWrong += Cells.GetHeights()[Texel.Y * NumCells + Texel.X] == HillAt(Cell) ? 0 : 1;
	}
	TestEqual(TEXT("Every texel holds the height that the shader looks for"), NumWrong, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDFloatMotionTest, "RTS.PurpleDeath.Units.FloatMotion", PDUnitTestsPrivate::Flags)

bool FPDFloatMotionTest::RunTest(const FString& Parameters)
{
	const FPDFloatLimits Limits = {600.f, 250.f, 45.f, 220.f};
	constexpr float Height = 250.f;
	for (const float DeltaSeconds : {1.f / 120.f, 1.f / 30.f, 1.f / 8.f})
	{
		FPDFloatMotion Motion;
		Motion.Start(FVector::ZeroVector, 0.f);
		const FVector Goal(1500.f, 3000.f, 700.f);
		Motion.SetWay({FVector(1500.f, 0.f, 0.f), Goal});
		int32 NumArrivals = 0;
		float Fastest = 0.f;
		double Overshoot = 0.0;
		constexpr float Seconds = 25.f;
		for (float Time = 0.f; Time < Seconds; Time += DeltaSeconds)
		{
			NumArrivals += Motion.Update(DeltaSeconds, Limits, Height) ? 1 : 0;
			Fastest = FMath::Max(Fastest, static_cast<float>(Motion.GetVelocity().Size2D()));
			Overshoot = FMath::Max(Overshoot, Motion.GetPlace().Y - Goal.Y);
		}
		const FString At = FString::Printf(TEXT(" at %.3f s a frame"), DeltaSeconds);
		TestEqual(TEXT("arrives once") + At, NumArrivals, 1);
		TestTrue(TEXT("stops on its goal") + At, FVector::Dist2D(Motion.GetPlace(), Goal) < 1.0 && Motion.GetVelocity().Size() < 1.0);
		TestTrue(TEXT("not beyond it") + At, Overshoot < 30.0);
		TestTrue(TEXT("no faster than it may") + At, Fastest > Limits.SpeedCms * 0.8f && Fastest <= Limits.SpeedCms * 1.01f);
		TestEqual(TEXT("height") + At, static_cast<float>(Motion.GetPlace().Z), Height, 2.f);
	}
	FPDFloatMotion Stopped;
	Stopped.Start(FVector::ZeroVector, 0.f);
	Stopped.SetWay({FVector(5000.f, 0.f, 0.f)});
	bool bSaysArrived = false;
	for (int32 Frame = 0; Frame < 200; ++Frame)
	{
		if (Frame == 60)
		{
			Stopped.Stop();
		}
		bSaysArrived |= Stopped.Update(1.f / 30.f, Limits, 0.f);
	}
	TestTrue(TEXT("Stopped on its way it comes to rest and does not say that it arrived"),
	         not bSaysArrived && Stopped.GetVelocity().Size() < 1.0 && Stopped.GetPlace().X < 2000.0);
	return true;
}

namespace PDUnitTestsPrivate
{
	/** @return How far it was above the wall at its lowest, when it starts this far before it. */
	float FloatOverWall(const FPDFloatLimits& Limits, const float StartCm, const float DeltaSeconds)
	{
		constexpr float Top = 320.f;
		constexpr float Thickness = 150.f;
		// As wide as what looks at the ground.
		constexpr float Radius = 100.f;
		constexpr float LookEverySeconds = 0.12f;
		const auto GetIsAt = [StartCm](const double Place, const float Margin)
		{
			return Place > StartCm - Margin && Place < StartCm + Thickness + Margin;
		};
		FPDFloatMotion Motion;
		Motion.Start(FVector::ZeroVector, 0.f);
		Motion.SetWay({FVector(StartCm + 2000.0, 0.0, 0.0)});
		TArray<FPDFloatWall> Walls;
		float Under = 0.f;
		float SecondsToLook = 0.f;
		float Lowest = TNumericLimits<float>::Max();
		constexpr float LongestSeconds = 40.f;
		for (float Time = 0.f; Time < LongestSeconds && Motion.GetHasWay(); Time += DeltaSeconds)
		{
			const double Place = Motion.GetPlace().X;
			SecondsToLook -= DeltaSeconds;
			if (SecondsToLook <= 0.f)
			{
				SecondsToLook = LookEverySeconds;
				Under = GetIsAt(Place, Radius) ? Top : 0.f;
				Walls.Reset();
				for (float Ahead = PDFloatClimb::StepCm; Ahead <= 1500.f; Ahead += PDFloatClimb::StepCm)
				{
					if (GetIsAt(Place + Ahead, Radius))
					{
						Walls.Add({Ahead, Top});
					}
				}
			}
			FPDFloatLimits Now = Limits;
			Now.SpeedCms = PDFloatClimb::GetSpeed(Motion.GetPlace().Z, Walls, Limits);
			(void)Motion.Update(DeltaSeconds, Now, PDFloatClimb::GetHighest(Under, Walls, Limits));
			Lowest = GetIsAt(Motion.GetPlace().X, 0.f) ? FMath::Min(Lowest, static_cast<float>(Motion.GetPlace().Z) - Top) : Lowest;
		}
		return Motion.GetHasWay() ? -Top : Lowest;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDFloatClimbTest, "RTS.PurpleDeath.Units.FloatClimb", PDUnitTestsPrivate::Flags)

bool FPDFloatClimbTest::RunTest(const FString& Parameters)
{
	constexpr float CmsPerKmh = 100.f / 3.6f;
	const FPDFloatLimits Swarm = {26.f * CmsPerKmh, PDUnitNumbers::PurpleSwarm::AccelerationCms, 90.f, PDUnitNumbers::PurpleSwarm::RiseCms};
	const FPDFloatLimits Carrier = {24.f * CmsPerKmh, PDUnitNumbers::Carrier::AccelerationCms, 45.f, PDUnitNumbers::Carrier::RiseCms};
	for (const FPDFloatLimits& Limits : {Swarm, Carrier})
	{
		for (const float StartCm : {250.f, 800.f, 3000.f})
		{
			for (const float DeltaSeconds : {1.f / 120.f, 1.f / 30.f, 1.f / 10.f})
			{
				const float Lowest = PDUnitTestsPrivate::FloatOverWall(Limits, StartCm, DeltaSeconds);
				constexpr float Grazes = -25.f;
				TestTrue(FString::Printf(TEXT("From %.0f cm at %.3f s a frame it goes over the wall and not through it: %.0f"),
				                         StartCm, DeltaSeconds, Lowest), Lowest > Grazes && Lowest < 200.f);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDGroundMarksTest, "RTS.PurpleDeath.Units.GroundMarks", PDUnitTestsPrivate::Flags)

bool FPDGroundMarksTest::RunTest(const FString& Parameters)
{
	for (const APDVehicle* const Walks : {static_cast<const APDVehicle*>(GetDefault<APDQuillWalker>()),
	                                      static_cast<const APDVehicle*>(GetDefault<APDMortarBloom>()),
	                                      static_cast<const APDVehicle*>(GetDefault<APDLatcher>())})
	{
		TestTrue(Walks->GetClass()->GetName(), not Walks->GetLeavesTrackRuts() && Walks->GetFootMarkCm() > 0.f);
	}
	// These float, and the Burster crawls on soft hairs without claws.
	for (const APDVehicle* const NoClaws : {static_cast<const APDVehicle*>(GetDefault<APDBurster>()),
	                                       static_cast<const APDVehicle*>(GetDefault<APDCarrier>()),
	                                       static_cast<const APDVehicle*>(GetDefault<APDPurpleSwarm>()),
	                                       static_cast<const APDVehicle*>(GetDefault<APDRustSwarm>()),
	                                       static_cast<const APDVehicle*>(GetDefault<APDSporeFog>())})
	{
		TestTrue(NoClaws->GetClass()->GetName(), not NoClaws->GetLeavesTrackRuts() && NoClaws->GetFootMarkCm() <= 0.f);
	}
	TestTrue(TEXT("Every other tracked vehicle as before"), GetDefault<ATrackedTankMaster>()->GetLeavesTrackRuts());

	FPDFootMark Claw;
	int32 NumLanded = 0;
	// Two steps: it swings 60 cm a look, and stands for three looks at 0, at 240 and at 480.
	for (const double Along : {0.0, 0.0, 0.0, 60.0, 120.0, 180.0, 240.0, 243.0, 240.0, 300.0, 360.0, 420.0, 480.0, 480.0, 480.0})
	{
		NumLanded += Claw.GetHasLanded(FVector2D(Along, 0.0)) ? 1 : 0;
	}
	TestEqual(TEXT("One mark for each landing"), NumLanded, 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDFloatBendTest, "RTS.PurpleDeath.Units.FloatBend", PDUnitTestsPrivate::Flags)

bool FPDFloatBendTest::RunTest(const FString& Parameters)
{
	constexpr float Cm = 220.f;
	const FVector Bend(1000.f, 0.f, 50.f);
	// Along X and then to the right: the corner is on the right, so the bend moves on and to the left.
	const FVector Wider = FPDFloatGround::PushOut(FVector::ZeroVector, Bend, FVector(1000.f, 1000.f, 50.f), Cm);
	TestTrue(TEXT("Away from the corner"), Wider.X > Bend.X + 100.0 && Wider.Y < Bend.Y - 100.0);
	TestEqual(TEXT("As far as asked"), static_cast<float>(FVector::Dist(Wider, Bend)), Cm, 0.1f);
	TestEqual(TEXT("Straight on it stays"), FPDFloatGround::PushOut(FVector::ZeroVector, Bend, FVector(3000.f, 0.f, 50.f), Cm), Bend);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDFloatFloorTest, "RTS.PurpleDeath.Units.FloatFloor", PDUnitTestsPrivate::Flags)

bool FPDFloatFloorTest::RunTest(const FString& Parameters)
{
	constexpr float Steepest = 100.f;
	FPDFloatFloor Floor(0.f, Steepest);
	for (const float Top : {60.f, 120.f, 180.f})
	{
		Floor.Step(Top);
	}
	TestEqual(TEXT("A slope is ground"), Floor.GetHeight(), 180.f);
	Floor.Step(500.f);
	Floor.Step(900.f);
	TestEqual(TEXT("A wall and the house behind it are not"), Floor.GetHeight(), 180.f);
	Floor.Step(-400.f);
	TestEqual(TEXT("Down a cliff it is the ground below"), Floor.GetHeight(), -400.f);
	return true;
}

#endif
