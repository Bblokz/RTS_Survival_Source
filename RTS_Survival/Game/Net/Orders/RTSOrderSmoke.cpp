#include "RTSOrderSmoke.h"
#if RTS_WITH_MAP_TESTS
#include "RTSOrderSession.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSBarbedWireLine.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace RTSOrderDrive
{
	using T = ERTSPlayerCommandType;
	using K = ERTSUnitOrderKind;
	constexpr int32 OrdinaryCount = 100;
	constexpr int32 FormationCount = 64;
	constexpr int32 Replace = OrdinaryCount + 3;
	constexpr int32 Stop = Replace + 1;
	constexpr int32 Table = Stop + 1;
	constexpr int32 Commands = int32(T::ExecuteGlobalAbility) + 1;
	constexpr int32 Rows = Commands + int32(K::CreateBuildingAtLocation);
	constexpr int32 Extras = Table + Rows * 2;
	constexpr int32 Forged = Extras + 2;
	constexpr int32 Claim = Extras + 8;
	constexpr int32 End = Claim + 2;
	constexpr T ExtraTypes[] =
	{
		T::SetUnitToIdle, T::UnitOrder, T::TrainerQueueAdd, T::StartBarrierLine, T::StartFieldTrench,
		T::StartFieldTrench, T::SetTrenchModification, T::StartBarrierLine, T::StartBxpConstruction, T::StartBxpConstruction
	};
	constexpr double Period = .2;

	AActor* Tagged(UWorld& World, const FString& Tag)
	{
		const FName Name(*Tag);
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (It->ActorHasTag(Name))
			{
				return *It;
			}
		}
		return nullptr;
	}

	int32 Value(const AActor& Marker, const FString& Prefix)
	{
		for (const auto& Tag : Marker.Tags)
		{
			const FString Label = Tag.ToString();
			if (Label.StartsWith(Prefix))
			{
				return FCString::Atoi(*Label.RightChop(Prefix.Len()));
			}
		}
		return 0;
	}

	void Unit(FRTSPlayerCommand& Input, AActor* Source)
	{
		auto& Entry = Input.Units.AddDefaulted_GetRef();
		Entry.Unit.Actor = Source;
		Entry.Location = Input.Location;
		Entry.Rotation = Input.Rotation;
	}

	bool Catalogue(FRTSPlayerCommand& Input, AActor& Source, const int32 Option)
	{
		Input.SubObject.Owner.Actor = &Source;
		if (Input.Type == T::SetWeaponShellType)
		{
			const auto Mounts = FRTSOrderResolver::Weapons(Source);
			if (not Mounts.IsValidIndex(Option))
			{
				return false;
			}
			Input.SubObject.LocalObjectPointer = Mounts[Option];
			Input.WeaponName = uint32(Mounts[Option]->GetRawWeaponData().WeaponName);
			return true;
		}
		const auto Trainers = FRTSOrderResolver::Trainers(Source);
		if (Trainers.IsEmpty())
		{
			return false;
		}
		Input.SubObject.LocalObjectPointer = Trainers[0];
		const auto Choices = Trainers[0]->GetTrainingOptions();
		if (Choices.IsValidIndex(Option))
		{
			Input.TrainingOption = Choices[Option];
		}
		return true;
	}

	bool Fixture(ACPPController& Controller, const int32 Index, FRTSPlayerCommand& Input)
	{
		auto& World = *Controller.GetWorld();
		const FString Label = FString::Printf(TEXT("S4_%d_"), Index);
		const auto* const Marker = Tagged(World, Label + TEXT("point"));
		auto* const Source = Tagged(World, Label + TEXT("source"));
		if (not Marker)
		{
			return false;
		}
		Input.Type = Index >= Rows ? ExtraTypes[Index - Rows] : Index < Commands ? T(Index) : T::UnitOrder;
		if (Input.Type == T::UnitOrder)
		{
			Input.UnitOrderKind = Index >= Rows ? K::AttackActor : Index < Commands ? K::StopCommand : K(Index - Commands + 1);
		}
		Input.Location = Marker->GetActorLocation();
		Input.Rotation = Marker->GetActorRotation();
		Input.CustomType = Value(*Marker, TEXT("sub_"));
		Input.Flags = Value(*Marker, TEXT("flags_"));
		Input.PieceIndex = Value(*Marker, TEXT("option_"));
		Input.Target.Actor = Tagged(World, Label + TEXT("target"));
		if (const auto* const EndPoint = Tagged(World, Label + TEXT("end")))
		{
			Input.SecondLocation = EndPoint->GetActorLocation();
			if (Input.Type == T::StartBarrierLine || Input.Type == T::StartFieldTrench)
			{
				Input.OrderPath = {Input.Location, Input.SecondLocation};
			}
		}
		if (Input.Type == T::ExecuteGlobalAbility || Input.Type == T::StartResearch)
		{
			return true;
		}
		if (not Source)
		{
			return false;
		}
		if (Input.Type <= T::SetResourceConversionEnabled)
		{
			Unit(Input, Source);
			return true;
		}
		if (Input.Type == T::SellActor || Input.Type >= T::SetTrenchModification)
		{
			Input.Target.Actor = Source;
			return true;
		}
		return Catalogue(Input, *Source, Input.PieceIndex);
	}

	bool Group(UWorld& World, FRTSOrderSmoke& Drive, FRTSPlayerCommand& Input)
	{
		if (Drive.Formation.Num() != FormationCount)
		{
			Drive.Formation.Reset();
			for (TActorIterator<AActor> It(&World); It; ++It)
			{
				if (It->ActorHasTag(TEXT("S4_group")))
				{
					Drive.Formation.Add(*It);
				}
			}
		}
		const auto* const Point = Tagged(World, FString::Printf(TEXT("S4_move_%d"), Drive.Step - OrdinaryCount));
		if (Drive.Formation.Num() != FormationCount || not Point)
		{
			return false;
		}
		Input.Type = Drive.Step == Stop ? T::UnitOrder : T::MoveUnits;
		Input.UnitOrderKind = Drive.Step == Stop ? K::StopCommand : K::None;
		Input.SetFlag(RTSPlayerCommandFlags::ResetQueue, Drive.Step >= Replace);
		Input.Location = Point->GetActorLocation();
		for (const auto& Weak : Drive.Formation)
		{
			Unit(Input, Weak.Get());
		}
		return true;
	}

	bool Build(FRTSOrderSmoke& Drive, ACPPController& Controller, FRTSPlayerCommand& Input)
	{
		if (Drive.Step >= Table)
		{
			const int32 Index = Drive.Step >= Extras ? Rows + Drive.Step - Extras : (Drive.Step - Table) / 2;
			return Fixture(Controller, Index, Input);
		}
		auto& World = *Controller.GetWorld();
		if (Drive.Step >= OrdinaryCount)
		{
			return Group(World, Drive, Input);
		}
		if (not Drive.Ordinary.Get())
		{
			Drive.Ordinary = Tagged(World, TEXT("S4_ordinary"));
		}
		Input.Type = T::SetAggroStance;
		Input.CustomType = 1 + Drive.Step % 2;
		Unit(Input, Drive.Ordinary.Get());
		return Drive.Ordinary.Get() != nullptr;
	}
	void Record(FRTSOrderSession& Session, const FRTSOrderIntent& Intent, const int32 Step, const uint32 Id,
		const uint64 Frame, const double Now)
	{
		const bool bRefuse = Step >= Table && Step < Extras && (Step - Table) % 2 == 0;
		if (Step == Forged && not Session.Outgoing.IsEmpty())
		{
			TArray<uint8> Bytes;
			FRTSOrderCodec::Encode(Intent, Bytes);
			Bytes.Add(0);
			auto Forgery = FRTSOrderCodec::Parts(Id, Bytes);
			if (Forgery.Num() == 1)
			{
				Session.Outgoing.Last().Wire = MoveTemp(Forgery[0]);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("RTS_ORDER drive step=%d id=%u refused=%d frames=%llu time=%.6f"),
			Step, Id, int32(bRefuse), uint64(GFrameCounter - Frame), Now);
		constexpr int32 DuplicateStep = 50;
		if (Step == DuplicateStep)
		{
			TArray<uint8> Bytes;
			FRTSOrderCodec::Encode(Intent, Bytes);
			const auto Packets = FRTSOrderCodec::Parts(Id, Bytes);
			constexpr int32 Duplicates = 10;
			if (Packets.Num() != 1)
			{
				return;
			}
			for (int32 Repeat = 0; Repeat < Duplicates; ++Repeat)
			{
				Session.Queue(RTSOrders::Part, Packets[0]);
			}
		}
	}
}

