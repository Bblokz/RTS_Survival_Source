// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "PurpleDeathGround.h"
#include "PurpleDeathGrowthSettings.h"
#include "PurpleDeathGrowthSubsystem.h"
#include "PurpleDeathMeshes.h"
#include "PurpleDeathOrganism.h"
#include "PurpleDeathSoundSet.h"
#include "PurpleDeathSpeaker.h"
#include "PurpleDeathSpineView.h"
#include "PurpleDeathTarget.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeathDanger, Log, All);

// The half of UPurpleDeathGrowthSubsystem that only a dangerous growth has: spines, eaten houses and taken vehicles.
// A map that never calls SetDangerous does nothing of this.
namespace PurpleDeathGrowthDanger
{
	constexpr uint8 WarningPlayed = 1;
	constexpr uint8 BreakOutPlayed = 2;
	constexpr uint8 LeadPlayed = 4;
	constexpr int32 TuskCalibre = 75;
	// The nest body covers the first metres of a cord.
	constexpr float CordFromNestCm = 330.f;
	constexpr float CordPieceCm = 400.f;
	constexpr int32 MaxCordPieces = 6;
	constexpr float CordSwingCm = 90.f;
	// Half sunk in the cover.
	constexpr float CordHeightCm = 30.f;
	// The wet cover is mostly this thick.
	constexpr float CoverHeightCm = 30.f;
}

// ---- Calls ----

void UPurpleDeathGrowthSubsystem::SetDangerous(const bool bDangerous)
{
	if (not GetIsHost() || bM_IsDangerous == bDangerous)
	{
		return;
	}
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::Danger;
	Op.bIsDangerous = bDangerous;
	SendOp(Op);
}

void UPurpleDeathGrowthSubsystem::SendDevourRow(const TConstArrayView<uint8> Payload)
{
	if (not GetIsHost() || not bM_IsDangerous || Payload.IsEmpty())
	{
		return;
	}
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::Devour;
	Op.Payload = TArray<uint8>(Payload);
	SendOp(Op);
}

void UPurpleDeathGrowthSubsystem::ReopenGround(const FVector& Location, const float RadiusCm)
{
	if (not GetIsHost() || RadiusCm <= 0.f || M_Field.GetIsEmpty())
	{
		return;
	}
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::Reopen;
	Op.Location = Location;
	Op.ReachCm = RadiusCm;
	SendOp(Op);
}

bool UPurpleDeathGrowthSubsystem::HealBody(const FName Id, const float ShareOfOwnHealth)
{
	const FPurpleDeathBody* const Body = FindBody(Id);
	if (not GetIsHost() || Body == nullptr || not Body->GetIsAlive() || not Body->Target.IsValid() || ShareOfOwnHealth <= 0.f)
	{
		return false;
	}
	const float Most = Body->Target->GetMaxHealth();
	const float Before = Body->Target->GetHealth();
	if (Before >= Most)
	{
		return false;
	}
	Body->Target->SetHealthPoints(Most, FMath::Min(Most, Before + Body->OwnHealth * ShareOfOwnHealth));
	return true;
}

FName UPurpleDeathGrowthSubsystem::FindBodyOfSource(const int32 Source) const
{
	const FPurpleDeathBody* const Body = M_Bodies.FindByPredicate([Source](const FPurpleDeathBody& Other)
	{
		return Other.Kind != EPurpleDeathBodyKind::Artery && Other.Source == Source && Source != INDEX_NONE;
	});
	return Body != nullptr ? Body->Id : NAME_None;
}

// ---- Rows ----

