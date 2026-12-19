#include "RTSLiveFixture.h"

#if RTS_WITH_MAP_TESTS
#include "../../Events/RTSNetMapIds.h"
#include "../../Garrison/RTSGarrison.h"
#include "../../Start/RTSMatchStart.h"
#include "../../Orders/RTSOrderSession.h"
#include "../../State/RTSNetStateChannel.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentGarrisonSelectable.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "Engine/World.h"

void FRTSLiveFixture::WindowFixture(UWorld& World, const bool bHost)
{
	auto* const Table = FRTSNetMapIds::Get(&World);
	const FString Label(TEXT("NetWindowFixture"));
	const uint32 Id = Table ? Table->M_ProxySlots.FindRef(Label) : 0;
	if (not Id || not Table->Actors.IsValidIndex(Id - 1))
	{
		return;
	}
	// The open strip north of the standard ToCopySmall site. Identical map geometry on both peers.
	const FVector Location(9543., -16100., 149.);
	const FTransform Transform(Location);
	FActorSpawnParameters Parameters;
	Parameters.bDeferConstruction = true;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Parameters.CustomPreSpawnInitalization = [Tag = FName(*Label)](AActor* Spawned)
	{
		Spawned->Tags.Add(Tag);
	};
	auto* const Home = World.SpawnActor<AApartmentDestructibleActor>(
		AApartmentDestructibleActor::StaticClass(), Transform, Parameters);
	if (not Home)
	{
		return;
	}
	constexpr int32 Windows = 12;
	constexpr double Spacing = 215.;
	for (int32 Index = 0; Index < Windows; ++Index)
	{
		auto& Window = Home->CoverSockets.AddDefaulted_GetRef();
		Window.LocalTransform.SetLocation(FVector(0, (Index - Windows / 2) * Spacing, 240.));
	}
	Home->GarrisonSettings.ExitLocalTransform.SetLocation(FVector(1000., 0., 0.));
	Table->Actors[Id - 1] = Home;
	Table->M_Ids.Add(FObjectKey(Home), Id);
	Home->FinishSpawning(Transform);
	M_Apartment = Home;
	auto* const Spawner = bHost ? FRTS_Statics::GetAsyncSpawner(&World) : nullptr;
	if (not IsValid(Spawner))
	{
		return;
	}
	const FTrainingOption Option(EAllUnitType::UNType_Squad, uint8(ESquadSubtype::Squad_Ger_JagerTruppKar98k));
	auto* const Class = Spawner->GetTrainingOptionClassForPlayer(Option, FRTSMatchSlots::Guest).LoadSynchronous();
	if (Class)
	{
		const FTransform Start(Location + FVector(1350., 0., 0.));
		M_WindowSquad = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, Class, Start, FRTSMatchSlots::Guest);
	}
}

void FRTSLiveFixture::WindowOrders(FRTSMatchStart& Start, const EWindowOrder StepKind)
{
	auto* const Home = M_Apartment.Get();
	auto* const Squad = M_WindowSquad.Get();
	auto* const Channel = Start.Channel.Get();
	FRTSOrderIntent Intent;
	if (not Home || not Squad || not Channel || not Start.Orders->Resolver.Lookup(*Channel, Squad, Intent.Sources.AddDefaulted_GetRef()))
	{
		return;
	}
	if (StepKind == EWindowOrder::Evacuate && (not Home->GetGarrisonedSoldierCount() || not IsValid(Home->M_Garrison.M_Selectable)))
	{
		return;
	}
	const bool bEnter = StepKind != EWindowOrder::Evacuate;
	Intent.Type = bEnter ? ERTSPlayerCommandType::MoveSquadsPlanned : ERTSPlayerCommandType::MoveUnits;
	Intent.Flags = RTSPlayerCommandFlags::ResetQueue;
	Intent.Subtype = FRTSGarrison::WindowMove;
	if (StepKind == EWindowOrder::MissingApartment)
	{
		// A valid source and canonical request with no corresponding building must get a host refusal.
		Intent.Revision = MAX_uint32;
		Submit(Start, TEXT("missing_apartment"), Intent);
		return;
	}
	Intent.Revision = FRTSNetMapIds::Find(*Home);
	if (Submit(Start, bEnter ? TEXT("enter") : TEXT("evacuate"), Intent))
	{
		constexpr double HoldSeconds = 12.;
		M_Due += HoldSeconds;
	}
}
#endif