void FRTSOrderSmoke::Install()
{
	FString Name;
	bEnabled = FParse::Value(FCommandLine::Get(), TEXT("M3Case="), Name) && Name == TEXT("Orders")
		&& FParse::Value(FCommandLine::Get(), TEXT("NetSmokeRunId="), Name);
}

void FRTSOrderSmoke::Report(UWorld& World, const TCHAR* Phase, const FRTSOrderReceipt& Result) const
{
	auto* const Start = bEnabled ? FRTSMatchStart::Find(&World) : nullptr;
	if (not Start)
	{
		return;
	}
	const FString Extra = FString::Printf(TEXT("request=%u accepted=%u reason=%u revision=%u job=%u"),
		Result.Id, Result.Accepted, uint32(Result.Reason), Result.Revision, Result.Job);
	Start->Smoke.Row(Phase, LexToString(Result.Id), LexToString(Result.Id), Extra);
}

void FRTSOrderSmoke::CheckLimiter(FRTSMatchStart& Start) const
{
	constexpr int32 Burst = 60;
	constexpr int32 Minimum = 20;
	FRTSOrderInbox Inbox;
	FRTSOrderIntent Intent;
	Intent.Type = ERTSPlayerCommandType::SetUnitToIdle;
	auto& Source = Intent.Sources.AddDefaulted_GetRef();
	Source.Address.Id = 2;
	Source.Ownership = Source.Capability = Source.Incarnation = 1;
	TArray<uint8> Bytes;
	if (not FRTSOrderCodec::Encode(Intent, Bytes))
	{
		return;
	}
	int32 Limited = 0;
	for (int32 Id = 1; Id <= Burst; ++Id)
	{
		FRTSOrderReceipt Reply;
		const auto Parts = FRTSOrderCodec::Parts(Id, Bytes);
		if (Parts.Num() != 1 || not Inbox.Receive(Parts[0], 0., Reply))
		{
			return;
		}
		Limited += Reply.Reason == ERTSOrderReason::RateLimited && Reply.RetryMs > 0;
		Inbox.Drain([](FRTSOrderWork& Work)
		{
			Work.Result.Accepted = 1;
		}, [](const FRTSOrderReceipt&) {});
	}
	Start.Smoke.Row(TEXT("OrderLimiter"), LexToString(Minimum), LexToString(Limited));
	UE_LOG(LogTemp, Log, TEXT("RTS_ORDER burst limited=%d"), Limited);
}

