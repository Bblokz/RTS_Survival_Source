#include "RTSLiveFixture.h"

#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergePair.h"
#include "../RTSNetSmokeDriveSite.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.h"
#include "../../Start/RTSMatchStart.h"
#include "../../State/RTSNetStateChannel.h"
#include "../../Orders/RTSOrderSession.h"
#include "../../Players/RTSOwnerSession.h"
#include "NavigationSystem.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"

namespace RTSLive
{
	using T = ERTSPlayerCommandType;
	using K = ERTSUnitOrderKind;
	constexpr auto Metal = ERTSResourceType::Resource_Metal;
	constexpr auto Study = ETechnology::Tech_ScavengingSpeed;
	constexpr auto PrivateStudy = ETechnology::Tech_LongRangeCalibration;
	constexpr auto Tank = TEXT("GroundVehicles/TrackBasedVehicle/Ger_Light/PanzerII_Luchs/Ger_Vehicle_PanzerII_Luchs");
	constexpr auto Truck = TEXT("GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck");
	constexpr auto Mine = TEXT("Squads/FieldConstructions/Mines/Ger_AntiInfantry_FieldMine");
	constexpr float Settle = 6.f;
	constexpr float RevealAt = 22.f;
	constexpr float DropAt = 25.f;
	constexpr double SampleInterval = .5;

	AActor* Place(UWorld& World, const FString& Path, const FVector& Position, const uint8 Player)
	{
		const FString ClassName = TEXT("/Game/RTS_Survival/Blueprints/") + Path + TEXT(".") + FPaths::GetCleanFilename(Path) + TEXT("_C");
		auto* UnitClass = LoadClass<AActor>(nullptr, *ClassName);
		return UnitClass ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, UnitClass, FTransform(Position), Player) : nullptr;
	}

	bool Train(AActor& Producer, FRTSOrderIntent& Intent)
	{
		const auto Trainers = FRTSOrderResolver::Trainers(Producer);
		for (int32 Index = 0; Index < Trainers.Num(); ++Index)
		{
			const auto* Trainer = Trainers[Index];
			if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain())
			{
				continue;
			}
			const auto Options = Trainer->GetTrainingOptions();
			const int32 Slot = Options.IndexOfByPredicate([](const FTrainingOption& Option)
			{
				return Option.UnitType == EAllUnitType::UNType_Tank;
			});
			if (Slot != INDEX_NONE)
			{
				Intent.Type = T::TrainerQueueAdd;
				Intent.Option = uint16(Slot);
				Intent.Component = uint16(Index);
				return true;
			}
		}
		return false;
	}
}

bool FRTSLiveFixture::Spawn(UWorld& World)
{
	using namespace RTSLive;
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	if (not Nav)
	{
		return false;
	}
	const auto Site = RTSNetSmoke::GetSmallDriveSite(World, *Nav, FPlatformTime::Seconds());
	if (not Site.bIsFound)
	{
		return false;
	}
	M_Site = Site.Anchor;
	constexpr double Lane = 1800.;
	M_Tank = Place(World, Tank, M_Site, FRTSMatchSlots::Guest);
	M_HostTank = Place(World, Tank, M_Site + FVector(0, -Lane, 0), FRTSMatchSlots::Host);
	if (Scenario == TEXT("VisionLive"))
	{
		M_Mine = Place(World, Mine, M_Site + FVector(Lane, 0, 0), FRTSMatchSlots::Soviet);
		if (auto* Hazard = Cast<AFieldMine>(M_Mine.Get()))
		{
			Hazard->ConcealMine();
		}
	}
	else if (not Scenario.StartsWith(TEXT("Resume")))
	{
		M_Truck = Place(World, Truck, M_Site + FVector(0, Lane, 0), FRTSMatchSlots::Guest);
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE spawn tank=%s ally=%s truck=%s mine=%s"),
		*GetNameSafe(M_Tank.Get()), *GetNameSafe(M_HostTank.Get()), *GetNameSafe(M_Truck.Get()), *GetNameSafe(M_Mine.Get()));
	return true;
}

