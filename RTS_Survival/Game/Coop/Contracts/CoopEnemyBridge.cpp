#include "CoopEnemyBridge.h"
#include "CoopMatchContext.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "../../Net/Start/RTSMatchStart.h"
#include "../../Net/Lobby/RTSCoopMatchSetup.h"
#include "../../Net/State/RTSNetStateChannel.h"
#include "../../Net/Players/RTSOwnerSession.h"
#include "../../Net/Players/RTSSeatAuthority.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"

namespace CoopBindings
{
	TOptional<EBerlinTarget> Target(const FName Key)
	{
		static const TMap<FName, EBerlinTarget> Keys =
		{
			{TEXT("RY_Target_Ramp"), EBerlinTarget::Ramp},
			{TEXT("RY_Target_SwitchTower"), EBerlinTarget::SwitchTower},
			{TEXT("Coop.Forge.Drill"), EBerlinTarget::Drill},
			{TEXT("Coop.Forge.Cooling"), EBerlinTarget::Cooling},
			{TEXT("Coop.Forge.Bunker"), EBerlinTarget::Bunker}
		};
		if (const auto* Kind = Keys.Find(Key))
		{
			return *Kind;
		}
		if (Key.ToString().StartsWith(TEXT("RT_Base_Rus_Building_Factory_")))
		{
			return EBerlinTarget::Factory;
		}
		return {};
	}

	bool Link(FCoopMatchContext& Context, FCoopEnemyBindings& Map, const FCoopMapLink& Binding)
	{
		auto* Actor = Binding.Target.Get();
		if (not Actor)
		{
			return false;
		}
		if (Binding.Key.ToString().StartsWith(TEXT("Coop.SovietField.")))
		{
			Map.Fields.Add(Actor);
		}
		if (Actor->IsA<ABuildingExpansion>() && FRTSPlayers::GetOwningPlayerOfActor(Actor) == CoopEnemy::Soviet)
		{
			Map.Buildings.AddUnique(Actor);
		}
		const auto Kind = Target(Binding.Key);
		if (not Kind.IsSet())
		{
			return true;
		}
		if (Context.Targets.Contains(Actor))
		{
			return false;
		}
		const uint64 Identity = uint64(Context.Targets.Num()) + 1;
		Context.Targets.Add(Actor, Identity);
		return Context.Missions.Facts.Bind(Identity, Kind.GetValue());
	}

	TArray<FVector> AttackRoute(const ACoopBerlinBindings& Root, const FName Id,
		const FCoopRecipe& Recipe, const int32 Site)
	{
		static const TMap<FName, FString> Branches =
		{
			{TEXT("BerlinPatrol_Central"), TEXT("Centre")},
			{TEXT("BerlinPatrol_North"), TEXT("North")},
			{TEXT("BerlinPatrol_South"), TEXT("South")},
			{TEXT("RY_Rail_Main"), TEXT("Rail")}
		};
		const auto* Branch = Branches.Find(Id);
		const FString Prefix = Branch ? *Branch : Recipe.Route;
		auto Path = Root.Route(*FString::Printf(TEXT("%s%d"), *Prefix, Site));
		if (Path.IsEmpty())
		{
			Path = Root.Route(*Recipe.Route);
		}
		if (Recipe.Group != ECoopGroup::Rail)
		{
			return Path;
		}
		auto Approach = Recipe.Schedule.Approach;
		Approach.Append(Path);
		return Approach;
	}

	/** Names a refused unit with its type, so one start reports every unit without a combat value. */
	FString Describe(const FCoopMapLink& Link)
	{
		const auto* Actor = Link.Target.Get();
		const auto* Unit = Actor ? Actor->FindComponentByClass<URTSComponent>() : nullptr;
		const FString Type = Unit
			? CoopBridge::Name(FTrainingOption(Unit->GetUnitType(), uint8(Unit->GetUnitSubType())))
			: FString(TEXT("missing"));
		return FString::Printf(TEXT("%s=%s"), *Link.Key.ToString(), *Type);
	}

