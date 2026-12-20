#include "RTSSlotSmoke.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Components/BoxComponent.h"
#include "Components/MeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "RTS_Survival/GameUI/TacticalIcons/W_TacticalUnitIconCorners.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "CollisionQueryParams.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/GameUI/MiniMap/RTSMinimapIconHelpers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"

namespace RTSSlotSmoke
{
	using FRow = FRTSSlotSmoke::FRow;
	constexpr auto CaptureName = TEXT("RTS_S3_Capture");
	constexpr int32 Owners[] = {3, 2, 1, 0};
	constexpr double CaptureSpacing = 3.0;
	constexpr int32 First = FRTS_TeamColor::TeamColorPrimitiveDataIndex;
	constexpr int32 Alpha = First + 3;

	FString Colour(const FLinearColor& Color)
	{
		constexpr float Scale = 100.f;
		return FString::Printf(TEXT("%d,%d,%d,%d"), FMath::RoundToInt(Color.R * Scale),
			FMath::RoundToInt(Color.G * Scale), FMath::RoundToInt(Color.B * Scale), FMath::RoundToInt(Color.A * Scale));
	}

	FString Read(const UPrimitiveComponent& Primitive)
	{
		const auto& Data = Primitive.GetCustomPrimitiveData().Data;
		return Data.IsValidIndex(Alpha)
			? Colour(FLinearColor(Data[First], Data[First + 1], Data[First + 2], Data[Alpha])) : TEXT("missing");
	}

	void SampleActor(const AActor& Actor, const UPrimitiveComponent& Primitive, const FString& Label,
		const int32 Owner, const FRTSMatchSlots& Slots, FRow Row)
	{
		Row(TEXT("SlotPaint_") + Label, Colour(Slots.Paint(Owner)), Read(Primitive));
		Row(TEXT("SlotIcon_") + Label, Colour(Slots.Icon(Owner)),
			Colour(FRTSMinimapIconHelpers::OwnerTint(&Actor, FLinearColor::Black)));
	}

	void Relations(const int32 From, const int32 To, FRow Row)
	{
		const FString Label = FString::Printf(TEXT("SlotPair_%d_%d"), From, To);
		const bool bNeutral = From == 0 || To == 0;
		const bool bEnemy = (From == FRTSMatchSlots::Soviet) != (To == FRTSMatchSlots::Soviet);
		const FString Expected = bNeutral ? TEXT("00") : (bEnemy ? TEXT("10") : TEXT("01"));
		Row(Label, Expected, FString::Printf(TEXT("%d%d"), int32(FRTSPlayers::AreHostile(From, To)),
			int32(FRTSPlayers::AreAllied(From, To))));
	}

	void Trace(UWorld& World, const int32 Shooter, const int32 Target, const bool bExpectHit, FRow Row)
	{
		const FVector Center(0, 0, 50000);
		const FVector Offset(100, 0, 0);
		constexpr double Radius = 20;
		auto* const Box = NewObject<UBoxComponent>(World.GetWorldSettings());
		Box->InitBoxExtent(FVector(Radius));
		Box->SetWorldLocation(Center);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Box->SetCollisionObjectType(FRTSPlayerCollision::GetOwnerObjectChannel(Target));
		Box->SetCollisionResponseToAllChannels(ECR_Ignore);
		FRTSPlayerCollision::SetWeaponHitResponses(Box, Target);
		Box->RegisterComponentWithWorld(&World);
		FCollisionQueryParams Params;
		FRTSPlayerCollision::ApplyWeaponIgnoreMask(Params, Shooter);
		FHitResult Hit;
		const auto Channel = FRTSPlayerCollision::GetWeaponTraceChannel(Shooter);
		FHitResult Unfiltered;
		const bool bPresent = World.LineTraceSingleByChannel(Unfiltered, Center - Offset, Center + Offset, Channel)
			&& Unfiltered.GetComponent() == Box;
		const bool bHit = World.LineTraceSingleByChannel(Hit, Center - Offset, Center + Offset, Channel, Params);
		const FString Result = not bPresent || (bHit && Hit.GetComponent() != Box)
			? TEXT("wrong_body") : LexToString(int32(bHit));
		Box->DestroyComponent();
		Row(FString::Printf(TEXT("SlotTrace_%d_%d"), Shooter, Target), LexToString(int32(bExpectHit)), Result);
	}
}