void FRTSLiveFixture::Step(UWorld& World)
{
	auto* Start = FRTSMatchStart::Find(&World);
	if (Start && Start->bHost && bM_Spawned)
	{
		RTSNetSmoke::TickDriveSiteCamera(World, FPlatformTime::Seconds());
	}
	if (not Start || not Start->Orders || not Start->Vision || World.GetTimeSeconds() < RTSLive::Settle
		|| World.GetTimeSeconds() < M_Due)
	{
		return;
	}
	M_Due = World.GetTimeSeconds() + RTSLive::SampleInterval;
	if (Scenario == TEXT("OrdersLive") && not M_Apartment.Get())
	{
		WindowFixture(World, Start->bHost);
	}
	if (Start->bHost && not bM_Spawned)
	{
		bM_Spawned = Spawn(World);
		M_Due += 3.;
		return;
	}
	if (Scenario == TEXT("VisionLive"))
	{
		Vision(*Start, World);
		return;
	}
	if (Scenario.StartsWith(TEXT("Resume")))
	{
		Return(*Start, World);
		return;
	}
	if (not Start->bHost && Start->Owner && Start->Owner->Mirror.Ready())
	{
		const auto& Frame = Start->Owner->Mirror.Frame();
		const auto* Funds = FRTSPlayerStates::GetResourceManagerOfPlayer(&World, FRTSMatchSlots::Guest);
		int32 Checked = 0;
		int32 Drift = 0;
		for (const auto& Pair : Frame.Values)
		{
			if (Pair.Key.Field != EOwnerField::Resource)
			{
				continue;
			}
			++Checked;
			Drift += int32(not IsValid(Funds) || Funds->GetResourceAmount(ERTSResourceType(Pair.Key.Id)) != Pair.Value.Amount);
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE wallet rev=%u checked=%d drift=%d"), Frame.Revision, Checked, Drift);
		return;
	}
	if (Start->bHost && Start->Owner && Start->Owner->Remote.Phase == EOwnerPhase::Interactive)
	{
		if (Scenario == TEXT("OwnerLive") && M_Next == 0)
		{
			Research(World);
		}
		Orders(*Start, World);
	}
}

bool FRTSLiveFixture::Submit(FRTSMatchStart& Start, const TCHAR* Name, FRTSOrderIntent& Intent)
{
	if (not Start.Orders->SendFixture(Start, Intent))
	{
		return false;
	}
	++M_Next;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE sent name=%s id=%d at=%lld"),
		Name, M_Next, RTSStart::Now());
	return true;
}

void FRTSLiveFixture::Orders(FRTSMatchStart& Start, UWorld& World)
{
	using namespace RTSLive;
	enum { Foreign, Stale, Move, Shift, Stop, Attack, Ability, Build, TrainUnit, Done };
	constexpr const TCHAR* Names[] = {TEXT("foreign"), TEXT("stale"), TEXT("move"), TEXT("shift"), TEXT("stop"),
		TEXT("attack"), TEXT("ability"), TEXT("build"), TEXT("train")};
	if (M_Next >= Done)
	{
		Research(World);
		if (Scenario == TEXT("OrdersLive") && M_Next <= Done + int32(EWindowOrder::MissingApartment))
		{
			WindowOrders(Start, EWindowOrder(M_Next - Done));
		}
		return;
	}
	auto* Actor = M_Next >= Build ? M_Truck.Get() : M_Next == Foreign ? M_HostTank.Get() : M_Tank.Get();
	FRTSOrderIntent Intent;
	auto* Stream = Start.Channel.Get();
	if (not Stream || not Actor || not Start.Orders->Resolver.Lookup(*Stream, Actor, Intent.Sources.AddDefaulted_GetRef()))
	{
		return;
	}
	constexpr double Distance = 1650.;
	Intent.Flags = M_Next == Shift ? 0 : RTSPlayerCommandFlags::ResetQueue;
	Intent.Point = M_Site + FVector(Distance, M_Next == Shift ? -Distance : 0., 0.);
	if (M_Next == Stale)
	{
		++Intent.Sources[0].Incarnation;
	}
	if (M_Next >= Stop)
	{
		Intent.Type = T::UnitOrder;
		Intent.Kind = M_Next == Stop ? K::StopCommand : M_Next == Attack ? K::AttackGround : K::DigIn;
	}
	if (M_Next == Build)
	{
		Intent.Kind = K::CreateBuildingAtLocation;
		Intent.Point = M_Site + FVector(-Distance, Distance, 0.);
	}
	if (M_Next == TrainUnit)
	{
		Intent = FRTSOrderIntent();
		if (not Train(*Actor, Intent) || not Start.Orders->Resolver.Lookup(*Stream, Actor, Intent.Sources.AddDefaulted_GetRef()))
		{
			return;
		}
	}
	constexpr double EffectWindow = 2.;
	if (Submit(Start, Names[M_Next], Intent) && M_Next != Shift)
	{
		M_Due += EffectWindow;
	}
}