	bool Register(FCoopEnemyPolicy& Policy, const FCoopMapLink& Link)
	{
		auto* Actor = Link.Target.Get();
		if (not Actor)
		{
			return false;
		}
		if (Actor->ActorHasTag(TEXT("Coop.Mount")))
		{
			Policy.RecordMount(*Actor);
		}
		const bool bPost = Actor->ActorHasTag(TEXT("Coop.Post"));
		const bool bPatrol = Actor->ActorHasTag(TEXT("Coop.Trained"));
		if (not bPost && not bPatrol && not Actor->ActorHasTag(TEXT("Coop.Guard")))
		{
			return true;
		}
		if (const auto* Soldier = Cast<ASquadUnit>(Actor); Soldier && not Soldier->GetHasSquadController())
		{
			// A lone soldier keeps its placed post: neither the army nor the fallback can order it.
			return true;
		}
		auto* Unit = Actor->FindComponentByClass<URTSComponent>();
		const auto Issuer = bPost ? ECoopIssuer::FixedPost : bPatrol ? ECoopIssuer::ScriptPatrol : ECoopIssuer::Army;
		return Unit && Policy.BindPlaced(Link.Key, Actor,
			FTrainingOption(Unit->GetUnitType(), uint8(Unit->GetUnitSubType())), Issuer);
	}
}

bool FCoopMatchContext::StartEnemy(ACoopBerlinBindings& Root, const FRTSCoopMatchSetup& Setup)
{
	auto* Map = Root.Definition.Get();
	auto* Home = Root.Home().Get();
	auto* Seat = ARTSSeatAuthority::Find(&Root);
	auto* Viewer = Start.Owner->Local.Endpoint.Get();
	auto* Abilities = Viewer ? Viewer->GetGlobalAbilitiesManager() : nullptr;
	if (not Map || not Home || not Seat || not IsValid(Seat->Abilities) || not IsValid(Abilities))
	{
		Error = TEXT("SovietSeats");
		return false;
	}
	FCoopEnemyBindings Inputs;
	const auto Volumes = Home->GetComponentsByTag(UBoxComponent::StaticClass(), TEXT("Volume"));
	const auto Sites = Home->GetComponentsByTag(USceneComponent::StaticClass(), TEXT("HQ"));
	auto* Volume = Volumes.Num() == 1 ? Cast<UBoxComponent>(Volumes[0]) : nullptr;
	auto* Site = Sites.Num() == 1 ? Cast<USceneComponent>(Sites[0]) : nullptr;
	if (not Volume || not Site)
	{
		Error = TEXT("SovietHome");
		return false;
	}
	Inputs.Bounds = Volume->Bounds.GetBox();
	Inputs.Home = Site->GetComponentTransform();
	Inputs.ControllerClass = Map->SovietController.Get();
	Inputs.Fallback = Map->Fallback;
	const auto* Watch = Map->AlarmAreas.Find(Setup.Shared.Difficulty);
	if (not Watch)
	{
		return false;
	}
	Inputs.Alarm.Centre = Watch->Centre;
	Inputs.Alarm.Radius = Watch->Radius;
	Inputs.Alarm.North = Watch->North;
	for (const auto& Ability : Watch->Aircraft)
	{
		Inputs.Alarm.Overrides.Add(Ability.Get());
	}
	for (const auto& Area : Players.Areas)
	{
		Inputs.Starts.Add(Area.Headquarters.GetLocation());
	}
	for (const auto& Binding : Root.Links)
	{
		if (not CoopBindings::Link(*this, Inputs, Binding))
		{
			Error = TEXT("SovietLink:") + Binding.Key.ToString();
			return false;
		}
	}
	BindCallbacks(Inputs, Setup);
	if (not ConfigureSources(Root, Setup, Inputs) || Inputs.Fields.IsEmpty() || not Missions.Facts.Ready())
	{
		Error = TEXT("SovietSources");
		return false;
	}
	Enemy = MakeShared<FCoopEnemyPolicy>();
	if (not Enemy->Start(*Root.GetWorld(), Setup, MoveTemp(Inputs))
		|| not Enemy->ConnectAbilities(*Abilities, 1) || not Enemy->ConnectAbilities(*Seat->Abilities, 2))
	{
		Error = TEXT("SovietPolicy");
		return false;
	}
	for (const auto& Link : Root.Links)
	{
		if (not CoopBindings::Register(*Enemy, Link))
		{
			Error += TEXT("SovietRegister:") + CoopBindings::Describe(Link) + TEXT(" ");
		}
	}
	if (not Error.IsEmpty())
	{
		return false;
	}
	for (const auto& Entry : Recipes)
	{
		if (Entry.Value.Group == ECoopGroup::Guard && not Enemy->StartSource(Entry.Key, 1, 0))
		{
			Error = TEXT("SovietGuard:") + Entry.Key.ToString();
			return false;
		}
	}
	return true;
}

