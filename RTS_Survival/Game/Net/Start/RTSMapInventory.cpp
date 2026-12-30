#include "RTSMapInventory.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Game/Coop/Map/CoopBerlinBindings.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisInventory.h"
#include "RTS_Survival/SupplyPoints/SupplyPointDeveloperSettings.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "Engine/AssetManager.h"
#include "Engine/LevelStreaming.h"
#include "Engine/StreamableManager.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "IO/IoDispatcher.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostWorld.h"
#include "RTS_Survival/Procedural/LandscapeDivider/RTSLandscapeDivider.h"

namespace RTSInventory
{
	// Two machines that refuse each other's setup can be compared line by line with this test switch.
	static void Trace(const FString& Part, const FString& Value)
	{
#if RTS_WITH_MAP_TESTS
		static const bool bTrace = FParse::Param(FCommandLine::Get(), TEXT("RTSStartTrace"));
		if (bTrace)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_START_PART %s=%s"), *Part, *Value);
		}
#endif
	}

	bool Streaming(const UWorld& World)
	{
		for (const ULevelStreaming* const Level : World.GetStreamingLevels())
		{
			if (Level && (Level->IsStreamingStatePending() || (Level->ShouldBeVisible() && not Level->IsLevelVisible())))
			{
				return true;
			}
		}
		return false;
	}

	uint64 ExportBytes(const UPackage& Package)
	{
		const auto Id = Package.GetPackageId().IsValid() ? Package.GetPackageId() : FPackageId::FromName(Package.GetFName());
		if (not Id.IsValid() || not FIoDispatcher::IsInitialized())
		{
			return 0;
		}
		auto Size = FIoDispatcher::Get().GetSizeForChunk(CreateIoChunkId(Id.Value(), 0, EIoChunkType::ExportBundleData));
		return Size.IsOk() ? Size.ValueOrDie() : 0;
	}

	FString Revision(UPackage& Package)
	{
#if WITH_EDITORONLY_DATA
		const FIoHash Saved = Package.GetSavedHash();
		if (not Saved.IsZero())
		{
			return BytesToHex(Saved.GetBytes(), sizeof(FIoHash));
		}
#endif
		// Native classes share the executable build. Cooked assets can also have an IoStore export bundle.
		return Package.GetName() + TEXT("/") + LexToString(ExportBytes(Package));
	}

	FString CookedIdentity(const FString& Build, const FString& Map, const uint64 Size)
	{
		FRTSStartWire Content;
		Content.PutText(Build);
		Content.PutText(Map);
		Content.Put(Size, 8);
		return Size ? Content.Digest() : FString();
	}

	FString MapHash(UWorld& World, const FString& Map)
	{
		const FString Build = FApp::GetBuildVersion();
		const uint64 Size = ExportBytes(*World.GetOutermost());
		if (Size)
		{
			return CookedIdentity(Build, Map, Size);
		}
		FString Filename;
		TArray<uint8> Bytes;
		if (not FPackageName::DoesPackageExist(Map, &Filename) || not FFileHelper::LoadFileToArray(Bytes, *Filename)
			|| Bytes.IsEmpty())
		{
			return {};
		}
		FRTSStartWire Content;
		Content.PutText(Build);
		Content.PutText(Map);
		Content.PutText(FRTSStartWire::Hash(Bytes));
		return Content.Digest();
	}
}

void FRTSMapInventory::Reset()
{
	if (M_Load && not M_Load->HasLoadCompleted())
	{
		M_Load->CancelHandle();
	}
	if (M_StartupLoad && not M_StartupLoad->HasLoadCompleted())
	{
		M_StartupLoad->CancelHandle();
	}
	*this = FRTSMapInventory();
}

void FRTSMapInventory::Include(const FString& Path)
{
	if (Path.IsEmpty() || M_Known.Contains(Path) || Failure.Failed())
	{
		return;
	}
	if (M_Known.Num() >= RTSStart::MaxClasses || FTCHARToUTF8(*Path).Length() > FRTSNetWorldRecordWire::MaxClassPathBytes)
	{
		Failure = {TEXT("ManifestLimit"), TEXT("bounded"), Path.Left(200)};
		return;
	}
	M_Known.Add(Path);
	M_Pending.Emplace(Path);
}