void FRTSLiveFixture::Research(UWorld& World)
{
	using namespace RTSLive;
	if (bM_Research)
	{
		return;
	}
	auto* Tech = FRTSPlayerStates::GetTechManagerOfPlayer(&World, FRTSMatchSlots::Guest);
	auto* Host = FRTSPlayerStates::GetTechManagerOfPlayer(&World, FRTSMatchSlots::Host);
	if (not IsValid(Tech) || not IsValid(Host))
	{
		return;
	}
	constexpr float Duration = 12.f;
	constexpr int32 Price = 37;
	TMap<ERTSResourceType, int32> Cost;
	Cost.Add(Metal, Price);
	const bool bPaid = Tech->TryPayAndStartResearch(Study, Cost, Duration);
	const bool bPrivate = Host->TryPayAndStartResearch(PrivateStudy, {}, Duration);
	bM_Research = true;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE research paid=%d private=%d"), int32(bPaid), int32(bPrivate));
}

void FRTSLiveFixture::Sample(const FRTSMatchStart& Start, const FOwnerFrame& Frame)
{
	using namespace RTSLive;
	const auto* Wallet = Frame.Values.Find({EOwnerField::Resource, 0, uint32(Metal)});
	int32 Jobs = 0, Orders = 0, Leaks = 0;
	for (const auto& Pair : Frame.Values)
	{
		const auto& Key = Pair.Key;
		Jobs += int32(Key.Field == EOwnerField::Job);
		Orders += int32(Key.Field == EOwnerField::Order);
		Leaks += int32((Key.Field == EOwnerField::Research || Key.Field == EOwnerField::Pending) && Key.Id == uint32(PrivateStudy));
	}
	const auto* Pending = Frame.Values.Find({EOwnerField::Pending, 0, uint32(Study)});
	const bool bPending = Pending != nullptr;
	const bool bDone = Frame.Values.Contains({EOwnerField::Research, 0, uint32(Study)});
	auto* World = Start.World.Get();
	const auto* Funds = FRTSPlayerStates::GetResourceManagerOfPlayer(World, FRTSMatchSlots::Guest);
	const auto* Tech = FRTSPlayerStates::GetTechManagerOfPlayer(World, FRTSMatchSlots::Guest);
	bool bMatches = IsValid(Funds) && Wallet && IsValid(Tech)
		&& Tech->GetIsResearchInProgress(Study) == (Pending && Pending->Timer.Duration != 0)
		&& Tech->GetIsTechnologyResearchedOrPending(Study) == (bDone || (Pending && Pending->Timer.Duration == 0))
		&& Tech->HasTechResearched(Study) == bDone;
	TArray<FOwnerKey> Keys;
	Frame.Values.GetKeys(Keys);
	Keys.Sort();
	FString Balances;
	for (const auto& Key : Keys)
	{
		if (Key.Field == EOwnerField::Resource)
		{
			const int32 Amount = Frame.Values.FindChecked(Key).Amount;
			Balances += FString::Printf(TEXT("%u:%d,"), Key.Id, Amount);
			bMatches &= IsValid(Funds) && Funds->GetResourceAmount(ERTSResourceType(Key.Id)) == Amount;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE frame rev=%u digest=%s metal=%d jobs=%d orders=%d pending=%d done=%d leaks=%d at=%lld matches=%d balances=%s"),
		Frame.Revision, *Frame.Digest(), Wallet ? Wallet->Amount : -1, Jobs, Orders, int32(bPending), int32(bDone), Leaks, RTSStart::Now(), int32(bMatches), *Balances);
}

void FRTSLiveFixture::Vision(FRTSMatchStart& Start, UWorld& World)
{
	using namespace RTSLive;
	auto* Hazard = Cast<AFieldMine>(M_Mine.Get());
	if (not Start.bHost)
	{
		for (TActorIterator<AFieldMine> It(&World); It; ++It)
		{
			if (FRTSOrderResolver::Owner(**It) == FRTSMatchSlots::Soviet)
			{
				Hazard = *It;
				break;
			}
		}
	}
	if (not IsValid(Hazard))
	{
		return;
	}
	auto& Sight = *Start.Vision;
	if (Start.bHost && not bM_Revealed && World.GetTimeSeconds() >= RevealAt)
	{
		bM_Revealed = Sight.Reveal(*Hazard, FRTSMatchSlots::Guest, 0);
		if (bM_Revealed)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE reveal at=%lld"), RTSStart::Now());
		}
	}
	const FVector2D Center(Hazard->GetActorLocation());
	constexpr double Spacing = 1800.;
	const FVector2D Points[] = {Center, Center - FVector2D(Spacing, 0), Center - FVector2D(Spacing, Spacing),
		Center + FVector2D(Spacing * 5, Spacing * 5), Center - FVector2D(Spacing * 5, Spacing * 5)};
	uint32 Bits = 0, Sources = 0;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Points); ++Index)
	{
		Bits |= uint32(Sight.Visible(Points[Index])) << Index;
	}
	for (const auto& Source : Sight.Sources())
	{
		// Ambient P1/P2 actors on this map do not establish that the spawned tanks joined the grid.
		constexpr double RegistrationRadius = 400.;
		const int32 Cell = Source.Owner == FRTSMatchSlots::Guest ? 1 : 2;
		if (Source.Radius > 0 && (Source.Owner == FRTSMatchSlots::Host || Source.Owner == FRTSMatchSlots::Guest)
			&& FVector2D::Distance(Source.Location, Points[Cell]) <= RegistrationRadius)
		{
			Sources |= uint32(Source.Owner);
		}
	}
	const bool bVisible = Start.bHost ? Sight.CanTarget(*Hazard, FRTSMatchSlots::Guest) : Sight.Eligible(Hazard);
	if (Sources != (FRTSMatchSlots::Host | FRTSMatchSlots::Guest))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE registering sources=%u mine=%d at=%lld"),
			Sources, int32(bVisible), RTSStart::Now());
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE cells x=%.0f y=%.0f bits=%u sources=%u mine=%d at=%lld"),
		Center.X, Center.Y, Bits, Sources, int32(bVisible), RTSStart::Now());
}