void FRTSOrderSmoke::Tick(FRTSMatchStart& Start, FRTSOrderSession& Session)
{
	using namespace RTSOrderDrive;
	const double Now = FPlatformTime::Seconds();
	auto* const World = Start.World.Get();
	if (bEnabled && Start.bHost && not Step)
	{
		++Step;
		CheckLimiter(Start);
	}
	if (not bEnabled || Start.bHost || not World || Step >= End || Now < Due || not Start.Channel.Get())
	{
		return;
	}
	Due = Now + Period;
	auto* const Controller = Cast<ACPPController>(World->GetFirstPlayerController());
	FRTSPlayerCommand Input;
	if (not Controller || not Build(*this, *Controller, Input))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS_ORDER missing step=%d"), Step);
		return;
	}
	FRTSOrderIntent Intent;
	if (not Session.Resolver.Build(Start.Channel.Get(), Input, Intent))
	{
		return;
	}
	const bool bRefuse = Step >= Table && Step < Extras && (Step - Table) % 2 == 0;
	const uint64 Frame = GFrameCounter;
	uint32 Id = 0;
	if (bRefuse)
	{
		if (Intent.Sources.IsEmpty())
		{
			Intent.Subtype = MAX_uint8;
		}
		else
		{
			++Intent.Sources[0].Incarnation;
		}
		Id = Session.Enqueue(Start, Intent, Controller);
	}
	else
	{
		Id = Session.SubmitIntent(*Controller, Input);
	}
	if (not Id)
	{
		return;
	}
	Record(Session, Intent, Step, Id, Frame, Now);
	++Step;
	if (Step == Claim + 1)
	{
		Due = Now;
		Tick(Start, Session);
	}
}

void FRTSOrderSmoke::Observe(UWorld& World, FRTSOrderSession& Session, const FRTSOrderWork& Work, const bool bAfter)
{
	const auto* const Funds = FRTSPlayerStates::GetResourceManagerOfPlayer(&World, FRTSMatchSlots::Guest);
	if (not Funds)
	{
		return;
	}
	int32 Count = 0;
	int32 Pieces = 0;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		++Count;
		if (const auto* const Trench = Cast<ARTSFieldTrench>(*It))
		{
			Pieces += Trench->GetPieceCount();
		}
		if (const auto* const Barrier = Cast<ARTSBarbedWireLine>(*It))
		{
			Pieces += Barrier->GetPieceCount();
		}
	}
	int32 Queued = 0;
	for (const auto& Key : Work.Intent.Sources)
	{
		auto* const Commands = Cast<ICommands>(Session.Resolver.Resolve(Key));
		auto* const Data = Commands ? Commands->GetIsValidCommandData() : nullptr;
		if (IsValid(Data))
		{
			Queued += Data->NumCommands;
		}
	}
	using R = ERTSResourceType;
	UE_LOG(LogTemp, Log, TEXT("RTS_ORDER sample id=%u after=%d actors=%d pieces=%d queue=%d radix=%d metal=%d parts=%d flags=%u sources=%d target=%llu"),
		Work.Id, int32(bAfter), Count, Pieces, Queued, Funds->GetResourceAmount(R::Resource_Radixite),
		Funds->GetResourceAmount(R::Resource_Metal), Funds->GetResourceAmount(R::Resource_VehicleParts),
		Work.Intent.Flags, Work.Intent.Sources.Num(), Work.Intent.Target.Address.Key());
}
#endif
