#include "CoopBerlinHud.h"

#include "CoopHudOverlay.h"
#include "../Effects/CoopAttackMarker.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/UnitGroupMiniMapMarker.h"
#include "../../Map/CoopBerlinBindings.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopEnemyBridge.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h"
#include "RTS_Survival/GameUI/Portrait/PortraitWidget/W_Portrait.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "../Films/CoopBerlinSpeech.h"
#include "Sound/SoundBase.h"

namespace CoopHudMedia
{
	using R = FCoopRow;
	using EIcon = EMinimapIconType;
	constexpr uint32 PingBit = 1u << 31;
	constexpr float Milliseconds = 1000.f;
	constexpr uint32 Voice = 1;
	constexpr uint32 Ping = 2;

	template<typename EnumType>
	EnumType ResolveName(const FName Name, const EnumType Fallback)
	{
		if (Name.IsNone())
		{
			return Fallback;
		}
		const int64 Value = StaticEnum<EnumType>()->GetValueByName(Name);
		return Value > 0 && Value < StaticEnum<EnumType>()->GetMaxEnumValue() ? EnumType(Value) : Fallback;
	}

	bool Locate(const R& Row, UWorld& World, FVector& Location)
	{
		const auto& Fields = Row.Fields;
		if (not Fields[R::Policy])
		{
			Location = FVector(int32(Fields[R::X]), int32(Fields[R::Y]), 0);
			return true;
		}
		constexpr uint32 HighShift = 32;
		const uint64 Address = Fields[R::AddressLow] | (uint64(Fields[R::AddressHigh]) << HighShift);
		const auto* Match = FRTSMatchStart::Find(&World);
		const auto* Actor = CoopBindings::ResolveSubject(Match, Address);
		if (not IsValid(Actor) || not FRTSVisionBindings::Eligible(Actor))
		{
			return false;
		}
		Location = Actor->GetActorLocation();
		return true;
	}

	void Draw(AFowManager& Fog, UCoopHudOverlay& Overlay, TMap<uint32, FCoopHudIcon>& Icons,
		const uint32 Id, const FVector& Location, const EIcon Type)
	{
		auto* Existing = Icons.Find(Id);
		if (Existing && Existing->Type == Type)
		{
			if (not Existing->Location.Equals(Location))
			{
				Existing->Location = Location;
				Fog.SetCustomMiniMapIconTransform(Existing->Name, Location, FRotator::ZeroRotator);
				Overlay.MoveIcon(Id, Location);
			}
			return;
		}
		if (Existing)
		{
			Fog.RemoveCustomMiniMapIcon(Existing->Name);
			Overlay.RemoveIcon(Id);
			Icons.Remove(Id);
		}
		const FName NameId(*FString::Printf(TEXT("CoopBerlin_%u"), Id));
		TArray<FRTSMinimapIconBrushData> Brushes;
		Fog.AppendCustomMiniMapIconBrushData(Brushes);
		const auto* Brush = Brushes.FindByPredicate([Type](const FRTSMinimapIconBrushData& Entry)
		{
			return Entry.M_IconType == Type;
		});
		if (Brush)
		{
			const FName Added = Fog.AddCustomMiniMapIcon(NameId, Type, Location, FRotator::ZeroRotator, {});
			if (not Added.IsNone())
			{
				Icons.Add(Id, FCoopHudIcon{Added, Location, Type});
				Overlay.SetIcon(Id, Location, Brush->M_Texture.Get());
			}
		}
	}

	bool IsGroup(const uint32 Id)
	{
		return FCoopPatrolMarker::IsGroup(Id) || FCoopAttackMarkers::IsGroup(Id);
	}

	void LogGroup(const UObject& Context, const R& Row)
	{
#if RTS_WITH_MAP_TESTS
		if (FParse::Param(FCommandLine::Get(), TEXT("CoopBerlinCheck")))
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_GROUP side=%s id=%u icon=%u x=%d y=%d"),
				Context.GetWorld()->GetNetMode() == NM_Client ? TEXT("guest") : TEXT("host"), Row.Id,
				FCoopAttackMarkers::IsGroup(Row.Id) ? Row.Fields[R::Icon] : 0,
				int32(Row.Fields[R::X]), int32(Row.Fields[R::Y]));
		}