void FRTSLiveFixture::Return(FRTSMatchStart& Start, UWorld& World)
{
	if (not Start.Resume || not Start.Owner)
	{
		return;
	}
	auto& Session = *Start.Resume;
	auto* Tank = M_Tank.Get();
	if (Start.bHost && not bM_KillReady && World.GetTimeSeconds() >= RTSLive::DropAt && Tank
		&& Start.Owner->Remote.Phase == EOwnerPhase::Interactive && UPDMergePair::AllowsSmokeDrop(World))
	{
		bM_KillReady = true;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE kill at=%lld tick=%u"), RTSStart::Now(), Start.SimulationTick());
	}
	if (not bM_KillReady || not Start.bHost || not Tank)
	{
		return;
	}
	const bool bDelegated = Session.Host.Phase == ERTSReturnPhase::Delegated;
	if (not bDelegated && (Session.Host.Generation <= 1 || Start.Owner->Remote.Phase != EOwnerPhase::Interactive))
	{
		return;
	}
	if (M_Next)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE continued tick=%u distance=%.1f at=%lld"),
			Start.SimulationTick(), FVector::Dist2D(M_Site, Tank->GetActorLocation()), RTSStart::Now());
		return;
	}
	FRTSPlayerCommand Move;
	Move.Type = ERTSPlayerCommandType::MoveUnits;
	Move.SetFlag(RTSPlayerCommandFlags::ResetQueue, true);
	Move.Units.AddDefaulted_GetRef().Unit.Actor = Tank;
	constexpr double Offset = 1500.;
	Move.Location = M_Site + FVector(Offset, 0, 0);
	if (not bDelegated)
	{
		FRTSOrderIntent Intent;
		if (Start.Channel.Get() && Start.Orders->Resolver.Build(Start.Channel.Get(), Move, Intent))
		{
			Submit(Start, TEXT("return"), Intent);
		}
		return;
	}
	auto* Controller = Cast<ACPPController>(World.GetFirstPlayerController());
	if (Controller && Start.Orders->SubmitIntent(*Controller, Move))
	{
		++M_Next;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE takeover tick=%u at=%lld"), Start.SimulationTick(), RTSStart::Now());
	}
}
#endif
