#include "RTSSeatAuthority.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "GameFramework/PlayerStart.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/CommanderSettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace RTSSeatWorld
{
	TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<ARTSSeatAuthority>> Seats;
}

ARTSSeatAuthority::ARTSSeatAuthority()
{
	bReplicates = false;
	PrimaryActorTick.bCanEverTick = false;
	Resources = CreateDefaultSubobject<UPlayerResourceManager>(TEXT("SeatResources"));
	Tech = CreateDefaultSubobject<UPlayerTechManager>(TEXT("SeatTech"));
	Abilities = CreateDefaultSubobject<UGlobalAbilitiesManager>(TEXT("SeatAbilities"));
	Cards = CreateDefaultSubobject<URTSSeatCards>(TEXT("SeatCards"));
}

ARTSSeatAuthority* ARTSSeatAuthority::Find(const UObject* Context)
{
	return IsValid(Context) ? RTSSeatWorld::Seats.FindRef(Context->GetWorld()).Get() : nullptr;
}

bool ARTSSeatAuthority::Install(UWorld& World, const bool bFixture)
{
	constexpr uint8 OwnerId = FRTSMatchSlots::Guest;
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(&World);
	if (not Slots || not Slots->Find(OwnerId) || World.GetNetMode() == NM_Client)
	{
		return false;
	}
	if (Find(&World))
	{
		return true;
	}
	auto* const Seat = World.SpawnActor<ARTSSeatAuthority>();
	if (not IsValid(Seat))
	{
		return false;
	}
	RTSSeatWorld::Seats.Add(&World, Seat);
	if (const auto* const Setup = URTSLobbyService::Frozen(&World))
	{
		Seat->Cards->Choices = Setup->Guest.Choices;
	}
	Seat->Cards->Choices.Faction = Slots->Find(OwnerId)->Faction;
	if (bFixture)
	{
		constexpr int32 InitialFunds = 10000;
		Seat->Resources->CheatAddStorage(ERTSResourceType::Resource_Radixite, InitialFunds);
		Seat->Resources->CheatAddStorage(ERTSResourceType::Resource_Metal, InitialFunds);
		Seat->Resources->CheatAddStorage(ERTSResourceType::Resource_VehicleParts, InitialFunds);
	}
#if RTS_WITH_MAP_TESTS
	// A spectator fixture can contain P2 units. They still need a wallet, but no commander or training UI.
	if (FParse::Param(FCommandLine::Get(), TEXT("NetSmokeHost"))
		&& not FParse::Param(FCommandLine::Get(), TEXT("NetSmokeJoinerGameController")))
	{
		return true;
	}
#endif
	Seat->Training = NewObject<UTrainingMenuManager>(Seat);
	Seat->Training->InitAllGameTrainingOptions();
	if (auto* const Controller = Cast<ACPPController>(World.GetFirstPlayerController()))
	{
		Seat->Tech->InitTechsInManager(Controller);
	}
	FVector Start = FVector::ZeroVector;
	for (TActorIterator<APlayerStart> It(&World); It; ++It)
	{
		if (It->PlayerStartTag == FName(*LexToString(Slots->Find(OwnerId)->Start)))
		{
			Start = It->GetActorLocation();
			break;
		}
	}
	const auto* const Settings = UCommanderSettings::Get();
	auto* const Units = FRTS_Statics::GetGameUnitManager(Seat);
	if (IsValid(Settings) && IsValid(Units))
	{
		const auto Commander = Settings->GetCommanderSettingsForType(Seat->Cards->Choices.Commander);
		constexpr float StartHeight = 5000.f;
		Seat->Abilities->InitGlobalAbilitiesManager(OwnerId, Commander.GlobalAbilities, nullptr,
			Seat->Resources, Units, Seat->Tech, Start, StartHeight);
	}
	return true;
}

void ARTSSeatAuthority::EndPlay(const EEndPlayReason::Type Reason)
{
	RTSSeatWorld::Seats.Remove(GetWorld());
	Super::EndPlay(Reason);
}
