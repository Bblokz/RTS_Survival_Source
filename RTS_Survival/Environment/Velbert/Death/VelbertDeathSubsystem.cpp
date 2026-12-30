// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDeathSubsystem.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathField.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGround.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathMeshes.h"
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"
#include "VelbertDeathBody.h"
#include "VelbertDeathCover.h"
#include "VelbertDeathRoots.h"
#include "VelbertDeathTuning.h"
#include "VelbertDemeterSite.h"

namespace VelbertDeathSubsystem
{
	constexpr float FireRuleSeconds = 0.5f;
	constexpr float CoverSeconds = 0.1f;
	constexpr float WarmUpSeconds = 0.1f;
	// All 2401 points are known long before the 10 s of the warning are over.
	constexpr int32 GroundPointsPerStep = 100;
	const TCHAR* const MeshFolder = TEXT("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/");
	const TCHAR* const MaterialFolder = TEXT("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/");
	// What the growth itself makes in the frame in which it opens (APurpleDeathGround::DetailKinds). A growth that is not
	// "dangerous" prepares nothing ahead, so its ground and these would be grey in that frame, and loading them would hold it up.
	const TCHAR* const GrowthSkin = TEXT("M_PD_Ground");
	const TCHAR* const DetailSkin = TEXT("M_PD_Detail");
	const TCHAR* const NestModel = TEXT("SM_PD_NestBody");
	const TCHAR* const DetailModels[] = {
		TEXT("SM_PD_VeinFan_A"), TEXT("SM_PD_VeinFan_B"), TEXT("SM_PD_Pustules_A"), TEXT("SM_PD_Pustules_B"),
		TEXT("SM_PD_Tendril"), TEXT("SM_PD_Skirt_A"), TEXT("SM_PD_Skirt_B")};
	constexpr float DustRangeCm = 500.f;

	/**
	 * @brief The growth bursts with a cloud of house dust, made for daylight: at night on open ground it is a white square of
	 * 8 m for 3 s. The first opening of a match has none, its effect is not loaded yet; so the later ones get none either.
	 */
	void RemoveHouseDust(const UWorld& World, const FVector& Location)
	{
		const UNiagaraSystem* const Dust = UPurpleDeathGrowthSettings::Get().BurstDust.Get();
		for (TObjectIterator<UNiagaraComponent> Cloud; Dust != nullptr && Cloud; ++Cloud)
		{
			if (Cloud->GetWorld() == &World && Cloud->GetAsset() == Dust &&
				FVector::Dist(Cloud->GetComponentLocation(), Location) < DustRangeCm)
			{
				Cloud->DeactivateImmediate();
				Cloud->SetVisibility(false);
			}
		}
	}
}

bool UVelbertDeathSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return World != nullptr && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UVelbertDeathSubsystem::Deinitialize()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_FireRuleTimer);
		World->GetTimerManager().ClearTimer(M_CoverTimer);
		World->GetTimerManager().ClearTimer(M_WarmUpTimer);
	}
	M_WarmUp.Stop();
	M_LooksLoad.Reset();
	Super::Deinitialize();
}

void UVelbertDeathSubsystem::RegisterSite(AVelbertDemeterSite* Site)
{
	if (IsValid(Site))
	{
		M_Sites.AddUnique(Site);
		LoadLooks(*Site);
	}
}