void FCoopMatchContext::BindCallbacks(FCoopEnemyBindings& Map, const FRTSCoopMatchSetup& Setup)
{
	const TWeakObjectPtr<ACoopBerlinBindings> Root(FCoopMapValidator::Bindings(*Start.World.Get()));
	Map.AliveMask = [this]()
	{
		return Players.bStarted ? Players.Arrival.AliveMask() : CoopEnemy::Both;
	};
	Map.HQ = [this](const uint8 Owner)
	{
		return Players.bStarted ? Players.Arrival.HQ(Owner) : Players.Areas[Owner == 2 ? 1 : 0].Headquarters.GetLocation();
	};
	Map.LessThreatened = [this]()
	{
		const uint8 Alive = Players.Arrival.AliveMask();
		if (Alive != CoopEnemy::Both || not Enemy)
		{
			return uint8((Alive & 1) ? 1 : 2);
		}
		const auto& Load = Enemy->Pressure().Used;
		return uint8(Load.First <= Load.Second ? 1 : 2);
	};
	const int32 FirstStart = Setup.Row(1).StartId;
	const int32 SecondStart = Setup.Row(2).StartId;
	Map.Route = [this, Root, FirstStart, SecondStart](const FName Id, FVector, const uint8 Seat)
	{
		const auto* Recipe = Recipes.Find(Id);
		if (not Recipe || not Root.Get() || (Seat != 1 && Seat != 2))
		{
			return TArray<FVector>();
		}
		const int32 Site = Seat == 1 ? FirstStart : SecondStart;
		return CoopBindings::AttackRoute(*Root.Get(), Id, *Recipe, Site);
	};
	Map.AtForecourt = [Root](AActor& Unit)
	{
		auto* Area = Root.Get() ? Root->Source(TEXT("Coop.Forecourt")).Get() : nullptr;
		return Area && (Area->IsOverlappingActor(&Unit) || Area->GetComponentsBoundingBox(true).IsInsideOrOn(Unit.GetActorLocation()));
	};
	Map.StrikeCV = [Root](const FName Name)
	{
		const auto* Data = Root.Get() ? Root->Definition.Get() : nullptr;
		return Data ? Data->StrikeValues.FindRef(Name) : 0;
	};
	// S4 reports the committed execution directly. Ignore the earlier aiming broadcast.
	Map.AcceptedSequence = [](uint8, UGlobalAbility*) { return TOptional<uint64>(); };
	Map.Fault = [this](const FName Id, const FString Detail)
	{
		Error = Id.ToString() + TEXT(" ") + Detail;
		UE_LOG(LogTemp, Warning, TEXT("COOP_ENEMY fault %s"), *Error);
	};
	Map.Phase = [this](const ECoopEnemyPhase Value, FCoopDiscoveryFact)
	{
		Phase = uint8(Value);
	};
	Map.AlarmRaised = [this](const FCoopDiscoveryFact Fact)
	{
		Alarm = uint8(Fact.Cause);
	};
	BindProgress(Map);
}

void FCoopMatchContext::BindProgress(FCoopEnemyBindings& Map)
{
	Map.SourceEnded = [this](const FName Id, const uint32 Occurrence)
	{
		if (Id == RailSource)
		{
			auto& Progress = Rail.FindOrAdd(Occurrence);
			Progress.Occurrence = Occurrence;
			Progress.bClosed = true;
			Progress.bExited = Progress.bDeparted;
			ChangedRail.Add(Occurrence);
		}
		for (uint32 Index = 0; Index < CoopBerlin::PatrolCount; ++Index)
		{
			Ended |= Id == Patrol[Index] ? uint8(1u << Index) : 0;
		}
	};
	Map.RailProgress = [this](const FCoopRailProgress Row)
	{
		if (not Row.Occurrence)
		{
			return;
		}
		auto& Progress = Rail.FindOrAdd(Row.Occurrence);
		Progress = {Row.Occurrence, uint32(Row.Pending), uint32(Row.Transit), uint32(Row.Unloaded),
			uint32(Row.Alive), uint32(Row.Defeated), Progress.bDeparted || Row.bDeparted,
			Progress.bExited || (Row.bDeparted && Row.bExited && Progress.bClosed), Progress.bClosed};
		ChangedRail.Add(Row.Occurrence);
	};
	Map.RunwayFree = [this]()
	{
		return Players.Films.RunwayFree();
	};
	Map.RequestFilm = [this](AActor& Actor, const FAircraftRunwayTakeOffRoute&, const int64 Stamp)
	{
		FilmSubject = &Actor;
		FilmStamp = Stamp;
	};
	Map.RunnerSet = [this](const TArray<TWeakObjectPtr<AActor>>& Units)
	{
		Fleeing = Units;
	};
}