void UPurpleDeathGrowthSubsystem::ApplyDangerOp(const FPurpleDeathOp& Op)
{
	switch (Op.Type)
	{
	case EPurpleDeathOp::Danger:
		ApplyDanger(Op.bIsDangerous);
		return;
	case EPurpleDeathOp::Reopen:
		M_Field.Reopen(Op.Time, FVector2D(Op.Location), Op.ReachCm);
		return;
	case EPurpleDeathOp::Devour:
		M_Devour.ApplyRow(*this, Op.Payload, Op.Time);
		return;
	case EPurpleDeathOp::SpineHit:
		ApplySpineHit(Op);
		return;
	case EPurpleDeathOp::SpineGrow:
		M_Spines.Grow(Op.Thorn, Op.Location, Op.Time);
		break;
	case EPurpleDeathOp::SpineAttack:
		M_Spines.Attack(Op.Thorn);
		return;
	case EPurpleDeathOp::SpineDie:
		ApplySpineDeath(Op);
		break;
	default:
		return;
	}
	M_Field.SetAnchors(M_Spines.GetAnchors());
}

void UPurpleDeathGrowthSubsystem::ApplyDanger(const bool bDangerous)
{
	bM_IsDangerous = bDangerous;
	if (M_Ground.IsValid())
	{
		M_Ground->SetIsWet(bDangerous);
	}
	UE_LOG(LogPurpleDeathDanger, Display, TEXT("PD_SPINE dangerous=%d side=%s"), bDangerous ? 1 : 0,
	       GetIsHost() ? TEXT("host") : TEXT("guest"));
	if (not bDangerous)
	{
		M_DangerLooks.Reset();
		ClearSpines();
		return;
	}
	if (not M_DangerLooks.IsValid())
	{
		M_DangerLooks = FPurpleDeathMeshes::LoadDangerLooks(FStreamableDelegate::CreateUObject(this, &ThisClass::PrepareLooks));
	}
	LoadDangerSounds();
	// On a guest who comes back the nests stand before the state says that they are dangerous.
	for (TActorIterator<APurpleDeathTarget> Target(GetWorld()); Target; ++Target)
	{
		if (Target->HasActorBegunPlay() && not GetIsWatched(**Target))
		{
			NoteTarget(**Target);
		}
	}
}

void UPurpleDeathGrowthSubsystem::ApplySpineHit(const FPurpleDeathOp& Op)
{
	const FPurpleDeathSpine* const Spine = M_Spines.Find(Op.Thorn.Id);
	if (Spine == nullptr)
	{
		return;
	}
	NoteCue(PurpleDeathSounds::GetSpineCue(int32(Spine->Kind), EPurpleDeathSpineMoment::Strike), Spine->Location, Op.Time);
	if (Spine->Kind == EPurpleDeathSpineKind::Tusk)
	{
		ShakeGround(Spine->Location, PurpleDeathGrowthDanger::TuskCalibre);
	}
}

void UPurpleDeathGrowthSubsystem::ApplySpineDeath(const FPurpleDeathOp& Op)
{
	M_Spines.Die(Op.Thorn.Id, Op.Time, Op.Thorn.bWasShot, Op.Thorn.bComesBack);
	const FPurpleDeathSpine* const Spine = M_Spines.Find(Op.Thorn.Id);
	if (Spine == nullptr || not Spine->GetIsDying())
	{
		return;
	}
	if (Op.Thorn.bWasShot)
	{
		NoteCue(PurpleDeathSounds::GetSpineCue(int32(Spine->Kind), EPurpleDeathSpineMoment::Death), Spine->Location, Op.Time);
	}
	if (Spine->bIsRoot)
	{
		NoteCue(EPurpleDeathCue::CordSnap, Spine->Location, Op.Time);
	}
	if (not GetIsHost())
	{
		UE_LOG(LogPurpleDeathDanger, Log, TEXT("PD_SPINE side=guest die id=%d root=%d shot=%d t=%.1f"), Spine->Id,
		       Spine->bIsRoot ? 1 : 0, Op.Thorn.bWasShot ? 1 : 0, Op.Time);
	}
}