#endif
	}

	void DrawGroup(AFowManager& Fog, TMap<uint32, FCoopHudIcon>& Icons, const R& Row, const FVector& Location)
	{
		// Patrol rows carry their stage in the icon field and always use the wave art.
		const auto Art = FCoopGroupArt::Of(FCoopAttackMarkers::IsGroup(Row.Id)
			? Row.Fields[R::Icon] : uint32(ECoopGroupIcon::Wave));
		const float Heading = FRotator::DecompressAxisFromShort(uint16(Row.Fields[R::Label]));
		auto* Existing = Icons.Find(Row.Id);
		if (Existing && Existing->Type != Art.Badge)
		{
			// A returning viewer can miss the removal between two columns that used the same slot.
			RTSUnitGroupMiniMapMarker::RemoveIcons(&Fog, Existing->Name);
			Icons.Remove(Row.Id);
			Existing = nullptr;
		}
		if (Existing)
		{
			if (Existing->Location.Equals(Location) && Existing->Heading == Heading)
			{
				return;
			}
			Existing->Location = Location;
			Existing->Heading = Heading;
			RTSUnitGroupMiniMapMarker::MoveIcons(&Fog, Existing->Name, Location, Heading);
			return;
		}
		const FName Name(*FString::Printf(TEXT("CoopBerlin_Group_%u"), Row.Id));
		RTSUnitGroupMiniMapMarker::AddIcons(&Fog, Name, Location, Heading, Art.Heading, Art.Badge);
		Icons.Add(Row.Id, FCoopHudIcon{Name, Location, Art.Badge, Heading});
		LogGroup(Fog, Row);
	}

	void PlayVoice(ACPPController& Viewer, const FName Speaker, USoundBase& Audio)
	{
		auto* Portraits = Viewer.GetPlayerPortraitManager();
		const auto Portrait = ResolveName(Speaker, ERTSPortraitTypes::None);
		if (Portrait != ERTSPortraitTypes::None && IsValid(Portraits))
		{
			Portraits->PlayPortrait(Portrait, &Audio);
			return;
		}
		Viewer.PlayCustomAnnouncerVoiceLine(&Audio, true);
	}

	// Sound cues have no single playback wave. Match the actual queued sound on the local controller.
	bool PlayingOnViewer(const ACPPController& Viewer, const USoundBase* Audio)
	{
		if (not IsValid(Audio))
		{
			return false;
		}
		TInlineComponentArray<UAudioComponent*> Components;
		Viewer.GetComponents(Components);
		return Components.ContainsByPredicate([Audio](UAudioComponent* Component)
		{
			return IsValid(Component) && Component->IsPlaying() && Component->GetSound() == Audio;
		});
	}

	bool HasTranscript(ACPPController& Viewer)
	{
		auto* Portraits = Viewer.GetPlayerPortraitManager();
		auto* Widget = IsValid(Portraits) && Portraits->GetIsPortraitPlaying()
			? Portraits->GetActivePortraitWidget() : nullptr;
		return IsValid(Widget) && not Widget->GetShownSubtitleText().IsEmpty();
	}
}

void UCoopBerlinHud::RemoveMarker(AFowManager& Fog, const uint32 Id, const FName Name)
{
	if (CoopHudMedia::IsGroup(Id))
	{
		RTSUnitGroupMiniMapMarker::RemoveIcons(&Fog, Name);
		return;
	}
	Fog.RemoveCustomMiniMapIcon(Name);
}

void UCoopBerlinHud::PresentMarkers(ACPPController& Viewer, const uint32 Stamp)
{
	using namespace CoopHudMedia;
	auto* Fog = Viewer.GetFowManager();
	if (not IsValid(Fog))
	{
		return;
	}
	TSet<uint32> Visible;
	for (const auto& Pair : M_Model.Markers)
	{
		FVector Location;
		if (not Locate(Pair.Value, *GetWorld(), Location))
		{
			continue;
		}
		if (IsGroup(Pair.Key))
		{
			DrawGroup(*Fog, M_Icons, Pair.Value, Location);
			Visible.Add(Pair.Key);
			continue;
		}
		const auto& Fields = Pair.Value.Fields;
		const auto* Entry = M_Catalogue->Entries.Find(Fields[R::Icon]);
		const auto Fallback = Fields[R::Policy] ? EIcon::AttackTarget : EIcon::Objective;
		const auto Type = Entry ? ResolveName(Entry->Icon, Fallback) : Fallback;
		Draw(*Fog, *M_Overlay, M_Icons, Pair.Key, Location, Type);
		Visible.Add(Pair.Key);
	}
	for (auto It = M_PingExpiry.CreateIterator(); It; ++It)
	{
		if (It.Value() <= Stamp)
		{
			It.RemoveCurrent();
			continue;
		}
		Visible.Add(It.Key());
	}
	for (auto It = M_Icons.CreateIterator(); It; ++It)
	{
		if (Visible.Contains(It.Key()))
		{
			continue;
		}
		RemoveMarker(*Fog, It.Key(), It.Value().Name);
		M_Overlay->RemoveIcon(It.Key());
		It.RemoveCurrent();
	}
}

