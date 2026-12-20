#include "CoopMatchContext.h"
#include "../Berlin/Effects/CoopBerlinEffects.h"
#include "../Berlin/Hud/CoopBerlinHud.h"
#include "../../Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#include "../../Net/Start/RTSMatchStart.h"
#include "../Players/Films/CoopFilmPresenter.h"

namespace CoopMapEvents
{
	FCoopMatchContext* Host(const ACoopMissionManager& Manager)
	{
		auto* Match = FRTSMatchStart::Find(Manager.GetWorld());
		if (not Match || not Match->bHost || not Match->bReleased || not Match->Coop)
		{
			return nullptr;
		}
		auto* Context = Match->Coop.Get();
		return Context->Manager.Get() == &Manager && Context->Enemy && not Context->bFinished
			&& not Context->bFrozen ? Context : nullptr;
	}

	TArray<FCoopViewerRow> Copy(const TArray<FCoopRow>& Rows)
	{
		TArray<FCoopViewerRow> Result;
		Result.Reserve(Rows.Num());
		for (const auto& Row : Rows)
		{
			auto& Out = Result.AddDefaulted_GetRef();
			Out.Kind = int32(Row.Kind);
			Out.Id = int32(Row.Id);
			for (const uint32 Field : Row.Fields)
			{
				Out.Fields.Add(Field);
			}
		}
		return Result;
	}
}

void ACoopMissionManager::TargetDestroyed(AActor* Target)
{
	if (auto* Context = CoopMapEvents::Host(*this); Context && Target)
	{
		Context->Missions.Facts.Destroyed(Context->Targets.FindRef(Target));
	}
}

void ACoopMissionManager::SalvageAccepted(AActor* Target, const uint8 EconomicOwner)
{
	if (auto* Context = CoopMapEvents::Host(*this); Context && Target)
	{
		Context->Missions.Facts.Salvaged(Context->Targets.FindRef(Target), EconomicOwner);
	}
}

void ACoopMissionManager::ForecourtEntered(AActor* Unit)
{
	if (auto* Context = CoopMapEvents::Host(*this))
	{
		Context->Enemy->Forecourt(Unit);
	}
}

void ACoopMissionManager::ForgeObserved(const bool bHostSight, const bool bGuestSight, const bool bEngaged)
{
	if (auto* Context = CoopMapEvents::Host(*this))
	{
		Context->ForgeSight = uint8(bHostSight) | (uint8(bGuestSight) << 1);
		Context->Next.bEngaged |= bEngaged;
	}
}

void FCoopMatchContext::PresentPicture()
{
	RTS_COOP_COST(Mission);
	if (bFinished)
	{
		if (auto* Local = Players.Presenter.Get())
		{
			Local->Close();
		}
	}
	auto* Live = Manager.Get();
	if (not Live)
	{
		return;
	}
	Live->PresentCoop(Picture.Stamp, CoopMapEvents::Copy(Picture.Persistent), CoopMapEvents::Copy(Picture.Live));
	if (auto* Hud = BerlinHud.Get(); Hud && Start.Owner)
	{
		Hud->Present(Picture, Start.Owner->Local.Seat);
	}
	if (not IsValid(Live))
	{
		return;
	}
	FCoopBerlinEffects::PresentLore(*Live, Picture);
}