void UPurpleDeathGrowthSubsystem::KillSpinesOf(const FPurpleDeathBody& Body, const float Time)
{
	if (bM_IsDangerous && Body.Source >= 0 && Body.Source < PurpleDeath::MaxSources)
	{
		M_Spines.DieWithSource(uint8(Body.Source), Body.Location, Time);
		M_Field.SetAnchors(M_Spines.GetAnchors());
	}
}

// ---- Time ----

void UPurpleDeathGrowthSubsystem::TickDanger()
{
	M_Census.Step(M_Field, M_Time, M_Random);
	M_Devour.TickShared(*this);
	(void)M_Spines.Prune(M_Time);
	TickSpineCues();
	TickTargetHealth();
}

void UPurpleDeathGrowthSubsystem::TickSpineCues()
{
	using namespace PurpleDeathGrowthDanger;
	const auto Note = [this](const FPurpleDeathSpine& Spine, const EPurpleDeathSpineMoment Moment, const float Time)
	{
		NoteCue(PurpleDeathSounds::GetSpineCue(int32(Spine.Kind), Moment), Spine.Location, Time);
	};
	for (FPurpleDeathSpine& Spine : M_Spines.GetAllMutable())
	{
		const float Lead = Spine.GetLeadSeconds();
		if ((Spine.CuesPlayed & LeadPlayed) == 0)
		{
			// The voice of drawing back is the quiet lead of one that never draws back.
			Spine.CuesPlayed |= Lead > 0.f ? LeadPlayed : LeadPlayed | WarningPlayed;
			Note(Spine, Lead > 0.f ? EPurpleDeathSpineMoment::WindUp : EPurpleDeathSpineMoment::Warning, Spine.StartTime);
			if (not GetIsHost())
			{
				UE_LOG(LogPurpleDeathDanger, Log, TEXT("PD_SPINE side=guest grow kind=%d id=%d root=%d at %.0f %.0f t=%.1f"),
				       int32(Spine.Kind), Spine.Id, Spine.bIsRoot ? 1 : 0, Spine.Location.X, Spine.Location.Y, Spine.StartTime);
			}
		}
		if ((Spine.CuesPlayed & WarningPlayed) == 0 && M_Time >= Spine.StartTime + Lead)
		{
			Spine.CuesPlayed |= WarningPlayed;
			Note(Spine, EPurpleDeathSpineMoment::Warning, Spine.StartTime + Lead);
		}
		const float BreakOut = Spine.StartTime + Spine.GetBulgeSeconds();
		if ((Spine.CuesPlayed & BreakOutPlayed) == 0 && M_Time >= BreakOut && Spine.DeathTime > BreakOut)
		{
			Spine.CuesPlayed |= BreakOutPlayed;
			Note(Spine, EPurpleDeathSpineMoment::BreakOut, BreakOut);
		}
		if (Spine.AttackTime >= PurpleDeath::Never || Spine.GetIsDying())
		{
			continue;
		}
		if (Spine.CuedAttack != Spine.AttackTime && M_Time >= Spine.AttackTime)
		{
			Spine.CuedAttack = Spine.AttackTime;
			Note(Spine, EPurpleDeathSpineMoment::WindUp, Spine.AttackTime);
		}
		const float Strike = Spine.AttackTime + PurpleDeathSpineTimes::WindUp;
		if (Spine.CuedStrike != Spine.AttackTime && M_Time >= Strike)
		{
			Spine.CuedStrike = Spine.AttackTime;
			Note(Spine, EPurpleDeathSpineMoment::Strike, Strike);
		}
	}
}

void UPurpleDeathGrowthSubsystem::NoteTarget(APurpleDeathTarget& Target)
{
	const EPurpleDeathTargetKind Kind = Target.GetTargetKind();
	const bool bIsWatched = Kind == EPurpleDeathTargetKind::Nest || Kind == EPurpleDeathTargetKind::Scythe ||
		Kind == EPurpleDeathTargetKind::Quill;
	if (bIsWatched && bM_IsDangerous)
	{
		M_WatchedTargets.Add({&Target, 0.f, 0.f});
	}
}