void UCoopBerlinHud::PlayCue(ACPPController& Viewer, const FCoopRow& Cue)
{
	using namespace CoopHudMedia;
	const auto& Fields = Cue.Fields;
	const auto* Entry = M_Catalogue->Entries.Find(Fields[R::Asset]);
	if (not Entry)
	{
		return;
	}
	const auto* Anchor = M_Catalogue->Entries.Find(Fields[R::Anchor]);
	const auto* Target = M_Bindings->Source(Anchor ? Anchor->MapAnchor : Entry->MapAnchor).Get();
	if (Target && Fields[R::Type] == Ping)
	{
		const FVector Location = Target->GetActorLocation();
		if (auto* Pings = GetWorld()->GetSubsystem<URTSCombatPingSubsystem>())
		{
			Pings->AddReinforcementsPing(Location, (Fields[R::Expires] - Fields[R::At]) / Milliseconds);
		}
		if (auto* Fog = Viewer.GetFowManager(); IsValid(Fog))
		{
			const uint32 Id = Cue.Id | PingBit;
			Draw(*Fog, *M_Overlay, M_Icons, Id, Location, ResolveName(Entry->Icon, EIcon::Objective));
			M_PingExpiry.Add(Id, Fields[R::Expires]);
		}
	}
	if (not Entry->Subtitle.IsEmpty())
	{
		M_Subtitles.Add(Fields[R::Asset], Fields[R::Expires]);
	}
	auto* Audio = Entry->Audio.LoadSynchronous();
	if (not IsValid(Audio))
	{
		return;
	}
	if (Fields[R::Type] == Voice)
	{
		const auto* Speaker = M_Catalogue->Entries.Find(Fields[R::Speaker]);
		PlayVoice(Viewer, Speaker ? Speaker->Portrait : Entry->Portrait, *Audio);
		return;
	}
	if (Target)
	{
		UGameplayStatics::PlaySoundAtLocation(&Viewer, Audio, Target->GetActorLocation());
		return;
	}
	UGameplayStatics::PlaySound2D(&Viewer, Audio);
}

void UCoopBerlinHud::PresentVoices(ACPPController& Viewer, const uint32 Stamp)
{
	if (M_Model.bFilmActive)
	{
		M_SuspendedAt = M_SuspendedAt.Get(Stamp);
		M_Overlay->SetSubtitle(FText::GetEmpty());
		return;
	}
	if (M_SuspendedAt.IsSet())
	{
		const uint32 Duration = Stamp - FMath::Min(Stamp, M_SuspendedAt.GetValue());
		for (auto& Subtitle : M_Subtitles)
		{
			Subtitle.Value += Duration;
		}
		M_SuspendedAt.Reset();
	}
	if (not M_Model.PendingVoices.IsEmpty())
	{
		PresentNextVoice(Viewer, Stamp);
	}
	PresentSubtitle(Viewer, Stamp);
}

void UCoopBerlinHud::PresentNextVoice(ACPPController& Viewer, const uint32 Stamp)
{
	auto* Portraits = Viewer.GetPlayerPortraitManager();
	if (IsValid(Portraits) && Portraits->GetIsPortraitPlaying())
	{
		return;
	}
	if (auto* Voice = CoopBerlinSpeech::FindVoice(Viewer); Voice && Voice->IsPlaying())
	{
		return;
	}
	const auto Cue = M_Model.TakeVoice(Stamp);
	if (Cue.IsSet())
	{
		PlayCue(Viewer, Cue.GetValue());
	}
}

void UCoopBerlinHud::PresentSubtitle(ACPPController& Viewer, const uint32 Stamp)
{
	FText Caption;
	for (auto It = M_Subtitles.CreateIterator(); It; ++It)
	{
		const auto* Entry = M_Catalogue->Entries.Find(It.Key());
		if (not Entry || Stamp >= It.Value())
		{
			It.RemoveCurrent();
			continue;
		}
		if (Entry->Audio.IsNull() || CoopHudMedia::PlayingOnViewer(Viewer, Entry->Audio.Get()))
		{
			Caption = Entry->Subtitle;
		}
	}
	if (not Caption.IsEmpty() && CoopHudMedia::HasTranscript(Viewer))
	{
		Caption = FText::GetEmpty();
	}
	M_Overlay->SetSubtitle(Caption);
}

void UCoopBerlinHud::PresentLoops(ACPPController& Viewer, const uint32 Stamp)
{
	using namespace CoopHudMedia;
	TArray<uint32> Keys;
	M_Loops.GetKeys(Keys);
	for (const uint32 Key : Keys)
	{
		const auto* Row = M_Model.Loops.Find(Key);
		const auto* Entry = Row ? M_Catalogue->Entries.Find(Row->Fields[R::Asset]) : nullptr;
		auto* Component = M_Loops.FindRef(Key).Get();
		if (IsValid(Component) && Entry && Component->GetSound() == Entry->Audio.Get() && Component->IsPlaying())
		{
			continue;
		}
		M_Loops.Remove(Key);
		if (IsValid(Component))
		{
			Component->Stop();
		}
	}
	for (const auto& Pair : M_Model.Loops)
	{
		if (M_Loops.Contains(Pair.Key))
		{
			continue;
		}
		const auto& Fields = Pair.Value.Fields;
		const auto* Entry = M_Catalogue->Entries.Find(Fields[R::Asset]);
		auto* Sound = Entry ? Entry->Audio.LoadSynchronous() : nullptr;
		if (not IsValid(Sound))
		{
			continue;
		}
		const float Age = (Stamp - Fields[R::At]) / Milliseconds;
		const float Offset = Sound->GetDuration() > 0.f ? FMath::Fmod(Age, Sound->GetDuration()) : 0.f;
		auto* Component = UGameplayStatics::SpawnSound2D(&Viewer, Sound, 1.f, 1.f, Offset);
		M_Loops.Add(Pair.Key, Component);
	}
}