void UVelbertDeathSubsystem::LoadLooks(const AVelbertDemeterSite& Site)
{
	if (M_LooksLoad.IsValid() || not IsValid(Site.GetTuning()) || not IsValid(Site.GetTuning()->CoverMaterial.Get()))
	{
		return;
	}
	TArray<const TCHAR*> Names = {UVelbertDeathCover::TileName, VelbertDeathSubsystem::NestModel};
	Names.Append(VelbertDeathSubsystem::DetailModels, UE_ARRAY_COUNT(VelbertDeathSubsystem::DetailModels));
	for (int32 Kind = 0; Kind < UVelbertDeathRoots::NumKinds; ++Kind)
	{
		Names.Add(UVelbertDeathRoots::GetModelName(Kind));
	}
	TArray<FSoftObjectPath> Paths;
	const auto AddPath = [&Paths](const TCHAR* const Folder, const TCHAR* const Name)
	{
		const FString Package = FString(Folder) + Name;
		if (FPackageName::DoesPackageExist(Package))
		{
			Paths.Emplace(Package + TEXT(".") + Name);
		}
	};
	for (const TCHAR* const Name : Names)
	{
		AddPath(VelbertDeathSubsystem::MeshFolder, Name);
	}
	AddPath(VelbertDeathSubsystem::MaterialFolder, VelbertDeathSubsystem::GrowthSkin);
	AddPath(VelbertDeathSubsystem::MaterialFolder, VelbertDeathSubsystem::DetailSkin);
	if (not Paths.IsEmpty())
	{
		M_LooksLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			MoveTemp(Paths), FStreamableDelegate::CreateUObject(this, &UVelbertDeathSubsystem::StartWarmUp));
	}
}

void UVelbertDeathSubsystem::StartWarmUp()
{
	const TArray<AVelbertDemeterSite*> Sites = GetSites();
	AVelbertDemeterSite* const* const Found = Sites.FindByPredicate([](const AVelbertDemeterSite* Site)
	{
		return IsValid(Site->GetTuning()) && IsValid(Site->GetTuning()->CoverMaterial.Get());
	});
	if (Found == nullptr || GetWorld() == nullptr)
	{
		return;
	}
	AVelbertDemeterSite& Holder = **Found;
	M_WarmUp.Add(Holder, FPurpleDeathMeshes::Find(UVelbertDeathCover::TileName), Holder.GetTuning()->CoverMaterial.Get());
	for (int32 Kind = 0; Kind < UVelbertDeathRoots::NumKinds; ++Kind)
	{
		M_WarmUp.Add(Holder, FPurpleDeathMeshes::Find(UVelbertDeathRoots::GetModelName(Kind)), nullptr);
	}
	M_WarmUp.Add(Holder, FPurpleDeathMeshes::Find(UVelbertDeathCover::TileName),
	             FPurpleDeathMeshes::FindMaterial(VelbertDeathSubsystem::GrowthSkin));
	M_WarmUp.Add(Holder, FPurpleDeathMeshes::Find(VelbertDeathSubsystem::NestModel), nullptr);
	for (const TCHAR* const Model : VelbertDeathSubsystem::DetailModels)
	{
		M_WarmUp.Add(Holder, FPurpleDeathMeshes::Find(Model), FPurpleDeathMeshes::FindMaterial(VelbertDeathSubsystem::DetailSkin));
	}
	GetWorld()->GetTimerManager().SetTimer(M_WarmUpTimer, this, &UVelbertDeathSubsystem::UpdateWarmUp,
	                                       VelbertDeathSubsystem::WarmUpSeconds, true);
}

void UVelbertDeathSubsystem::UpdateWarmUp()
{
	if (M_WarmUp.Update())
	{
		GetWorld()->GetTimerManager().ClearTimer(M_WarmUpTimer);
	}
}

TArray<AVelbertDemeterSite*> UVelbertDeathSubsystem::GetSites() const
{
	TArray<AVelbertDemeterSite*> Sites;
	for (const TWeakObjectPtr<AVelbertDemeterSite>& Site : M_Sites)
	{
		if (Site.IsValid())
		{
			Sites.Add(Site.Get());
		}
	}
	Sites.Sort([](const AVelbertDemeterSite& Left, const AVelbertDemeterSite& Right)
	{
		return Left.GetSiteNumber() < Right.GetSiteNumber();
	});
	return Sites;
}

AVelbertDemeterSite* UVelbertDeathSubsystem::FindSite(const int32 Number) const
{
	const TArray<AVelbertDemeterSite*> Sites = GetSites();
	AVelbertDemeterSite* const* const Found = Sites.FindByPredicate([Number](const AVelbertDemeterSite* Site)
	{
		return Site->GetSiteNumber() == Number;
	});
	return Found != nullptr ? *Found : nullptr;
}