namespace CoopBindings
{
	// Runtime ids on a channel are at most 32 bits. A local key must fail wire address validation.
	constexpr uint64 LocalBase = uint64(MAX_uint32) + 1;
	constexpr uint32 KindBits = 2;
	constexpr uint64 KindMask = (1u << KindBits) - 1;

	AActor* ResolveSubject(const FRTSMatchStart* const Start, const uint64 Address)
	{
		if (not Start || not Address)
		{
			return nullptr;
		}
		const FRTSNetAddress Key{Address >> KindBits, ERTSNetAddressKind(Address & KindMask)};
		if (const auto* const Stream = Start->Channel.Get(); Stream && Key.IsWellFormed())
		{
			return Stream->OrderActor(Key);
		}
		if (not Start->bHost || not Start->Coop || not Start->Resume)
		{
			return nullptr;
		}
		if (Address == Start->Coop->AircraftAddress)
		{
			return Start->Coop->FilmSubject.Get();
		}
		const auto* const Actor = Start->Resume->LocalSubjects.FindKey(Address);
		return Actor ? Actor->Get() : nullptr;
	}

	static uint64 LocalSubject(FRTSResumeSession& Session, AActor& Unit)
	{
		if (const auto* const Existing = Session.LocalSubjects.Find(&Unit))
		{
			return *Existing;
		}
		if (Session.SubjectSerial == MAX_uint32)
		{
			return 0;
		}
		const FRTSNetAddress Key{LocalBase + ++Session.SubjectSerial, ERTSNetAddressKind::Runtime};
		return Session.LocalSubjects.Add(&Unit, Key.Key());
	}

	static AActor* LivingMember(const ASquadController& Squad)
	{
		for (auto* const Member : Squad.GetSquadUnitsForNetRoster())
		{
			if (not IsValid(Member) || Member->IsActorBeingDestroyed() || not Member->IsUnitAlive())
			{
				continue;
			}
			return Member;
		}
		return nullptr;
	}

	static void PruneSubjects(FRTSResumeSession& Session, const bool bConnected)
	{
		if (bConnected)
		{
			Session.LocalSubjects.Reset();
			return;
		}
		for (auto Iterator = Session.LocalSubjects.CreateIterator(); Iterator; ++Iterator)
		{
			if (not Iterator.Key().Get())
			{
				Iterator.RemoveCurrent();
			}
		}
	}

	static uint64 Subject(const FRTSMatchStart& Start, AActor* const Unit)
	{
		if (not IsValid(Unit) || Unit->IsActorBeingDestroyed() || not Unit->IsUnitAlive())
		{
			return 0;
		}
		if (const auto* const Squad = Cast<ASquadController>(Unit))
		{
			return Subject(Start, LivingMember(*Squad));
		}
		if (const auto* const Stream = Start.Channel.Get())
		{
			const auto Address = Stream->OrderAddress(*Unit);
			return Address.Id && Address.IsWellFormed() ? Address.Key() : 0;
		}
		return Start.Resume ? LocalSubject(*Start.Resume, *Unit) : 0;
	}
}

void FCoopMatchContext::RefreshSubjects()
{
	Runners.Reset();
	if (not Start.bHost)
	{
		return;
	}
	if (Start.Resume && not Start.Resume->LocalSubjects.IsEmpty())
	{
		CoopBindings::PruneSubjects(*Start.Resume, Start.Channel.Get() != nullptr);
	}
	auto* Plane = FilmSubject.Get();
	if (AircraftAddress && (not Plane || Plane->IsActorBeingDestroyed() || not Plane->IsUnitAlive()))
	{
		Players.Films.SubjectLost(AircraftAddress);
		AircraftAddress = 0;
		FilmSubject.Reset();
		Plane = nullptr;
	}
	const uint64 Address = AircraftAddress ? 0 : CoopBindings::Subject(Start, Plane);
	if (Address)
	{
		AircraftAddress = Address;
		if (not Players.Films.RequestFilm({FCoopFilmDirector::Sturmovik, Address, FilmStamp, Address}))
		{
			Error = TEXT("Sturmovik");
		}
	}
	for (const auto& Unit : Fleeing)
	{
		if (const uint64 Marker = CoopBindings::Subject(Start, Unit.Get()))
		{
			Runners.AddUnique(FBerlinRunner{Marker, 1});
		}
	}
	Runners.Sort([](const FBerlinRunner& Left, const FBerlinRunner& Right)
	{
		return Left.Address < Right.Address;
	});
}
