#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BXPConstructionRules/BXPConstructionRules.h"

namespace BxpConstructionRules
{
	// helper: return copy of rules with a footprint
	static FORCEINLINE FBxpConstructionRules WithFootprint(const FBxpConstructionRules& Base, float SizeX, float SizeY)
	{
		FBxpConstructionRules Out = Base;
		Out.Footprint.SizeX = SizeX;
		Out.Footprint.SizeY = SizeY;
		return Out;
	}

	static const FBxpConstructionRules FreeConstructionRules = FBxpConstructionRules(
		EBxpConstructionType::Free,
		true,
		true,
		NAME_None);
	static const FBxpConstructionRules SocketConstructionRules = FBxpConstructionRules(
		EBxpConstructionType::Socket,
		false,
		true,
		NAME_None);
	static const FBxpConstructionRules OriginConstructionRules = FBxpConstructionRules(
		EBxpConstructionType::AtBuildingOrigin,
		false,
		true,
		NAME_None);

	// Defines the Init All Game ConstructionRules data use for nomadic vehicles that can expand with Bxps.
	static const TMap<EBuildingExpansionType, FBxpConstructionRules> TGameBxpConstructionRules = {
		// --- German HQ examples ---
		{EBuildingExpansionType::BTX_GerHQRadar, WithFootprint(SocketConstructionRules, 500.f, 500.f)},
		{EBuildingExpansionType::BTX_GerHQPlatform, WithFootprint(SocketConstructionRules, 500.f, 500.f)},
		{EBuildingExpansionType::BTX_GerHQHarvester, WithFootprint(SocketConstructionRules, 500.f, 500.f)},
		{EBuildingExpansionType::BTX_GerHQRepairBay, WithFootprint(FreeConstructionRules, 700.f, 350.f)},
		{EBuildingExpansionType::BTX_GerHQTower, WithFootprint(OriginConstructionRules, 200.f, 200.f)},
		{EBuildingExpansionType::BTX_GerHQLaser, WithFootprint(SocketConstructionRules, 500.f, 500.f)},

		// Refinery Expansions.
		{EBuildingExpansionType::BTX_RefConverter, WithFootprint(SocketConstructionRules, 800.f, 400.f)},
		// The Kaskade spans the refinery's back rim: three columns over 6.3 m plus the glass bank, 1.7 m deep.
		{EBuildingExpansionType::BTX_RefKaskade, WithFootprint(OriginConstructionRules, 920.f, 350.f)},
		// The flak stand over the storage tanks: 8.3 m along the truck (stair to the rear legs), 5.3 m across (the deck).
		{EBuildingExpansionType::BTX_RefFlakStand, WithFootprint(OriginConstructionRules, 830.f, 530.f)},

		// Communication Center Expansions.
		// The observation post in socket space: 3.75 m out of the sandbag-wing end wall, 5.17 m along it.
		{EBuildingExpansionType::BTX_GerCommObservationPost, WithFootprint(SocketConstructionRules, 375.f, 517.f)},
		// Both nests sit on the wing ends of the building itself; each deck is a 4.3 m square.
		{EBuildingExpansionType::BTX_GerCommMG42Nests, WithFootprint(OriginConstructionRules, 430.f, 430.f)},
		// The requisition office hangs on the tower's south face: 3.05 m wide, 3.3 m out from the shaft (outriggers in).
		{EBuildingExpansionType::BTX_GerCommRequisitionOffice, WithFootprint(OriginConstructionRules, 305.f, 330.f)},
		// The cipher room's two portal frames span the inner yard: 5.8 m from the front portal's knee to the cable tie at
		// the antenna block, 5.7 m from the left pillars' piers on the band to the right columns.
		{EBuildingExpansionType::BTX_GerCommCipherRoom, WithFootprint(OriginConstructionRules, 580.f, 570.f)},

		// Ger Light Factory Expansions.
		// The cooling tower and drum back-left of the forge: 3.9 m from the leg ring's front crib to the pump skid, 6.25 m
		// from the ladder cage to the switch cabinet (the cable span to the back arch is left out).
		{EBuildingExpansionType::BTX_GerLFactoryRadixiteReactor, WithFootprint(OriginConstructionRules, 395.f, 625.f)},
		// The glass receiver bank front-left of the forge: 6.0 m from the manifold to the back post, 5.3 m from the kerb to
		// the ladder cage (the feed pipe into the arch flank is left out).
		{EBuildingExpansionType::BTX_GerLFactoryFuelStorage, WithFootprint(OriginConstructionRules, 600.f, 530.f)},
		// The Schreck frame over the front arch: 6.4 m from the roof rib to the ladder, 9.7 m between the hoop footings.
		{EBuildingExpansionType::BTX_GerForgeSchreckFrame, WithFootprint(OriginConstructionRules, 640.f, 970.f)},

		// Ger Metal Vault Expansions.
		// The smelter tower, wheel rack and link pallet behind the truck: 4.0 m along the truck, 5.8 m across.
		{EBuildingExpansionType::BTX_GerMetalVaultSmelter, WithFootprint(OriginConstructionRules, 400.f, 580.f)},

		// Ger Barracks Expansions.
		// The switchyard on the tent's left: 7.45 m from the sandbag kerb to the switch cabinet, 4.33 m from the core's
		// stool to the cable post (the span into the tent wall is left out).
		{EBuildingExpansionType::BTX_GerBarracksRadixReactor, WithFootprint(OriginConstructionRules, 745.f, 435.f)},
		{EBuildingExpansionType::BTX_GerBarrackFuelCell, WithFootprint(OriginConstructionRules, 500.f, 300.f)},
		// The sniper loft behind the reactor's spot: 3.9 m from the back bent's foot bags to the landing's front posts,
		// 4.55 m from the gangway's landing to the left foot bags (mesh bounds X -778..-387, Y 223..677 cm).
		{EBuildingExpansionType::BTX_GerBarracksSniperLoft, WithFootprint(OriginConstructionRules, 395.f, 455.f)},

		// Ger Mechanized Depot Expansions.
		// The radio van in the slot beside the container, its aerial tower on the top crate: 8.8 m from the tower
		// sleepers to the van's nose, 2.25 m across the van and its camo net (mesh bounds X -598..280, Y -360..-138 cm).
		{EBuildingExpansionType::BTX_GerMechDepotRadioVan, WithFootprint(OriginConstructionRules, 880.f, 225.f)},
		// The Wurfrahmen lean-to along the container's right side: 6.8 m along the 251, 4.7 m from the wall posts to the
		// fitted side unit (mesh bounds X -883..-207, Y -817..-349 cm).
		{EBuildingExpansionType::BTX_GerMechDepotWurfrahmenShop, WithFootprint(OriginConstructionRules, 680.f, 470.f)},

		// Ger Medium Tank Factory Expansions.
		// The Schuerzen loft on the west roof strip and the davit on the hall's front-east corner: 5.6 m from the loft's
		// back rafters to the hood over the bay, 5.3 m from the hood to the store rail's north end (mesh bounds incl. the
		// moving pieces at row 0: X -994..-430, Y 165..698 cm).
		{EBuildingExpansionType::BTX_GerMedFactorySchuerzenRack, WithFootprint(OriginConstructionRules, 565.f, 535.f)},

		// Ger Experimental Units Factory Expansions.
		// The Pantherturm casemate over the left trench wall's end with its stair and landing, the crane on the wall crest,
		// the ground bunker and the ammo box: 9.8 m from the casemate's front to the bunker's crates, 6.3 m from the stair
		// rail to the casemate's lane side (mesh bounds without the cable run to the factory: X 71..1047, Y 275..904 cm).
		{EBuildingExpansionType::BTX_GerExperimentalPantherturm, WithFootprint(OriginConstructionRules, 976.f, 629.f)},

		// Ger Gamma Facility Expansions.
		// The cannon's bridge over the cab: 2.4 m along the truck, 3.7 m across with the ladder.
		{EBuildingExpansionType::BTX_GerGammaRadixiteCannon, WithFootprint(OriginConstructionRules, 240.f, 370.f)},

		// --- Free-placed defenses ---
		// Note that the default construction grid square is 200 in size.
		{EBuildingExpansionType::BTX_37mmFlak, WithFootprint(FreeConstructionRules, 600.f, 600.f)},
		{EBuildingExpansionType::BTX_GerRepairPost, WithFootprint(FreeConstructionRules, 700.f, 350.f)},
		{EBuildingExpansionType::BTX_RusRepairPost, WithFootprint(FreeConstructionRules, 700.f, 350.f)},
		{EBuildingExpansionType::BTX_20mmFlak, WithFootprint(FreeConstructionRules, 300.f, 300.f)},
		{EBuildingExpansionType::BXT_88mmFlak, WithFootprint(FreeConstructionRules, 600.f, 600.f)},
		{EBuildingExpansionType::BTX_Pak38, WithFootprint(FreeConstructionRules, 500.f, 500.f)},
		{EBuildingExpansionType::BTX_LeFH_150mm, WithFootprint(FreeConstructionRules, 800.f, 800.f)},
		// Turntable gun pit: the B-4 trail sweeps a 6 m circle inside a 20 m earth berm.
		{EBuildingExpansionType::BTX_RusB4HowitzerPit, WithFootprint(FreeConstructionRules, 2000.f, 2000.f)},
		// The plates of the rail guns, as in ShieldRailBuildings.
		{EBuildingExpansionType::BTX_RusRailTurret180, WithFootprint(FreeConstructionRules, 3200.f, 2600.f)},
		{EBuildingExpansionType::BTX_RusRailB4Mound, WithFootprint(FreeConstructionRules, 3560.f, 2280.f)},
		{EBuildingExpansionType::BTX_RusRailKatyusha, WithFootprint(FreeConstructionRules, 3500.f, 2700.f)},
		{EBuildingExpansionType::BTX_RusRailBarrelThrower, WithFootprint(FreeConstructionRules, 4200.f, 2800.f)},
		{EBuildingExpansionType::BTX_RusRailCraneYard, WithFootprint(FreeConstructionRules, 2600.f, 2400.f)},
		{EBuildingExpansionType::BTX_RusRailMagazine, WithFootprint(FreeConstructionRules, 3300.f, 2900.f)},
		{EBuildingExpansionType::BTX_RusRailRoundhouse, WithFootprint(FreeConstructionRules, 4000.f, 4000.f)},
		{EBuildingExpansionType::BTX_RusRailGunWorks, WithFootprint(FreeConstructionRules, 2400.f, 1800.f)},
		{EBuildingExpansionType::BTX_RusRailGuardsHouse, WithFootprint(FreeConstructionRules, 2000.f, 1800.f)},
		// Their places on the plate of the HQ, as in ShieldRailHQBays.
		{EBuildingExpansionType::BTX_RusRailRepairBay, WithFootprint(FreeConstructionRules, 1100.f, 1200.f)},
		{EBuildingExpansionType::BTX_RusRailMedBay, WithFootprint(FreeConstructionRules, 800.f, 900.f)},
		{EBuildingExpansionType::BTX_GerCapturedB4Pit, WithFootprint(FreeConstructionRules, 2000.f, 2000.f)},
		{EBuildingExpansionType::BTX_RusTurretPillbox, WithFootprint(FreeConstructionRules, 900.f, 900.f)},
		// Raised Pak pit (2026-12-15): a 13 m concrete drum with five slab feet reaching out to about 8.8 m.
		{EBuildingExpansionType::BTX_GerPak40Pit, WithFootprint(FreeConstructionRules, 1800.f, 1800.f)},
		{EBuildingExpansionType::BTX_GerLeFH18Pit, WithFootprint(FreeConstructionRules, 1400.f, 1400.f)},
		{EBuildingExpansionType::BTX_GerSFH18Pit, WithFootprint(FreeConstructionRules, 1400.f, 1400.f)},
		// Small round MG pit: 2.8 m inside the bags, the earth berm runs out to about 7 m across.
		{EBuildingExpansionType::BTX_RusDShKPit, WithFootprint(FreeConstructionRules, 800.f, 800.f)},
		// Small round Ampulomet pit, a little wider than the MG pit for the gun table and the ampoule crates.
		{EBuildingExpansionType::BTX_RusAmpulometPit, WithFootprint(FreeConstructionRules, 900.f, 900.f)},
		// The 53-K and its trails inside a bag ring several bags thick.
		{EBuildingExpansionType::BTX_Rus53KPit, WithFootprint(FreeConstructionRules, 1150.f, 1150.f)},
		// The same gun held to a 90 degree arc: only that wedge is swept, so a small square wall holds it.
		{EBuildingExpansionType::BTX_Rus53KSectorPit, WithFootprint(FreeConstructionRules, 920.f, 920.f)},
		// The off-centre 36.6 m bunker requires a 40 x 30 m footprint around its origin.
		{EBuildingExpansionType::BTX_RusTripleCrownBunker, WithFootprint(FreeConstructionRules, 4000.f, 3000.f)},
		// Same emplacement as the B-4 pit.
		{EBuildingExpansionType::BTX_RusML20Pit, WithFootprint(FreeConstructionRules, 2000.f, 2000.f)},
		// The BS-3 turns a full circle with its wide trails inside a square bag wall.
		{EBuildingExpansionType::BTX_RusBS3Pit, WithFootprint(FreeConstructionRules, 1300.f, 1300.f)},
		// The Flak 37 pit stands on a 12.9 m square concrete plinth (2026-12-15); the trench enters a cut at its rear.
		{EBuildingExpansionType::BTX_GerFlak37Pit, WithFootprint(FreeConstructionRules, 1400.f, 1400.f)},
		// Small field defenses: the Puppchen's 4 m bag ring with its ammo boxes, the Panzerschreck's 3.3 m foxhole.
		{EBuildingExpansionType::BTX_GerPuppchenPit, WithFootprint(FreeConstructionRules, 500.f, 500.f)},
		// The Soviet pits a player with a Shield rail base can dig.
		{EBuildingExpansionType::BTX_RusDShKPit, WithFootprint(FreeConstructionRules, 800.f, 800.f)},
		{EBuildingExpansionType::BTX_Rus53KPit, WithFootprint(FreeConstructionRules, 1000.f, 1000.f)},
		{EBuildingExpansionType::BTX_GerPanzerschreckPit, WithFootprint(FreeConstructionRules, 400.f, 400.f)},
		// Two four-metre-spaced MG rings plus their shared ammunition corridor fill an approximately 8 m square.
		// MG tower: deck 3.5 m across, claw foot reaching 3 m behind it.
		{EBuildingExpansionType::BTX_GerTwinMG42Pit, WithFootprint(FreeConstructionRules, 500.f, 400.f)},
		// The concrete block is 10.8 m across at its foot; the props and the rear ladder stand just outside it.
		{EBuildingExpansionType::BTX_GerRailPakBunker, WithFootprint(FreeConstructionRules, 1250.f, 1250.f)},
		// Footprints from the bunker meshes' bounds (Flakstand 14.7 x 17.3 m, Flakvierling 9.5 x 9.2 m, 38(t) 7.0 x 7.0 m).
		{EBuildingExpansionType::BTX_GerFlak88Bunker, WithFootprint(FreeConstructionRules, 1500.f, 1750.f)},
		{EBuildingExpansionType::BTX_GerFlakvierlingBunker, WithFootprint(FreeConstructionRules, 960.f, 940.f)},
		{EBuildingExpansionType::BTX_GerPZ38TBunker, WithFootprint(FreeConstructionRules, 720.f, 720.f)},
		// The supply crane's cross-shaped sandbag yard is 15.5 m across both ways (6 m arms); the boom stays inside it.
		{EBuildingExpansionType::BTX_GerSupplyCrane, WithFootprint(FreeConstructionRules, 1600.f, 1600.f)},
		// The square bag walls are 9.5 m across; the ammo niche bulges 1.2 m out of the left wall.
		{EBuildingExpansionType::BTX_GerFlak88Pit, WithFootprint(FreeConstructionRules, 1200.f, 1200.f)},
		// Compact square mortar pits whose walls are approximately 9 m across.
		{EBuildingExpansionType::BTX_GerMortarPit, WithFootprint(FreeConstructionRules, 1000.f, 1000.f)},
		{EBuildingExpansionType::BTX_Rus120MortarPit, WithFootprint(FreeConstructionRules, 1000.f, 1000.f)},
		{EBuildingExpansionType::BTX_GerMarderStugFactory, WithFootprint(FreeConstructionRules, 800.f, 800.f)},
		// The assembly yard platform with its exit ramp and the casemate's glacis: 43.9 x 32.4 m, its origin 1.65 m
		// behind the middle, so the footprint is sized to twice the far half (23.6 m forward).
		{EBuildingExpansionType::BTX_RusAssemblyYard, WithFootprint(FreeConstructionRules, 4800.f, 3300.f)},

		// The Living Heart: roots to 10.2 m and its ground ring to 11.2 m from the middle.
		{EBuildingExpansionType::BTX_PD_Heart, WithFootprint(FreeConstructionRules, 2250.f, 2250.f)},
		// The Nest: pegs to 3.5 m and its ground ring to 4.7 m from the middle.
		{EBuildingExpansionType::BTX_PD_Nest, WithFootprint(FreeConstructionRules, 900.f, 900.f)},
		// The Worm Well: roots and slabs to 7.6 m from the middle.
		{EBuildingExpansionType::BTX_PD_WormWell, WithFootprint(FreeConstructionRules, 1550.f, 1550.f)},
		// The Glass Kiln: body and roots to 7.5 m from the middle.
		{EBuildingExpansionType::BTX_PD_GlassKiln, WithFootprint(FreeConstructionRules, 1550.f, 1550.f)},
		// The Cloud Chimney: roots to 5.5 m from the middle, columns to 7 m when they hang limp.
		{EBuildingExpansionType::BTX_PD_CloudChimney, WithFootprint(FreeConstructionRules, 1450.f, 1450.f)},
		{EBuildingExpansionType::BTX_PD_NerveKnot, WithFootprint(FreeConstructionRules, 1450.f, 1450.f)},

		// --- solar  ---
		// The radixite solar trailer snaps to the Gamma Facility's BXP_L / BXP_R side sockets (4.5 m out, 4 m along the wall).
		{EBuildingExpansionType::BXT_SolarLarge, WithFootprint(SocketConstructionRules, 450.f, 500.f)},
		{EBuildingExpansionType::BXT_SolarSmall, WithFootprint(FreeConstructionRules, 300.f, 300.f)},
	};
}
