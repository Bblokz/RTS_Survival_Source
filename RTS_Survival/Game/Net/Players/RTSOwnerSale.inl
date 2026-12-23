#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Player/SellMode/RTSSalePresentation.h"
#include "Engine/World.h"

namespace RTSSalePresentation
{
	void NoteSink(const AActor& Target, const FBox& Bounds, const int32 Owner)
	{
		if (not FRTSNetRole::GetIsNetworkedMatch(Target.GetWorld()) || not Bounds.IsValid)
		{
			return;
		}
		FRTSNetCue Cue;
		Cue.Kind = ERTSNetCue::SaleStarted;
		Cue.Param = uint8(EStage::Sink);
		Cue.Point = Target.GetActorLocation();
		Cue.End = Bounds.GetExtent();
		Cue.Amount = int32(FCrc::StrCrc32(*Target.GetClass()->GetPathName()));
		// Not addressed: the resolver can discard an addressed event once the runtime record is gone, and the
		// structure is removed right after this. So whether the guest may know is asked here.
		if (FRTSPlayers::IsHumanPlayer(Owner) || FRTSNetFeedback::Allowed(&Target))
		{
			FRTSNetCues::NoteAt(Target.GetWorld(), Cue);
		}
	}

	void NoteRefund(UWorld* World, const FBox& Bounds, const TMap<ERTSResourceType, int32>& Granted)
	{
		int32 Count = 0;
		for (const auto& Pair : Granted)
		{
			Count += Pair.Value > 0 ? 1 : 0;
		}
		// Different sales can share the same centre. Keep their lines separate even across packet loss.
		static uint16 Serial = 0;
		++Serial;
		int32 Index = 0;
		for (const auto& Pair : Granted)
		{
			if (Pair.Value <= 0)
			{
				continue;
			}
			FRTSNetCue Cue;
			Cue.Kind = ERTSNetCue::SaleRefund;
			Cue.Param = uint8(Pair.Key);
			Cue.Amount = Pair.Value;
			Cue.Point = FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z);
			Cue.End = FVector(Serial, Count, Index) * GridUnit;
			FRTSNetCues::NoteAt(World, Cue);
			++Index;
		}
	}

	void Finish(UWorld* World, const int32 Owner, const FBox& Bounds, const TMap<ERTSResourceType, int32>& Granted)
	{
		// Only allied sales may use unaddressed cues after the seller's structure has gone.
		if (FRTSNetRole::GetIsNetworkedMatch(World) && FRTSPlayers::IsHumanPlayer(Owner) && Bounds.IsValid)
		{
			FRTSNetCue Dust;
			Dust.Kind = ERTSNetCue::SaleStarted;
			Dust.Param = uint8(EStage::Dust);
			Dust.Point = Bounds.Min;
			Dust.End = Bounds.Max;
			FRTSNetCues::NoteAt(World, Dust);
			NoteRefund(World, Bounds, Granted);
		}
		RTSSellRulesPrivate::SpawnSaleDust(World, Bounds);
		RTSSellRulesPrivate::ShowRefundText(World, Bounds, Granted);
	}

	void Play(const FRTSNetCuePlayArgs& Args)
	{
		auto* const Presentation = Args.World.GetSubsystem<URTSSalePresentation>();
		const FRTSNetCue& Cue = Args.Cue;
		if (Args.bEndStateOnly || not IsValid(Presentation) || not Cue.Point.IsSet() || not Cue.End.IsSet())
		{
			return;
		}
		if (Cue.Kind == ERTSNetCue::SaleRefund)
		{
			Presentation->PlayRefund(Cue);
			return;
		}
		if (Cue.Param == uint8(EStage::Dust))
		{
			RTSSellRulesPrivate::SpawnSaleDust(&Args.World, FBox(Cue.Point.GetValue(), Cue.End.GetValue()));
			return;
		}
		Presentation->PlaySink(Args.Target, Cue);
	}

	const bool Registered = []
	{
		FRTSNetCues::Register(ERTSNetCue::SaleStarted, Play);
		FRTSNetCues::Register(ERTSNetCue::SaleRefund, Play);
		return true;
	}();
}

void RTSSellTeardownFx::PlayForAll(AActor& Target, const TArray<AActor*>& SoldActors)
{
	RTSSalePresentation::NoteSink(Target, RTSSellRulesPrivate::GetEffectBounds(Target),
		FRTSPlayers::GetOwningPlayerOfActor(&Target));
	Play(Target, SoldActors);
}

bool RTSSalePresentation::FRefund::Add(const FRTSNetCue& Cue)
{
	if (not Cue.End.IsSet() || Cue.Amount <= 0 || Cue.Param >= MaxLines)
	{
		return false;
	}
	const FVector Header = Cue.End.GetValue() / GridUnit;
	const int32 Count = FMath::RoundToInt(Header.Y);
	const int32 Index = FMath::RoundToInt(Header.Z);
	if (Count <= 0 || Count > MaxLines || Index < 0 || Index >= Count)
	{
		return false;
	}
	if (Lines.IsEmpty())
	{
		Lines.Init(TPair<ERTSResourceType, int32>(ERTSResourceType::Resource_None, 0), Count);
	}
	if (Lines.Num() != Count || Lines[Index].Value > 0)
	{
		return false;
	}
	Lines[Index] = TPair<ERTSResourceType, int32>(ERTSResourceType(Cue.Param), Cue.Amount);
	return ++Received == Count;
}

