// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RepairCrewBehaviour.h"

#include "RepairPostComponent.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/TechTree/Technologies/FieldKits/RecoveryCrewKit/RecoveryCrewComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "Components/LineBatchComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Player/PlayerOutlineComponent/RTSOutlineHelpers/FRTSOutlineHelpers.h"
#include "RTS_Survival/Player/PlayerOutlineComponent/RTSOutlineTypes/RTSOutlineTypes.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/ERTSRadiusType.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/RTSRadiusPoolSubsystem/RTSRadiusPoolSubsystem.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace RepairCrewHover
{
	constexpr float RefreshSeconds = 0.05f;
	constexpr float PostHeight = 120.f;
	constexpr float DotSpacing = 70.f;
	constexpr float DotLength = 10.f;
	constexpr float DotWidth = 5.f;
	const FLinearColor LinkColor(0.15f, 1.f, 0.78f);

	void AddDots(const FVector& Start, const FVector& End, TArray<FBatchedLine>& Dots)
	{
		const FVector Direction = (End - Start).GetSafeNormal();
		const double Length = FVector::Distance(Start, End);
		constexpr float UntilFlushed = 0.f;
		for (float Distance = DotSpacing * 0.5f; Distance + DotLength < Length; Distance += DotSpacing)
		{
			const FVector Dot = Start + Direction * Distance;
			Dots.Emplace(Dot, Dot + Direction * DotLength, LinkColor, UntilFlushed, DotWidth, SDPG_Foreground);
		}
	}
}

URepairCrewBehaviour::URepairCrewBehaviour()
{
	BehaviourLifeTime = EBehaviourLifeTime::Permanent;
	BehaviourIcon = EBehaviourIcon::RepairRadius;
	M_TitleText = TEXT("Repair crew");
	M_DisplayText = TEXT("Workers automatically repair nearby allied vehicles and buildings. Hover to locate the crew and see the repair range.");
	M_BuffType = EBuffDebuffType::Buff;
}

void URepairCrewBehaviour::SetAvailable(AActor& Host, const bool bAvailable)
{
	UBehaviourComp* Behaviours = Host.FindComponentByClass<UBehaviourComp>();
	if (not IsValid(Behaviours))
	{
		return;
	}
	if (not bAvailable)
	{
		Behaviours->RemoveBehaviour(StaticClass());
		return;
	}
	if (not Behaviours->GetBehaviourByClass(StaticClass()))
	{
		Behaviours->AddBehaviour(StaticClass());
	}
}

void URepairCrewBehaviour::OnAdded(AActor* BehaviourOwner)
{
	if (BehaviourOwner->FindComponentByClass<URecoveryCrewComponent>())
	{
		M_DisplayText = TEXT("Workers automatically repair your nearby vehicles. Hover to locate the crew and see the repair range.");
	}
	Super::OnAdded(BehaviourOwner);
	if (USelectionComponent* Selection = BehaviourOwner->FindComponentByClass<USelectionComponent>())
	{
		Selection->OnUnitDeselected.AddUObject(this, &URepairCrewBehaviour::HideCrew);
	}
}

void URepairCrewBehaviour::OnRemoved(AActor* BehaviourOwner)
{
	HideCrew();
	if (USelectionComponent* Selection = BehaviourOwner->FindComponentByClass<USelectionComponent>())
	{
		Selection->OnUnitDeselected.RemoveAll(this);
	}
	Super::OnRemoved(BehaviourOwner);
}

void URepairCrewBehaviour::OnBehaviorHover(const bool bIsHovering)
{
	if (not bIsHovering)
	{
		HideCrew();
		return;
	}
	AActor* Owner = GetOwningActor();
	if (not IsValid(Owner) || M_RefreshTimer.IsValid())
	{
		return;
	}
	const URepairPostComponent* Post = Owner->FindComponentByClass<URepairPostComponent>();
	const URecoveryCrewComponent* Factory = Owner->FindComponentByClass<URecoveryCrewComponent>();
	UWorld* World = Owner->GetWorld();
	if ((not IsValid(Post) && not IsValid(Factory)) || not IsValid(World))
	{
		return;
	}
	// Factories already show their yard while selected and retain it after the hover ends.
	URTSRadiusPoolSubsystem* Pool = World->GetSubsystem<URTSRadiusPoolSubsystem>();
	if (IsValid(Pool) && (not IsValid(Factory) || not Factory->GetIsShowingYardRadius()))
	{
		M_RadiusId = Pool->CreateRTSRadius(Owner->GetActorLocation(), IsValid(Post) ? Post->GetRepairRange() : Factory->GetRepairRadius(),
		                                  ERTSRadiusType::FullCircle_RepairRange);
	}
	M_Lines = NewObject<ULineBatchComponent>(Owner);
	M_Lines->bCalculateAccurateBounds = false;
	M_Lines->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Lines->SetCanEverAffectNavigation(false);
	M_Lines->RegisterComponent();
	World->GetTimerManager().SetTimer(M_RefreshTimer, this, &URepairCrewBehaviour::RefreshCrew,
	                                  RepairCrewHover::RefreshSeconds, true);
	RefreshCrew();
}