ARTSSlotCapture::ARTSSlotCapture()
{
	SupplyPointSettings.InitialOwningPlayer = SupplyPointConstants::NeutralOwner;
	SupplyPointSettings.bRunsSupplies = false;
	auto* const Flag = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Flag"));
	Flag->SetupAttachment(GetRootComponent());
	Flag->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

bool FRTSSlotSmoke::IsGeneratedCapture(const AActor& Actor)
{
#if RTS_WITH_MAP_TESTS
	return Actor.IsA<ARTSSlotCapture>() && Actor.GetFName() == FName(RTSSlotSmoke::CaptureName)
		&& Actor.IsInPersistentLevel() && URTSPlayerStatesSubsystem::Match(Actor.GetWorld());
#else
	return false;
#endif
}

void FRTSSlotSmoke::SupplyFixture(UWorld& World)
{
#if RTS_WITH_MAP_TESTS
	if (M_Points != 0)
	{
		return;
	}
	FActorSpawnParameters Parameters;
	Parameters.Name = FName(RTSSlotSmoke::CaptureName);
	Parameters.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Required_ErrorAndReturnNull;
	Parameters.OverrideLevel = World.PersistentLevel;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector IsolatedSite(0, 0, 30000);
	auto* const Point = World.SpawnActor<ARTSSlotCapture>(IsolatedSite, FRotator::ZeroRotator, Parameters);
	if (IsValid(Point) && IsGeneratedCapture(*Point))
	{
		M_Point = Point;
		++M_Points;
	}
#endif
}

void FRTSSlotSmoke::Observe(AActor& Actor)
{
	if (auto* const Point = Cast<ASupplyPoint>(&Actor); Point && Point->ActorHasTag(TEXT("S3Capture")))
	{
		M_Point = Point;
		++M_Points;
	}
}

namespace RTSMatchRegistration
{
	bool AwaitingPaint(const UMeshComponent& Mesh);
}

void FRTSSlotSmoke::Family(UWorld& World, UClass* FamilyClass, const FString& Name, const uint8 Owner)
{
	// Native objects only. Never run AI, BP setup or unit registration on the guest.
	auto* const Actor = NewObject<AActor>(World.PersistentLevel, FamilyClass, NAME_None, RF_Transient);
	auto* const Mesh = NewObject<UStaticMeshComponent>(Actor);
	Actor->AddInstanceComponent(Mesh);
	auto* Component = Actor->FindComponentByClass<URTSComponent>();
	if (not Component)
	{
		Component = NewObject<URTSComponent>(Actor);
		Actor->AddInstanceComponent(Component);
	}
	Component->SetOwningPlayerRuntime(RTSPlayers::NeutralOwner);
	Component->SetOwningPlayerRuntime(Owner);
	auto& Probe = M_Probes.AddDefaulted_GetRef();
	Probe.Actor.Reset(Actor);
	Probe.Mesh = Mesh;
	Probe.Label = Name + TEXT("_") + LexToString(int32(Owner));
	Probe.Owner = Owner;
}

void FRTSSlotSmoke::Sample(UWorld& World, FRow Row)
{
	using namespace RTSSlotSmoke;
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(&World);
	if (not Slots)
	{
		return;
	}
	Row(TEXT("SlotDigest"), Slots->Digest(), Slots->Digest());
	Row(TEXT("SlotViewer"), LexToString(int32(Slots->Viewer())), LexToString(FRTSPlayerStates::GetLocalPlayer(&World)));
	Row(TEXT("SlotActive"), TEXT("7"), LexToString(int32(FRTSPlayers::GetActivePlayersMask())));
	Row(TEXT("SlotHuman"), TEXT("3"), LexToString(int32(FRTSPlayers::CaptureRoles().Human)));
	Row(TEXT("SlotPoints"), TEXT("1"), LexToString(M_Points));
	if (World.GetNetMode() != NM_Client)
	{
		const auto* const Grid = World.GetSubsystem<URTSHostVisibilitySubsystem>();
		Row(TEXT("SlotGrid"), TEXT("3"), LexToString(Grid && Grid->GetIsActive() ? int32(Grid->GetHumanPlayersMask()) : 0));
	}
	for (int32 From = 0; From <= FRTSMatchSlots::Soviet; ++From)
	{
		for (int32 To = 0; To <= FRTSMatchSlots::Soviet; ++To)
		{
			Relations(From, To, Row);
		}
	}
	Trace(World, 2, 3, true, Row);
	Trace(World, 3, 2, true, Row);
	Trace(World, 1, 2, false, Row);
	Trace(World, 2, 1, false, Row);
	Trace(World, 2, 0, true, Row);
	for (uint8 Owner = FRTSMatchSlots::Host; Owner <= FRTSMatchSlots::Soviet; ++Owner)
	{
		Family(World, ATankMaster::StaticClass(), TEXT("Hull"), Owner);
		Family(World, ASquadUnit::StaticClass(), TEXT("Infantry"), Owner);
		Family(World, ATeamWeapon::StaticClass(), TEXT("Weapon"), Owner);
		Family(World, ABuildingExpansion::StaticClass(), TEXT("Building"), Owner);
	}
}

namespace RTSSlotSmoke
{
	// Inspect production meshes and their material inputs without calling any refresh or paint helper.
	bool Painted(const AActor& Actor, const FString& Expected, int32& Count)
	{
		TInlineComponentArray<UMeshComponent*> Meshes(&Actor);
		for (const auto* const Mesh : Meshes)
		{
			if (not IsValid(Mesh) || not Mesh->IsRegistered() || not Mesh->GetNumMaterials()
				|| (not Mesh->IsA<UStaticMeshComponent>() && not Mesh->IsA<USkeletalMeshComponent>()))
			{
				continue;
			}
			if (not Mesh->GetMaterial(0) || Read(*Mesh) != Expected)
			{
				return false;
			}
			++Count;
		}
		return true;
	}

	bool ChildrenPainted(const AActor& Actor, const FString& Expected)
	{
		TArray<AActor*> Children;
		Actor.GetAllChildActors(Children, true);
		int32 Materials = 0;
		for (const auto* const Child : Children)
		{
			if (not IsValid(Child) || not Painted(*Child, Expected, Materials))
			{
				return false;
			}
		}
		return Materials > 0;
	}

	bool LiveSoldier(UWorld& World, const FString& Expected)
	{
		const bool bClient = World.GetNetMode() == NM_Client;
		for (TActorIterator<ASquadUnit> It(&World); It; ++It)
		{
			if (It->GetIsHostDrivenPuppet() != bClient || It->IsNetStartupActor()
				|| FRTSPlayers::GetOwningPlayerOfActor(*It) != FRTSMatchSlots::Guest)
			{
				continue;
			}
			int32 Materials = 0;
			return Painted(**It, Expected, Materials) && Materials > 0;
		}
		return false;
	}

	bool Glass(UWorld& World, URTSComponent& RealUnit, const FRTSMatchSlots& Slots)
	{
		auto* const Widget = CreateWidget<UW_TacticalUnitIconCorners>(&World, UW_TacticalUnitIconCorners::StaticClass());
		FTacticalUnitIconSettings Settings;
		Settings.IconTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		if (not Widget || not Settings.IconTexture)
		{
			return false;
		}
		Widget->SetTacticalIcons(Settings, Settings);
		Widget->BindMatchUnit(&RealUnit);
		if (not Widget->HasMatchLight(Slots.Icon(FRTSMatchSlots::Guest)))
		{
			return false;
		}
		// Recycle the same pair, then deliver an ownership signal without touching a live unit.
		auto* const Actor = NewObject<AActor>(World.PersistentLevel, AActor::StaticClass(), NAME_None, RF_Transient);
		auto* const Source = NewObject<URTSComponent>(Actor);
		Actor->AddInstanceComponent(Source);
		Source->SetOwningPlayerRuntime(FRTSMatchSlots::Host);
		Widget->BindMatchUnit(Source);
		const bool bHost = Widget->HasMatchLight(Slots.Icon(FRTSMatchSlots::Host));
		Source->SetOwningPlayerRuntime(FRTSMatchSlots::Soviet);
		Source->OnOwningPlayerChanged.Broadcast(FRTSMatchSlots::Host, FRTSMatchSlots::Soviet);
		const bool bEnemy = Widget->HasMatchLight(Slots.Icon(FRTSMatchSlots::Soviet));
		Widget->ClearTacticalIcons();
		return bHost && bEnemy && not Source->OnOwningPlayerChanged.IsBound();
	}

	void Live(UWorld& World, FRow Row)
	{
		const auto* const Slots = URTSPlayerStatesSubsystem::Match(&World);
		if (not Slots)
		{
			return;
		}
		const FString Expected = Colour(Slots->Paint(FRTSMatchSlots::Guest));
		Row(TEXT("SlotLiveSoldier"), TEXT("1"), LexToString(int32(LiveSoldier(World, Expected))));
		for (TActorIterator<ATankMaster> It(&World); It; ++It)
		{
			if (It->GetClass()->GetFName() != FName(TEXT("Rus_Vehicle_T3476_C")) || It->IsNetStartupActor()
				|| not It->GetIsReplicated() || It->HasAuthority() == (World.GetNetMode() == NM_Client))
			{
				continue;
			}
			auto* const Unit = It->FindComponentByClass<URTSComponent>();
			const bool bGuest = Unit && Unit->GetOwningPlayer() == FRTSMatchSlots::Guest;
			int32 Materials = 0;
			const bool bHull = bGuest && Painted(**It, Expected, Materials) && Materials > 0;
			Row(TEXT("SlotLiveHull"), TEXT("1"), LexToString(int32(bHull)));
			Row(TEXT("SlotLiveChildren"), TEXT("1"), LexToString(int32(ChildrenPainted(**It, Expected))));
			Row(TEXT("SlotGlass"), TEXT("1"), LexToString(int32(bGuest && Glass(World, *Unit, *Slots))));
			return;
		}
	}
}

void FRTSSlotSmoke::Step(UWorld& World, FRow Row)
{
	using namespace RTSSlotSmoke;
	if (not bM_Sampled)
	{
		bM_Sampled = true;
		SupplyFixture(World);
		Sample(World, Row);
		M_NextCapture = World.GetTimeSeconds() + CaptureSpacing;
	}
	if (not M_Probes.IsEmpty())
	{
		const auto* Table = URTSPlayerStatesSubsystem::Match(&World);
		const auto& Probe = M_Probes.Last();
		const auto* Part = Probe.Mesh.Get();
		if (Table && Part && not RTSMatchRegistration::AwaitingPaint(*Part))
		{
			SampleActor(*Probe.Actor.Get(), *Part, Probe.Label, Probe.Owner, *Table, Row);
			M_Probes.Pop(EAllowShrinking::No);
		}
	}
	constexpr double LiveSampleSeconds = 16.0;
	if (not bM_LiveSampled && World.GetTimeSeconds() >= LiveSampleSeconds)
	{
		bM_LiveSampled = true;
		FString Scenario;
		FParse::Value(FCommandLine::Get(), TEXT("M3Case="), Scenario);
		if (Scenario == TEXT("Slots"))
		{
			Live(World, Row);
		}
	}
	auto* const Point = M_Point.Get();
	if (not Point || M_Transfer >= int32(UE_ARRAY_COUNT(Owners)) || World.GetTimeSeconds() < M_NextCapture)
	{
		return;
	}
	const int32 Owner = Owners[M_Transfer];
	if (World.GetNetMode() != NM_Client && not bM_Capturing)
	{
		bM_Capturing = true;
		Point->ForceCaptureByPlayer(uint8(Owner));
	}
	if (not IsValid(Point) || Point->GetOwningPlayer() != Owner)
	{
		return;
	}
	const auto* const Mesh = Point->FindComponentByClass<UMeshComponent>();
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(&World);
	if (Mesh && RTSMatchRegistration::AwaitingPaint(*Mesh))
	{
		return;
	}
	bM_Capturing = false;
	if (Mesh && Slots)
	{
		SampleActor(*Point, *Mesh, FString::Printf(TEXT("Capture_%d"), Owner), Owner, *Slots, Row);
	}
	++M_Transfer;
	M_NextCapture = World.GetNetMode() == NM_Client ? 0 : World.GetTimeSeconds() + CaptureSpacing;
}