bool UPurpleDeathGrowthSubsystem::GetIsWatched(const APurpleDeathTarget& Target) const
{
	return M_WatchedTargets.ContainsByPredicate([&Target](const FWatchedTarget& Watched) { return Watched.Target.Get() == &Target; });
}

void UPurpleDeathGrowthSubsystem::TickTargetHealth()
{
	M_WatchedTargets.RemoveAllSwap([](const FWatchedTarget& Watched) { return not Watched.Target.IsValid(); });
	for (FWatchedTarget& Watched : M_WatchedTargets)
	{
		const APurpleDeathTarget& Target = *Watched.Target;
		const float Health = Target.GetHealth();
		const float Most = Target.GetMaxHealth();
		const EPurpleDeathTargetKind Kind = Target.GetTargetKind();
		if (Kind == EPurpleDeathTargetKind::Nest && Most != Watched.Most)
		{
			UE_LOG(LogPurpleDeathDanger, Log, TEXT("PD_TARGET side=%s nest at %.0f %.0f health=%.0f of %.0f t=%.1f"),
			       GetIsHost() ? TEXT("host") : TEXT("guest"), Target.GetActorLocation().X, Target.GetActorLocation().Y,
			       Health, Most, M_Time);
		}
		// A root that dies takes health too, but then the maximum changes with it.
		if (Kind == EPurpleDeathTargetKind::Nest && Most == Watched.Most && Health < Watched.Health)
		{
			NoteNestHit(Target);
		}
		if (Kind == EPurpleDeathTargetKind::Nest)
		{
			NoteNestHealth(Watched);
		}
		const bool bIsHurt = Kind != EPurpleDeathTargetKind::Nest && Health > 0.f && Health < Watched.Health;
		if (bIsHurt)
		{
			const EPurpleDeathSpineKind Spine = Kind == EPurpleDeathTargetKind::Scythe ? EPurpleDeathSpineKind::Scythe
				: EPurpleDeathSpineKind::Quill;
			const FVector Foot = Target.GetActorLocation() - FVector(0.f, 0.f, Target.GetHalfSize().Z);
			NoteCue(PurpleDeathSounds::GetSpineCue(int32(Spine), EPurpleDeathSpineMoment::Hurt), Foot, M_Time);
			if (M_SpineView.IsValid())
			{
				M_SpineView->NoteHurt(M_Spines.GetAll(), Foot, M_Time);
			}
		}
		Watched.Health = Health;
		Watched.Most = Most;
	}
	TickNestHits();
}

const FPurpleDeathBody* UPurpleDeathGrowthSubsystem::FindNestOf(const APurpleDeathTarget& Target) const
{
	return M_Bodies.FindByPredicate([&Target](const FPurpleDeathBody& Other)
	{
		constexpr float SamePlaceCm = 500.f;
		return Other.Kind == EPurpleDeathBodyKind::Nest && Other.GetIsAlive() &&
			FVector::Dist2D(Other.Location, Target.GetActorLocation()) < SamePlaceCm;
	});
}

void UPurpleDeathGrowthSubsystem::NoteNestHealth(FWatchedTarget& Nest)
{
	const float Share = Nest.Target->GetHealth() / FMath::Max(Nest.Target->GetMaxHealth(), 1.f);
	int32 Wounds = 0;
	for (const float Below : PurpleDeath::ClenchesBelow)
	{
		Wounds += Share < Below ? 1 : 0;
	}
	// It never opens again, also when it heals.
	if (Wounds <= Nest.Wounds)
	{
		return;
	}
	// Whoever joins later finds it narrow without seeing the jerk.
	const bool bIsFirstLook = Nest.Most <= 0.f;
	Nest.Wounds = Wounds;
	Nest.WoundTime = bIsFirstLook ? 0.f : M_Time;
	UE_LOG(LogPurpleDeathDanger, Log, TEXT("PD_TARGET side=%s nest clenches wounds=%d share=%.2f t=%.1f"),
	       GetIsHost() ? TEXT("host") : TEXT("guest"), Wounds, Share, M_Time);
	const FPurpleDeathBody* const Body = FindNestOf(*Nest.Target);
	if (not bIsFirstLook && Body != nullptr)
	{
		NoteCue(Wounds == 1 ? EPurpleDeathCue::NestClench : EPurpleDeathCue::NestClenchDeep, Body->Location, M_Time);
	}
}