void FRTSMapInventory::Scan(const UObject& Object)
{
	for (FPropertyValueIterator It(FSoftClassProperty::StaticClass(), Object.GetClass(), &Object); It; ++It)
	{
		const auto& Pair = *It;
		if (Pair.Key->HasAnyPropertyFlags(CPF_Transient | CPF_EditorOnly | CPF_Deprecated))
		{
			continue;
		}
		const auto* const Property = CastFieldChecked<FSoftClassProperty>(Pair.Key);
		const FSoftObjectPath Path = Property->GetPropertyValue(Pair.Value).ToSoftObjectPath();
		if (not Path.IsNull())
		{
			Include(Path.ToString());
		}
	}
}

bool FRTSMapInventory::GetUsesCustomCoop(const UWorld& World)
{
	const FRTSCoopMatchSetup* const Setup = URTSLobbyService::Frozen(&World);
	return Setup && World.URL.HasOption(TEXT("RTSCoop"))
		&& (Setup->Shared.Map == ERTSCoopMap::Custom || Setup->Shared.Map == ERTSCoopMap::Paris);
}

void FRTSMapInventory::IncludeCustomMap(const FRTSCoopMatchSetup* Frozen)
{
	const FRTSCoopCustomMapSource& Source = FRTSCoopCustomMapSource::Get();
	if (not Frozen || Frozen->Shared.Map != ERTSCoopMap::Custom || not Source.ListClasses)
	{
		return;
	}
	for (const FString& Path : Source.ListClasses(Frozen->Shared.Custom))
	{
		Include(Path);
	}
}

void FRTSMapInventory::IncludeParis(const UWorld& World, const FRTSCoopMatchSetup* Frozen)
{
	if (not Frozen || Frozen->Shared.Map != ERTSCoopMap::Paris)
	{
		return;
	}
	const FString Loaded = UWorld::RemovePIEPrefix(World.GetOutermost()->GetName());
	if (Loaded != Frozen->Shared.Package())
	{
		Failure = {TEXT("ParisMap"), Frozen->Shared.Package(), Loaded};
		return;
	}
	for (const FString& Path : CoopParisInventory::ListClasses())
	{
		Include(Path);
	}
}

void FRTSMapInventory::Discover(UWorld& World)
{
	bM_Discovered = true;
	if (World.URL.HasOption(TEXT("RTSCoop")))
	{
		// Supply dispatch must never be the first synchronous load of a faction truck.
		Scan(*GetDefault<USupplyPointDeveloperSettings>());
#if RTS_WITH_MAP_TESTS
		if (FParse::Param(FCommandLine::Get(), TEXT("NetSmokeCoopLoad")))
		{
			Include(TEXT("/Game/RTS_Survival/Maps/Skirmish/SK_Domruine/BP_DOM_SkirmishAI.BP_DOM_SkirmishAI_C"));
		}
#endif
		const auto* Frozen = URTSLobbyService::Frozen(&World);
		if (Frozen && Frozen->Legal() && Frozen->Shared.Map == ERTSCoopMap::Berlin)
		{
			if (UWorld::RemovePIEPrefix(World.GetOutermost()->GetName()) != Frozen->Shared.Package())
			{
				Failure = {TEXT("BerlinMap"), Frozen->Shared.Package(), World.GetOutermost()->GetName()};
				return;
			}
			Berlin = MakeShared<FCoopBerlinGate>();
		}
		IncludeCustomMap(Frozen);
		IncludeParis(World, Frozen);
	}
	PrepareStartupAssets(World);
	// S1 provider for both armies. Its authored training and construction tables are available on the CDO.
	Include(TEXT("/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner.RTS_BP_RTSAsyncSpawner_C"));
	if (FParse::Param(FCommandLine::Get(), TEXT("NetSmokeDrivePools")))
	{
		Include(TEXT("/Game/RTS_Survival/Blueprints/Environment/RadixitePools/BP_RadixitePool_Siedetopf.BP_RadixitePool_Siedetopf_C"));
	}
	Include(World.GetGameState()->GetClass()->GetPathName());
	Scan(*World.GetGameState());
	for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
	{
		const AActor& Actor = **Iterator;
		if (not Actor.IsNetStartupActor())
		{
			continue;
		}
		FRTS_TeamColor::WatchCapture(**Iterator);
		if (const auto* const Divider = Cast<ARTSLandscapeDivider>(&Actor))
		{
			Seed = Divider->GetMapSeed();
		}
		if (not Actor.GetClass()->HasAnyClassFlags(CLASS_Native))
		{
			Include(Actor.GetClass()->GetPathName());
		}
		Scan(Actor);
		TInlineComponentArray<UActorComponent*> Components(&Actor);
		for (const UActorComponent* const Component : Components)
		{
			Scan(*Component);
		}
	}
}

