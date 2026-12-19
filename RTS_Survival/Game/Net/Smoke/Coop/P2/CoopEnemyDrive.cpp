#include "CoopEnemyDrive.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"

#if !UE_BUILD_SHIPPING
namespace CoopEnemySmoke
{
	struct FAction
	{
		int64 Ms;
		FName Event;
	};

	TArray<FAction> Actions(const FString& Case, const FString& Variant)
	{
		if (Case == TEXT("CoopQuiet"))
		{
			return {{0,TEXT("HealthyPatrols")}};
		}
		if (Case == TEXT("CoopTransfer"))
		{
			return {{0,TEXT("PatrolFixture")},{10000,TEXT("AlarmTwiceAndFreeze")},
				{11000,TEXT("FinishPadDelivery")}};
		}
		if (Case == TEXT("CoopPressure"))
		{
			return {{0,TEXT("NormalBalanced")},{10000,TEXT("AcceptedRecon")},
				{140000,TEXT("EndFlight")},{170000,TEXT("DestroyFactory")},{180000,TEXT("ClearAttackers")}};
		}
		if (Variant == TEXT("Arrival") || Variant == TEXT("Death") || Variant == TEXT("Survivor"))
		{
			return {{0,TEXT("RunnerFixture")},{10000,TEXT("ForceFallback")},
				{Variant == TEXT("Death") ? 159000 : 15000,Variant == TEXT("Arrival") ? FName(TEXT("EnterForecourt"))
					: Variant == TEXT("Death") ? FName(TEXT("KillRunner")) : FName(TEXT("BlockRunner"))}};
		}
		return {{0,TEXT("AbilityFixture")},{10000,TEXT("ExecuteVariant")}};
	}

	TArray<int64> Cuts(const FString& Case)
	{
		if (Case == TEXT("CoopQuiet"))
		{
			return {470000,500000};
		}
		if (Case == TEXT("CoopPressure"))
		{
			return {135000,165000,265000};
		}
		if (Case == TEXT("CoopTransfer"))
		{
			return {9000,30000};
		}
		return {9000,165000};
	}
}

void FCoopEnemyDrive::Step(const int64 Ms, const uint64 Tick)
{
	if (bHost)
	{
		const auto Actions = CoopEnemySmoke::Actions(Case,Variant);
		while (Actions.IsValidIndex(Action) && Ms >= Actions[Action].Ms)
		{
			const auto Event = Actions[Action++].Event;
			Inject(Event,Variant);
		}
	}
	const auto Cuts = CoopEnemySmoke::Cuts(Case);
	if (not Cuts.IsValidIndex(Sequence) || Ms < Cuts[Sequence])
	{
		return;
	}
	const int64 Cut = Cuts[Sequence];
	auto Sample = Read(Cut);
	if (Sample.IsSet())
	{
		if (bHost)
		{
			ObserveHost(Sample.GetValue());
		}
		++Sequence;
		Emit(Cut,Tick,Sample.GetValue());
	}
}

void FCoopEnemyDrive::ObserveHost(FCoopEnemySample& Sample) const
{
	const auto* Policy = FCoopEnemyPolicy::Active;
	if (not Policy)
	{
		++Sample.Errors;
		return;
	}
	const auto& Stats = Policy->M_Stats;
	const auto& Ledger = Policy->Pressure();
	Sample.Transitions = Stats.Transitions;
	Sample.Phase = static_cast<int32>(Policy->Alarm().Phase);
	Sample.Cause = static_cast<int32>(Policy->Alarm().Fact.Cause);
	Sample.AlarmMs = Policy->Alarm().Fact.Ms;
	Sample.Trained = Stats.Trained;
	Sample.Built = Stats.Built;
	Sample.FirstChecks = Stats.ChecksFirst;
	Sample.SecondChecks = Stats.ChecksSecond;
	Sample.CheckMs = Stats.CheckMs;
	Sample.Survivors = Stats.Survivors;
	Sample.Adopted = Stats.Adopted;
	Sample.Planes = Stats.Planes;
	Sample.Wave = Stats.Ground;
	Sample.Followups = Stats.Followups;
	Sample.First = Ledger.Used.First;
	Sample.Second = Ledger.Used.Second;
	Sample.Overflow += Case == TEXT("CoopPressure") && Ledger.Used.Total() > Ledger.Limit;
	for (const auto& Entry : Policy->M_Jobs)
	{
		if (Entry.Value->Spec.Kind != ECoopSource::Repeat)
		{
			continue;
		}
		for (const uint64 Key : Entry.Value->Pending)
		{
			Sample.Pending += Policy->M_Claims.Rows.FindRef(Key).Charge.CV;
		}
	}
}

void FCoopEnemyDrive::Emit(const int64 Cut, const uint64 Tick, const FCoopEnemySample& Sample)
{
	UE_LOG(LogTemp,Display,TEXT("RTS_NET_SMOKE P2 run=%s case=%s variant=%s side=%s round=%u generation=%u ")
		TEXT("tick=%llu ms=%lld sequence=%d check=Enemy phase=%d cause=%d alarm=%lld transitions=%d ")
		TEXT("controllers=%d gameplay=%d early=%d errors=%d roster=%u trained=%d built=%d outbound=%d ")
		TEXT("check1=%d check2=%d check_ms=%lld survivors=%d adopted=%d duplicate=%d late=%d attacks=%d freeze=%d ")
		TEXT("planes=%d wave=%d first=%d second=%d pending=%d overflow=%d followups=%d leaks=%d after=%d"),
		*Run,*Case,*Variant,bHost ? TEXT("host") : TEXT("client"),Round,Generation,Tick,Cut,Sequence,
		Sample.Phase,Sample.Cause,Sample.AlarmMs,Sample.Transitions,Sample.Controllers,Sample.Gameplay,
		Sample.Early,Sample.Errors,Sample.Roster,Sample.Trained,Sample.Built,Sample.Outbound,Sample.FirstChecks,
		Sample.SecondChecks,Sample.CheckMs,Sample.Survivors,Sample.Adopted,Sample.Duplicate,Sample.LateOrders,
		Sample.RecruitedAttacks,Sample.FreezeDelta,Sample.Planes,Sample.Wave,Sample.First,Sample.Second,
		Sample.Pending,Sample.Overflow,Sample.Followups,Sample.Leaks,Sample.AfterFactory);
}
#endif