void UPurpleDeathGrowthSubsystem::ShowNest(const FPurpleDeathBody& Nest, const float HitStrength) const
{
	const FWatchedTarget* const Watched = M_WatchedTargets.FindByPredicate([this, &Nest](const FWatchedTarget& Other)
	{
		return Other.Target.IsValid() && FindNestOf(*Other.Target) == &Nest;
	});
	if (Nest.Organism.IsValid())
	{
		const float Clench = Watched != nullptr ? APurpleDeathOrganism::GetClench(Watched->Wounds, M_Time - Watched->WoundTime) : 0.f;
		Nest.Organism->ShowWound(HitStrength, Clench);
	}
}

void UPurpleDeathGrowthSubsystem::NoteNestHit(const APurpleDeathTarget& Nest)
{
	const FPurpleDeathBody* const Body = FindNestOf(Nest);
	if (Body == nullptr)
	{
		return;
	}
	const bool bIsShielded = M_Spines.GetAll().ContainsByPredicate([this, Body](const FPurpleDeathSpine& Spine)
	{
		return Spine.bIsRoot && Spine.Source == Body->Source && not Spine.GetIsDying() &&
			M_Time >= Spine.GetJoinTime();
	});
	FNestHit* Hit = M_NestHits.FindByPredicate([Body](const FNestHit& Other) { return Other.Nest == Body->Id; });
	Hit = Hit != nullptr ? Hit : &M_NestHits.AddDefaulted_GetRef();
	// Machine guns would restart the swelling before it left the nest.
	constexpr float LeastSeconds = 0.4f;
	if (Hit->Nest == Body->Id && Hit->bWasShielded == bIsShielded && M_Time < Hit->Time + LeastSeconds)
	{
		return;
	}
	*Hit = {Body->Id, M_Time, bIsShielded};
	NoteCue(bIsShielded ? EPurpleDeathCue::NestShielded : EPurpleDeathCue::NestWound, Body->Location, M_Time);
	UE_LOG(LogPurpleDeathDanger, Verbose, TEXT("PD_SPINE side=%s nest_hit %s shielded=%d t=%.1f"),
	       GetIsHost() ? TEXT("host") : TEXT("guest"), *Body->Id.ToString(), bIsShielded ? 1 : 0, M_Time);
}

void UPurpleDeathGrowthSubsystem::TickNestHits()
{
	for (const FWatchedTarget& Watched : M_WatchedTargets)
	{
		const FPurpleDeathBody* const Clenched = Watched.Wounds > 0 && Watched.Target.IsValid() ? FindNestOf(*Watched.Target) : nullptr;
		if (Clenched != nullptr)
		{
			ShowNest(*Clenched, 0.f);
		}
	}
	constexpr float WoundSeconds = 0.4f;
	for (int32 Index = M_NestHits.Num() - 1; Index >= 0; --Index)
	{
		const FNestHit& Hit = M_NestHits[Index];
		const float Left = 1.f - (M_Time - Hit.Time) / WoundSeconds;
		const FPurpleDeathBody* const Body = FindBody(Hit.Nest);
		if (not Hit.bWasShielded && Body != nullptr && Body->GetIsAlive())
		{
			ShowNest(*Body, FMath::Clamp(Left, 0.f, 1.f));
		}
		constexpr float ForgetAfter = -1.f;
		if (Left < ForgetAfter)
		{
			M_NestHits.RemoveAtSwap(Index);
		}
	}
}