namespace RepairCrewHover
{
	TArray<ASquadUnit*> GetWorkers(const AActor& Owner)
	{
		if (const URepairPostComponent* Post = Owner.FindComponentByClass<URepairPostComponent>())
		{
			return Post->GetLivingWorkers();
		}
		const URecoveryCrewComponent* Factory = Owner.FindComponentByClass<URecoveryCrewComponent>();
		const ASquadController* Crew = IsValid(Factory) ? Factory->GetCrew() : nullptr;
		if (not IsValid(Crew))
		{
			return {};
		}
		return Crew->GetSquadUnitsForNetRoster().FilterByPredicate([](ASquadUnit* Worker)
		{
			return IsValid(Worker) && Worker->IsUnitAlive();
		});
	}
}

void URepairCrewBehaviour::RefreshCrew()
{
	AActor* Owner = GetOwningActor();
	ULineBatchComponent* Lines = M_Lines.Get();
	if (not IsValid(Owner) || not IsValid(Lines))
	{
		HideCrew();
		return;
	}
	TSet<USkeletalMeshComponent*> Visible;
	TArray<FBatchedLine> Dots;
	const FVector Start = Owner->GetActorLocation() + FVector::UpVector * RepairCrewHover::PostHeight;
	for (ASquadUnit* Worker : RepairCrewHover::GetWorkers(*Owner))
	{
		USkeletalMeshComponent* Mesh = Worker->GetMesh();
		if (not IsValid(Mesh))
		{
			continue;
		}
		Visible.Add(Mesh);
		OutlineWorker(*Mesh);
		RepairCrewHover::AddDots(Start, Worker->GetActorLocation(), Dots);
	}
	ClearMissingOutlines(Visible);
	Lines->Flush();
	Lines->DrawLines(Dots);
}

void URepairCrewBehaviour::OutlineWorker(USkeletalMeshComponent& Mesh)
{
	if (M_Outlines.Contains(&Mesh))
	{
		return;
	}
	const bool bEnabled = Mesh.bRenderCustomDepth;
	const int32 Stencil = Mesh.CustomDepthStencilValue;
	FRTSOutlineHelpers::SetRTSOutLineOnComponent(&Mesh, ERTSOutLineTypes::Radixite);
	M_Outlines.Add(&Mesh, FPreviousOutline{bEnabled, Stencil, Mesh.CustomDepthStencilValue});
}

void URepairCrewBehaviour::ClearMissingOutlines(const TSet<USkeletalMeshComponent*>& Visible)
{
	for (auto It = M_Outlines.CreateIterator(); It; ++It)
	{
		USkeletalMeshComponent* Mesh = It.Key().Get();
		if (Visible.Contains(Mesh))
		{
			continue;
		}
		const FPreviousOutline Previous = It.Value();
		It.RemoveCurrent();
		if (not IsValid(Mesh) || not Mesh->bRenderCustomDepth || Mesh->CustomDepthStencilValue != Previous.HoverStencil)
		{
			continue;
		}
		Mesh->SetCustomDepthStencilValue(Previous.Stencil);
		Mesh->SetRenderCustomDepth(Previous.bEnabled);
	}
}

void URepairCrewBehaviour::HideCrew()
{
	ClearMissingOutlines({});
	if (ULineBatchComponent* Lines = M_Lines.Get())
	{
		Lines->DestroyComponent();
		M_Lines = nullptr;
	}
	const AActor* Owner = GetOwningActor();
	UWorld* World = Owner ? Owner->GetWorld() : nullptr;
	if (World)
	{
		World->GetTimerManager().ClearTimer(M_RefreshTimer);
		URTSRadiusPoolSubsystem* Pool = World->GetSubsystem<URTSRadiusPoolSubsystem>();
		if (M_RadiusId > 0 && IsValid(Pool))
		{
			Pool->HideRTSRadiusById(M_RadiusId);
		}
	}
	M_RadiusId = INDEX_NONE;
}

int32 URepairCrewBehaviour::GetVisibleDotCount() const
{
	return M_Lines ? M_Lines->BatchedLines.Num() : 0;
}