AVelbertDemeterSite* UVelbertDeathSubsystem::NoteSalvo(const FVector& Centre)
{
	for (AVelbertDemeterSite* const Site : GetSites())
	{
		const bool bIsHit = Site->GetIsValidTuning() &&
			FVector::Dist2D(Site->GetActorLocation(), Centre) <= Site->GetTuning()->SalvoRadiusCm;
		if (bIsHit && Site->TearOpen())
		{
			(void)FindOrMakeCover(Site->GetSiteNumber());
			return Site;
		}
	}
	return nullptr;
}

void UVelbertDeathSubsystem::EndAll(const bool bInstant)
{
	for (AVelbertDemeterSite* const Site : GetSites())
	{
		Site->Lock();
		Site->End(bInstant);
	}
}

void UVelbertDeathSubsystem::NoteGrowthOpened(const AVelbertDemeterSite& Site)
{
	GetWorld()->GetTimerManager().SetTimer(M_FireRuleTimer, this, &UVelbertDeathSubsystem::UpdateFireRule,
	                                       VelbertDeathSubsystem::FireRuleSeconds, true);
	UpdateFireRule();
	VelbertDeathSubsystem::RemoveHouseDust(*GetWorld(), Site.GetActorLocation());
	OpenCover(Site.GetSiteNumber());
	if (bM_HasOpenedOne)
	{
		return;
	}
	bM_HasOpenedOne = true;
	OnDeathFreed.Broadcast(Site.GetActorLocation());
}

const UVelbertDeathCover* UVelbertDeathSubsystem::FindCover(const int32 Number) const
{
	const TObjectPtr<UVelbertDeathCover>* const Cover = M_Covers.Find(Number);
	return Cover != nullptr ? Cover->Get() : nullptr;
}

UVelbertDeathCover* UVelbertDeathSubsystem::FindOrMakeCover(const int32 Number)
{
	const TObjectPtr<UVelbertDeathCover>* const Known = M_Covers.Find(Number);
	if (Known != nullptr && IsValid(Known->Get()))
	{
		return Known->Get();
	}
	AVelbertDemeterSite* const Site = FindSite(Number);
	if (not IsValid(Site) || not IsValid(Site->GetTuning()) || not IsValid(Site->GetTuning()->CoverMaterial.Get()))
	{
		return nullptr;
	}
	UVelbertDeathCover* const Cover = NewObject<UVelbertDeathCover>(Site, NAME_None, RF_Transient);
	if (not Cover->Setup(Site->GetActorLocation(), Number, *Site->GetTuning()))
	{
		return nullptr;
	}
	Cover->SetupAttachment(Site->GetRootComponent());
	Cover->RegisterComponent();
	Cover->MakeRoots(*Site->GetTuning());
	(void)Cover->GetIsSpent(true);
	M_Covers.Add(Number, Cover);
	GetWorld()->GetTimerManager().SetTimer(M_CoverTimer, this, &UVelbertDeathSubsystem::UpdateCovers,
	                                       VelbertDeathSubsystem::CoverSeconds, true);
	return Cover;
}

void UVelbertDeathSubsystem::OpenCover(const int32 Number)
{
	const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	UVelbertDeathCover* const Cover = FindOrMakeCover(Number);
	if (not IsValid(Growth) || not IsValid(Cover))
	{
		// Bare ground of its own must not stay hidden because another site has a skin.
		UpdateCovers();
		return;
	}
	// Without a warning, at a checkpoint, nothing is measured yet.
	(void)Cover->MeasureGround(MAX_int32);
	Cover->SetOpenTime(Growth->GetGrowthTime());
	UpdateCovers();
}