bool FRTSMapInventory::Resolve()
{
	if (M_Load && not M_Load->HasLoadCompleted())
	{
		return false;
	}
	if (M_Load)
	{
		M_Resident.Add(MoveTemp(M_Load));
		TArray<FSoftObjectPath> Batch;
		Swap(Batch, M_Pending);
		for (const FSoftObjectPath& Path : Batch)
		{
			UClass* const Class = Cast<UClass>(Path.ResolveObject());
			if (not Class)
			{
				Failure = {TEXT("MissingClass"), TEXT("loaded"), Path.ToString()};
				return false;
			}
			Scan(*Class->GetDefaultObject());
		}
	}
	if (M_Pending.IsEmpty())
	{
		return not Failure.Failed();
	}
	M_Load = UAssetManager::GetStreamableManager().RequestAsyncLoad(M_Pending, FStreamableDelegate());
	if (not M_Load)
	{
		Failure = {TEXT("MissingClass"), TEXT("loadable"), M_Pending[0].ToString()};
	}
	return false;
}

void FRTSMapInventory::Poll(UWorld& World, FRTSNetMapIds& Table, FRTSReadyReport& Report)
{
	if (bComplete || Failure.Failed() || not IsValid(World.GetGameState()) || RTSInventory::Streaming(World))
	{
		return;
	}
	if (not bM_Discovered)
	{
		Discover(World);
	}
	if (Berlin && not Berlin->Poll(World))
	{
		if (not Berlin->Error.IsEmpty())
		{
			Failure = {TEXT("BerlinContent"), TEXT("validated"), Berlin->Error};
		}
		return;
	}
	if (Resolve() && StartupAssetsReady())
	{
		Finish(World, Table, Report);
	}
}