float UPurpleDeathGrowthSubsystem::GetLastShieldedHit(const FPurpleDeathSpine& Root) const
{
	const FName Nest = FindBodyOfSource(Root.Source);
	const FNestHit* const Hit = M_NestHits.FindByPredicate([Nest](const FNestHit& Other)
	{
		return Other.Nest == Nest && Other.bWasShielded;
	});
	return Hit != nullptr ? Hit->Time : PurpleDeath::Never;
}

void UPurpleDeathGrowthSubsystem::OnSpineTargetDied(const uint16 Id)
{
	M_SpineHost.OnTargetDied(*this, Id);
}

void UPurpleDeathGrowthSubsystem::TakeSpines(FPurpleDeathSpineSet&& Spines)
{
	for (FPurpleDeathSpine& Spine : Spines.GetAllMutable())
	{
		if (const FPurpleDeathSpine* const Known = M_Spines.Find(Spine.Id))
		{
			Spine.CuesPlayed = Known->CuesPlayed;
			Spine.CuedAttack = Known->CuedAttack;
			Spine.CuedStrike = Known->CuedStrike;
		}
	}
	M_Spines = MoveTemp(Spines);
	M_Field.SetAnchors(M_Spines.GetAnchors());
}

void UPurpleDeathGrowthSubsystem::ClearSpines()
{
	M_Spines.Reset();
	M_Field.SetAnchors({});
	M_SpineHost.RemoveTargets(*this);
	M_SpineHost.Reset();
	M_WatchedTargets.Reset();
	M_NestHits.Reset();
	if (M_SpineView.IsValid())
	{
		M_SpineView->Destroy();
	}
	M_SpineView.Reset();
	bM_ViewShowsSpines = false;
}

// ---- Picture and sound ----

UMaterialInstanceDynamic* UPurpleDeathGrowthSubsystem::GetFieldMaterial(const TCHAR* Name) const
{
	return M_Ground.IsValid() ? M_Ground->GetFieldMaterial(Name) : nullptr;
}

TArray<FVector> UPurpleDeathGrowthSubsystem::GetCordPath(const FPurpleDeathSpine& Spine) const
{
	using namespace PurpleDeathGrowthDanger;
	TArray<FVector> Path;
	const FPurpleDeathBody* const Nest = FindBody(FindBodyOfSource(Spine.Source));
	if (Nest == nullptr)
	{
		return Path;
	}
	const FVector Way = (Spine.Location - Nest->Location).GetSafeNormal2D();
	const FVector Side(-Way.Y, Way.X, 0.f);
	const FVector From = Nest->Location + Way * CordFromNestCm;
	const FVector To = Spine.Location - Way * (FPurpleDeathSpine::CordFootCm * Spine.GetSize());
	const int32 NumPieces = FMath::Clamp(FMath::RoundToInt32(FVector::Dist2D(From, To) / CordPieceCm), 1, MaxCordPieces);
	const float Swing = (Spine.Variant % 2 == 0 ? 1.f : -1.f) * CordSwingCm;
	for (int32 Point = 0; Point <= NumPieces; ++Point)
	{
		const float Share = float(Point) / NumPieces;
		FVector Place = FMath::Lerp(From, To, Share) + Side * Swing * FMath::Sin(Share * UE_TWO_PI);
		const int32 Cell = M_Field.FindCell(FVector2D(Place));
		const bool bIsKnown = Cell != INDEX_NONE && M_Field.GetCell(Cell).Terrain == FPurpleDeathField::TerrainOpen;
		Place.Z = (Point == 0 ? Nest->Location.Z : bIsKnown ? M_Field.GetCell(Cell).Height
			: FMath::Lerp(Nest->Location.Z, Spine.Location.Z, Share)) + CordHeightCm;
		Path.Add(Place);
	}
	return Path;
}