bool UVelbertDeathSubsystem::GetIsAllUnder(const UPurpleDeathGrowthSubsystem& Growth,
                                           const TConstArrayView<UVelbertDeathCover*> Covers)
{
	const FPurpleDeathField& Field = Growth.GetField();
	for (int32 Index = 0; Index < Field.GetNumSources(); ++Index)
	{
		const FPurpleDeathSource& Source = Field.GetSource(Index);
		const bool bHurts = Source.bIsAlive || Growth.GetCoveredFraction(Source.Location, Source.ReachCm) > 0.f;
		const bool bIsUnder = Covers.ContainsByPredicate([&Source](const UVelbertDeathCover* Cover) { return Cover->GetIsOver(Source); });
		if (bHurts && not bIsUnder)
		{
			return false;
		}
	}
	return true;
}

void UVelbertDeathSubsystem::UpdateCovers()
{
	const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	UPrimitiveComponent* Tiles = nullptr;
	for (TActorIterator<APurpleDeathGround> Ground(GetWorld()); Ground; ++Ground)
	{
		Tiles = Cast<UPrimitiveComponent>(Ground->GetRootComponent());
	}
	const UMaterialInstanceDynamic* const State = IsValid(Tiles) ? Cast<UMaterialInstanceDynamic>(Tiles->GetMaterial(0)) : nullptr;
	TArray<UVelbertDeathCover*> Ready;
	for (auto Entry = M_Covers.CreateIterator(); Entry; ++Entry)
	{
		UVelbertDeathCover* const Cover = Entry.Value().Get();
		const AVelbertDemeterSite* const Site = FindSite(Entry.Key());
		if (not IsValid(Cover) || not IsValid(Site))
		{
			Entry.RemoveCurrent();
			continue;
		}
		const bool bIsLive = Site->GetState() == EVelbertDemeterState::Alive || (IsValid(Growth) &&
			Growth->GetCoveredFraction(Site->GetActorLocation(), UVelbertDeathCover::MostRadiusCm) > 0.f);
		if (Cover->GetIsSpent(bIsLive))
		{
			Cover->DestroyComponent();
			Entry.RemoveCurrent();
			continue;
		}
		if (Cover->MeasureGround(VelbertDeathSubsystem::GroundPointsPerStep) && IsValid(Growth))
		{
			Cover->PlantRoots(*Growth);
			if (IsValid(State))
			{
				Cover->Follow(*State, *Growth);
			}
		}
		if (Cover->GetIsReady())
		{
			Ready.Add(Cover);
		}
	}
	// One component holds the growth's own tiles of all sites, and two skins on the same ground would flicker. So the skins
	// take over only when they cover everything that hurts; otherwise the tiles show everywhere. What stands in it stays.
	// At a checkpoint right after the start the skins may not be ready to be drawn yet; that would be grey slabs.
	const bool bCoversShow = not M_WarmUp.GetIsBusy() && not Ready.IsEmpty() && IsValid(Growth) && GetIsAllUnder(*Growth, Ready);
	for (UVelbertDeathCover* const Cover : Ready)
	{
		if (Cover->GetVisibleFlag() != bCoversShow)
		{
			Cover->SetVisibility(bCoversShow, false);
		}
	}
	if (IsValid(Tiles) && Tiles->GetVisibleFlag() == bCoversShow)
	{
		Tiles->SetVisibility(not bCoversShow, false);
	}
	if (M_Covers.IsEmpty())
	{
		GetWorld()->GetTimerManager().ClearTimer(M_CoverTimer);
	}
}

void UVelbertDeathSubsystem::UpdateFireRule()
{
	const UVelbertDeathTuning* Tuning = nullptr;
	for (const AVelbertDemeterSite* const Site : GetSites())
	{
		Tuning = Site->GetIsGrowing() ? Site->GetTuning() : Tuning;
	}
	if (not IsValid(Tuning))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_FireRuleTimer);
		return;
	}
	VelbertDeathBody::DimCover(*GetWorld(), *Tuning);
	(void)M_FireRule.Update(*GetWorld(), Tuning->QuietRangeCm);
}