void FRTSMapInventory::Finish(UWorld& World, FRTSNetMapIds& Table, FRTSReadyReport& Report)
{
	Report.Map = UWorld::RemovePIEPrefix(World.GetOutermost()->GetName());
	Report.PackageHash = RTSInventory::MapHash(World, Report.Map);
	if (Report.PackageHash.IsEmpty())
	{
		Failure = {TEXT("Package"), TEXT("readable"), Report.Map};
		return;
	}
	TArray<FString> Keys;
	const FString Invalid = Table.Freeze(World, Seed, Keys);
	if (not Invalid.IsEmpty())
	{
		Failure = {TEXT("MapKey"), TEXT("unique"), Invalid};
		return;
	}
	FRTSStartWire Setup;
	Setup.Put(Seed);
	Setup.PutText(Report.PackageHash);
	// The resolved inventory includes placed actors and training classes discovered through the spawner.
	bool bMergeExpected = false;
#if RTS_WITH_MAP_TESTS
	FString MergePass;
	bMergeExpected = FParse::Value(FCommandLine::Get(), TEXT("PDMergePass="), MergePass)
		|| FParse::Param(FCommandLine::Get(), TEXT("PDUnitsWatch"));
#endif
	for (const FString& Path : M_Known)
	{
		const auto* Class = Cast<UClass>(FSoftObjectPath(Path).ResolveObject());
		if (Class && (Class->IsChildOf(APDCrawlerSquad::StaticClass()) || Class->IsChildOf(APDRam::StaticClass())
			|| Class->IsChildOf(APDQuillWalker::StaticClass())))
		{
			bMergeExpected = true;
			break;
		}
	}
	if (bMergeExpected)
	{
		const uint32 MergeDigest = PDMerge::CatalogDigest(World);
		if (not MergeDigest)
		{
			UE_LOG(LogTemp, Error, TEXT("PDMerge required by this match. Cannot start without a valid DT_PDMerge."));
			Failure = {TEXT("PDMerge"), TEXT("DT_PDMerge"), TEXT("unavailable")};
			return;
		}
		Setup.Put(MergeDigest);
		RTSInventory::Trace(TEXT("PDMerge"), FString::Printf(TEXT("%08X"), MergeDigest));
	}
	if (World.URL.HasOption(TEXT("RTSCoop")))
	{
		const auto* const Frozen = URTSLobbyService::Frozen(&World);
		if (not Frozen || not Frozen->Legal() || uint32(Frozen->bEvents) != Report.Events)
		{
			Failure = {TEXT("Setup"), TEXT("cached"), TEXT("invalid")};
			return;
		}
		Setup.PutText(Frozen->Hash());
		RTSInventory::Trace(TEXT("lobby"), Frozen->Hash());
		if (Berlin)
		{
			Setup.PutText(Berlin->Digest);
			RTSInventory::Trace(TEXT("berlin"), Berlin->Digest);
			for (const FString& Name : Berlin->Packages)
			{
				UPackage* Package = FindPackage(nullptr, *Name);
				if (not Package)
				{
					Failure = {TEXT("BerlinPackage"), TEXT("resident"), Name};
					return;
				}
				Setup.PutText(RTSInventory::Revision(*Package));
				RTSInventory::Trace(Name, RTSInventory::Revision(*Package));
			}
		}

	}
	FRTSNetMapIds::SortAndHash(Keys);
	for (const FString& Key : Keys)
	{
		Setup.PutText(Key);
	}
	Classes = M_Known.Array();
	FRTSNetMapIds::SortAndHash(Classes);
	FRTSStartWire Manifest;
	for (const FString& Path : Classes)
	{
		Manifest.PutText(Path);
		const auto* const Class = Cast<UClass>(FSoftObjectPath(Path).ResolveObject());
		if (not Class || Manifest.Data.Num() > RTSStart::MaxManifest)
		{
			Failure = {TEXT("Manifest"), TEXT("resident"), Path};
			return;
		}
		Setup.PutText(RTSInventory::Revision(*Class->GetOutermost()));
		RTSInventory::Trace(Path, RTSInventory::Revision(*Class->GetOutermost()));
	}
	Report.MapCount = Table.Count;
	Report.Checksum = Table.Checksum;
	Report.Classes = Report.Loaded = Classes.Num();
	Report.ManifestHash = Manifest.Digest();
	Report.SetupHash = Setup.Digest();
	bComplete = true;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSCookedIdentityTest, "RTS.Net.Start.CookedIdentity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRTSCookedIdentityTest::RunTest(const FString&)
{
	using namespace RTSInventory;
	const FString Hash = CookedIdentity(TEXT("build"), TEXT("/Game/Test"), 42);
	TestTrue(TEXT("missing bundle"), CookedIdentity(TEXT("build"), TEXT("/Game/Test"), 0).IsEmpty());
	TestEqual(TEXT("same install"), Hash, CookedIdentity(TEXT("build"), TEXT("/Game/Test"), 42));
	TestNotEqual(TEXT("build"), Hash, CookedIdentity(TEXT("next"), TEXT("/Game/Test"), 42));
	TestNotEqual(TEXT("map"), Hash, CookedIdentity(TEXT("build"), TEXT("/Game/Other"), 42));
	TestNotEqual(TEXT("bundle"), Hash, CookedIdentity(TEXT("build"), TEXT("/Game/Test"), 43));
	return true;
}
#endif