void URTSSalePresentation::PlayRefund(const FRTSNetCue& Cue)
{
	const int32 Serial = FMath::RoundToInt(Cue.End.GetValue().X / RTSSalePresentation::GridUnit);
	// A line suppressed as too late must not leave an unbounded history of incomplete sales.
	constexpr int32 MaxPendingSales = 64;
	if (M_Refunds.Num() >= MaxPendingSales && not M_Refunds.Contains(Serial))
	{
		M_Refunds.Reset();
	}
	auto& Refund = M_Refunds.FindOrAdd(Serial);
	if (not Refund.Add(Cue))
	{
		return;
	}
	TMap<ERTSResourceType, int32> Granted;
	for (const auto& Pair : Refund.Lines)
	{
		Granted.Add(Pair.Key, Pair.Value);
	}
	M_Refunds.Remove(Serial);
	const FVector Top = Cue.Point.GetValue();
	RTSSellRulesPrivate::ShowRefundText(GetWorld(), FBox(Top, Top), Granted);
}

bool RTSSellRules::ExecuteSale(AActor* Target, FRTSSellQuote& OutQuote)
{
	using namespace RTSSellRulesPrivate;
	if (FRTSControllerBinding::ReadOnly(Target))
	{
		return false;
	}
	const int32 Owner = FRTSOrderSale::Seller(Target);
	OutQuote = MakeQuote(Target);
	if (not OutQuote.GetIsSellable())
	{
		return false;
	}
	UWorld* const World = Target->GetWorld();
	const FBox EffectBounds = GetEffectBounds(*Target);
	// While the structure still stands: the sink copies its meshes, the smoke ring rises around its footprint.
	TArray<AActor*> SoldActors;
	GatherActorsSoldWithTarget(*Target, SoldActors);
	RTSSalePresentation::NoteSink(*Target, EffectBounds, Owner);
	RTSSellTeardownFx::Play(*Target, SoldActors);
	if (not TearDownTarget(*Target, OutQuote.Kind))
	{
		RTSFunctionLibrary::ReportError("A sellable structure could not be torn down; nothing was refunded."
			"\n Target: " + Target->GetName() + "\n At function RTSSellRules::ExecuteSale");
		return false;
	}
	// After the teardown: the sold storage is gone, so the refund cannot land in it. The training refund was paid
	// by the teardown (UTrainerComponent::CancelQueueForOwnerSale).
	if (UPlayerResourceManager* const ResourceManager = FRTSOrderSale::RefundManager(World, Owner))
	{
		ResourceManager->RefundCosts(OutQuote.Refund);
	}
	RTSSalePresentation::Finish(World, Owner, EffectBounds, GetGrantedResources(OutQuote));
	return true;
}

bool RTSSellRules::ExecuteSale(AActor* Target, UPrimitiveComponent* HitComponent, FRTSSellQuote& OutQuote)
{
	using namespace RTSSellRulesPrivate;
	ARTSFieldTrench* const Trench = Cast<ARTSFieldTrench>(Target);
	if (not IsValid(Trench))
	{
		return ExecuteSale(Target, OutQuote);
	}
	if (FRTSControllerBinding::ReadOnly(Target))
	{
		return false;
	}
	const int32 Owner = FRTSOrderSale::Seller(Target);
	OutQuote = MakeQuote(Target, HitComponent);
	if (not OutQuote.GetIsSellable())
	{
		return false;
	}
	const int32 PieceIndex = Trench->FindPieceIndexOfComponent(HitComponent);
	FFieldTrenchPieceSale Sale;
	Trench->PlanPieceSale(PieceIndex, Sale);
	// While the pieces still stand. The sinking copy of a whole structure is not played: only part of the trench goes.
	const FBox EffectBounds = GetComponentsBounds(GetTrenchSaleComponents(*Trench, Sale));
	UWorld* const World = Trench->GetWorld();
	if (Trench->GetModificationOfPiece(Sale.SoldPieceIndex))
	{
		Trench->RemoveModification(Sale.SoldPieceIndex);
	}
	else if (not Trench->SellPiece(PieceIndex))
	{
		RTSFunctionLibrary::ReportError("A sellable trench piece could not be sold; nothing was refunded."
			"\n Trench: " + Trench->GetName() + "\n At function RTSSellRules::ExecuteSale");
		return false;
	}
	if (UPlayerResourceManager* const ResourceManager = FRTSOrderSale::RefundManager(World, Owner))
	{
		ResourceManager->RefundCosts(OutQuote.Refund);
	}
	RTSSalePresentation::Finish(World, Owner, EffectBounds, GetGrantedResources(OutQuote));
	return true;
}
