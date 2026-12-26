// Copyright (C) Bas Blokzijl - All rights reserved.
// Written by Saved/Paris/mission/base_ground/make_table.py from the survey and the match logs of 25 December 2026.
#pragma once

#include "CoreMinimal.h"

namespace CoopParisBaseGroundTable
{
	struct FHouse
	{
		const TCHAR* Class;
		double X;
		double Y;
		double Z;
		double Yaw;
		double Scale;
	};

	// Houses and heaps within 140 m of the Soviet base.
	constexpr FHouse Houses[] = {
		{TEXT("Berlin/RuinKit/Blueprints/BP_BerlinRuin_E4_StubRing_B"), 15296.9, -21685.8, 10.5, -88.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_B1_BurnedShell"), 17379.0, -20236.4, -2.9, 4.8, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_B1_BurnedShell"), 8499.6, -14726.3, -10.7, -8.7, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_B1_BurnedShell"), 19053.5, -28259.2, -19.0, 0.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_B2_CollapsedBlock"), 15863.8, -30374.4, 21.5, -91.2, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_B2_CollapsedBlock"), 6679.0, -17228.2, 33.9, 0.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_B3_ShellLow"), 13990.7, -32273.8, 8.3, -93.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_B3_ShellLow"), 14494.2, -18960.2, 5.7, -156.6, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_C1_CornerDome"), 16545.4, -28915.1, 18.9, 88.8, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_C2_CornerLow"), 5626.8, -23004.7, 26.1, -1.8, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_C2_CornerLow"), 13271.1, -16949.3, 14.5, 86.7, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_C2_CornerLow"), 14705.2, -24715.4, 10.1, -178.3, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_C2_CornerLow"), 14970.2, -33684.8, 17.8, -3.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F1_FacadeWhole16"), 17458.4, -18624.2, 20.7, 4.8, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F1_FacadeWhole16"), 17815.5, -22909.4, -5.4, 4.8, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F1_FacadeWhole16"), 10900.9, -19274.9, 0.4, 174.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F1_FacadeWhole16"), 1222.5, -23909.2, 5.2, 159.5, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F1_FacadeWhole16"), -2280.0, -33609.2, 0.6, 163.7, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F1_FacadeWhole16"), 15064.8, -26741.0, 15.7, -165.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F2B_Facade12"), 20953.3, -25859.0, -7.2, -175.2, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F2B_Facade12"), 10572.3, -22759.6, 12.1, 174.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F2B_Facade12"), -1823.5, -32179.9, 2.5, 163.7, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F2C_Facade12"), 8412.2, -16938.5, -11.6, -8.7, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F2C_Facade12"), 4025.1, -16309.4, -14.0, 159.5, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F2C_Facade12"), 1714.8, -22491.8, 8.5, 159.5, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F2_Facade12"), 7715.8, -21755.0, -5.3, -6.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F2_Facade12"), 11176.5, -17867.1, 16.8, 171.3, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F2_Facade12"), 2262.6, -21308.7, 7.3, 159.5, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F2_Facade12"), 13399.1, -24740.8, -12.1, -142.5, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F2_Facade12"), 14879.6, -28573.2, 15.5, 88.8, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F3B_Facade20"), -1276.3, -30663.5, 7.3, 159.4, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F3B_Facade20"), 6220.0, -18034.7, 101.4, -88.4, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F3C_Facade20"), -607.5, -28671.5, 4.1, 159.4, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F3C_Facade20"), 6676.4, -20060.8, -6.7, 91.6, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F3_Facade20"), 17931.4, -24806.3, -9.5, 4.8, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F3_Facade20"), 10743.8, -21168.8, 15.8, 174.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F3_Facade20"), 593.9, -25704.4, 3.2, 159.4, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F3_Facade20"), 4579.5, -20201.1, 11.1, 91.6, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F3_Facade20"), 4596.3, -33587.4, 3.6, 52.5, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F4_Facade8"), 20781.6, -24869.8, -8.2, -175.2, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F4_Facade8"), 8579.2, -15952.4, -15.4, -8.7, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F4_Facade8"), 7715.0, -22861.0, -5.3, -6.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F4_Facade8"), 17741.8, -21410.3, -4.6, 4.8, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F4_Facade8"), 3345.1, -18083.6, -10.4, 159.5, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F4_Facade8"), 17090.9, -26853.8, 11.4, 1.7, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F5_FacadeLow12"), 7920.6, -18032.5, -1.9, -88.4, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F6_Gateway16"), 20659.7, -23575.5, -3.5, -175.2, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F6_Gateway16"), 11457.2, -15178.7, -3.8, 171.3, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F6_Gateway16"), 4323.5, -18186.4, -11.5, -88.4, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F7_Stub8"), 11709.5, -19330.7, 4.0, -93.3, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F7_Stub8"), 15854.5, -24249.1, 10.1, 91.7, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F7_Stub8"), 14057.1, -33783.0, 10.5, 177.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F8_Stub14"), 8047.8, -20281.7, -3.9, -6.0, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_F8_Stub14"), 13574.0, -18692.5, 4.0, -3.3, 1.00},
		{TEXT("Paris/Haussmann/Blueprints/BP_ParisHaus_P2_PartyWallLow"), 16322.5, -26722.1, 20.0, 91.7, 1.00},
		{TEXT("Paris/Haussmann/Cover/BP_ParisHeap_L"), 11777.1, -16561.9, 7.0, -69.8, 0.96},
		{TEXT("Paris/Haussmann/Cover/BP_ParisHeap_S"), 14022.9, -30342.8, 3.0, -151.0, 1.14},
		{TEXT("Paris/Haussmann/Cover/BP_ParisHeap_L"), 16883.3, -24718.2, 15.2, 69.0, 1.03},
		{TEXT("Paris/Haussmann/Cover/BP_ParisHeap_L"), 14659.2, -23151.5, -1.7, -76.1, 1.12},
		{TEXT("Paris/Haussmann/Cover/BP_ParisHeap_L"), 15571.1, -32691.0, 6.6, 142.7, 1.26},
		{TEXT("Paris/Haussmann/Cover/BP_ParisHeap_Zinc"), 13395.0, -23061.8, 9.4, -154.7, 0.99},
		{TEXT("Paris/Haussmann/Cover/BP_ParisHeap_S"), 13581.6, -21212.0, 12.0, 85.7, 1.04},
	};

	struct FPlace
	{
		double X;
		double Y;
		double Z;
		double Yaw;
	};

	// The air drop fields that the Soviets built in nine matches.
	constexpr FPlace DropFields[] = {
		{14154.09, -33959.10, 17.97, 0.0},
		{15470.12, -32521.72, -8.40, 90.0},
		{14498.44, -24357.44, -11.72, 180.0},
		{14500.49, -24359.86, -11.72, 180.0},
		{14493.08, -24351.13, -11.72, 180.0},
		{13875.22, -22263.37, 29.82, 180.0},
		{15304.50, -24198.86, 5.15, 90.0},
		{15495.05, -32461.08, -6.26, 90.0},
		{15277.78, -24165.49, 6.14, 90.0},
	};

	struct FSize
	{
		const TCHAR* Name;
		double HalfX;
		double HalfY;
		bool bIsDefence;
	};

	// Footprints of the Soviet recipes.
	constexpr FSize Sizes[] = {
		{TEXT("Rus_Bxp_RepairPost"), 700.0, 350.0, false},
		{TEXT("Rus_Building_Barracks_Concrete"), 1000.0, 530.0, false},
		{TEXT("Rus_Building_Factory_Concrete"), 1885.0, 1780.0, false},
		{TEXT("Rus_Building_SovietRefinery_G2_Concrete"), 2385.0, 2135.0, false},
		{TEXT("Rus_Building_ResearchCenter_Concrete"), 1790.0, 1810.0, false},
		{TEXT("Rus_Building_AssemblyYard_Concrete"), 3050.0, 1890.0, false},
		{TEXT("Rus_BXP_DShKPit"), 500.0, 500.0, true},
		{TEXT("Rus_BXP_53KPit"), 550.0, 550.0, true},
		{TEXT("Rus_BXP_120MortarPit"), 600.0, 600.0, true},
		{TEXT("Rus_BXP_BS3Pit"), 700.0, 700.0, true},
		{TEXT("Rus_BXP_MGBunker"), 450.0, 400.0, true},
		{TEXT("Rus_BXP_DomeBunker"), 820.0, 650.0, true},
		{TEXT("Rus_Bxp_ConstructionCrane_Concrete"), 1075.0, 1060.0, false},
		{TEXT("Rus_Bxp_ColdMortar_Concrete"), 1300.0, 660.0, false},
		{TEXT("Rus_Bxp_AirDropField_Concrete"), 2085.0, 1150.0, false},
		{TEXT("Rus_BXP_FuelDepot"), 1050.0, 1200.0, false},
		{TEXT("Rus_BXP_Bofors"), 560.0, 560.0, false},
		{TEXT("Rus_BXP_LongCamoBunker"), 1300.0, 780.0, false},
	};
}