void UPurpleDeathGrowthSubsystem::MakeSpineView()
{
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	M_SpineView = GetWorld()->SpawnActor<APurpleDeathSpineView>(Parameters);
}

void UPurpleDeathGrowthSubsystem::LoadDangerSounds()
{
	LoadDust();
	LoadSounds();
	if (not bM_IsDangerous || not M_SoundLoad.IsValid())
	{
		return;
	}
	if (M_SoundLoad->BindCompleteDelegate(FStreamableDelegate::CreateUObject(this, &ThisClass::LoadDangerSounds)))
	{
		// Comes back when the set is there: only the set knows where the sounds of the danger are.
		return;
	}
	const UPurpleDeathSoundSet* const Sounds = Cast<UPurpleDeathSoundSet>(M_SoundLoad->GetLoadedAsset());
	if (IsValid(Sounds) && not Sounds->Danger.IsNull() && not M_DangerSoundLoad.IsValid())
	{
		M_DangerSoundLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Sounds->Danger.ToSoftObjectPath());
	}
}

void UPurpleDeathGrowthSubsystem::PrepareLooks()
{
	if (not bM_IsDangerous || not FApp::CanEverRender() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	if (not M_Ground.IsValid())
	{
		MakeGround();
	}
	else if (not M_SpineView.IsValid())
	{
		MakeSpineView();
	}
	else if (not M_Ground->MakeNextPart() && not M_SpineView->MakeNextLayer() && not M_Devour.PrepareNextLook(*GetWorld()))
	{
		UE_LOG(LogPurpleDeathDanger, Display, TEXT("PD_LOOKS ready t=%.2f"), M_Time);
		return;
	}
	(void)GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::PrepareLooks);
}

void UPurpleDeathGrowthSubsystem::TickSpineView()
{
	// The view exists before the first spine; until then it is left alone, or it would make all its layers at once.
	if (not FApp::CanEverRender() || (M_Spines.GetIsEmpty() && not bM_ViewShowsSpines))
	{
		return;
	}
	if (not M_SpineView.IsValid())
	{
		MakeSpineView();
	}
	bM_ViewShowsSpines = true;
	if (M_SpineView.IsValid())
	{
		M_SpineView->Update(M_Spines.GetAll(), M_Time, [this](const FPurpleDeathSpine& Spine) { return GetCordPath(Spine); },
		                    [this](const FPurpleDeathSpine& Spine) { return GetLastShieldedHit(Spine); },
		                    [this](const FVector& Place)
		                    {
			                    return M_Field.GetThickness(FVector2D(Place), M_Time) * PurpleDeathGrowthDanger::CoverHeightCm;
		                    },
		                    [this](const FVector& Place) -> TOptional<float>
		                    {
			                    const int32 Cell = M_Field.FindCell(FVector2D(Place));
			                    const bool bIsOpen = Cell != INDEX_NONE && M_Field.GetCell(Cell).Terrain == FPurpleDeathField::TerrainOpen;
			                    return bIsOpen ? TOptional<float>(M_Field.GetCell(Cell).Height) : TOptional<float>();
		                    });
	}
}

void UPurpleDeathGrowthSubsystem::SetSoundScene() const
{
	TArray<FPurpleDeathGrip> Grips;
	for (const FPurpleDeathSpine& Spine : M_Spines.GetAll())
	{
		const FName Nest = FindBodyOfSource(Spine.Source);
		const FPurpleDeathBody* const Body = FindBody(Nest);
		const bool bBeats = Spine.bIsRoot && not Spine.GetIsDying() && Body != nullptr &&
			M_Time >= Spine.GetJoinTime();
		if (bBeats)
		{
			Grips.Add({EPurpleDeathGripKind::RootCord, Spine.Id, Nest, (Spine.Location + Body->Location) * 0.5f, 1.f});
		}
	}
	M_Devour.AppendGrips(Grips, M_Time);
	M_Speaker->SetScene(Grips, GetCoveredSquareMetres());
}
