#include "RTSNetFeedback.h"

#include "RTSNetEventPlayers.h"
#include "RTSNetEventWire.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTSNetHostEvents.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/State/RTSNetSquadSlotId.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconWidgetPoolManager.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/AnimatedTextWidgetPoolManager/AnimatedTextWidgetPoolManager.h"
#include "RTS_Survival/RTSComponents/AOEBehaviourComponent/AOEBehaviourComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "UObject/UObjectHash.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionWire.h"
#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Game/Net/Smoke/PlayCheck/RTSTextPlayCheck.h"
#endif

namespace RTSFeedback
{
	bool Configured(const FBehaviourTextSettings& Text, const FBehaviourIconSettings& Icon)
	{
		return Icon.bUseIcons ? Icon.IconType != ERTSVerticalAnimatedIcon::None : Text.bUseText;
	}

	bool Show(AActor& Subject, const FBehaviourTextSettings& Text, const FBehaviourIconSettings& Icon)
	{
		if (not Configured(Text, Icon))
		{
			return false;
		}
		if (not Icon.bUseIcons)
		{
			auto* Pool = FRTS_Statics::GetVerticalAnimatedTextWidgetPoolManager(&Subject);
			return IsValid(Pool) && Pool->ShowAnimatedTextAttachedToActor(Text.TextOnSubjects, &Subject,
				Text.TextOffset, Text.bAutoWrap, Text.InWrapAt, Text.InJustification, Text.InSettings);
		}
		auto* Pool = FRTS_Statics::GetVerticalAnimatedIconWidgetPoolManager(&Subject);
		if (not IsValid(Pool))
		{
			return false;
		}
		return Icon.bOverrideAnimationSettings
			? Pool->ShowAnimatedIconAttachedToActorWithSettings(Icon.IconType, &Subject, Icon.LocalOffset, Icon.AnimationSettings)
			: Pool->ShowAnimatedIconAttachedToActor(Icon.IconType, &Subject, Icon.LocalOffset);
	}

	// A Blueprint's SCS template can override the native component's feedback settings.
	const UClass* Provider(const UObject& Source, uint64& TemplateId)
	{
		if (not Source.IsA<UAOEBehaviourComponent>())
		{
			return Source.GetClass();
		}
		const auto* Template = Source.GetArchetype();
		if (not Template || Template->HasAnyFlags(RF_ClassDefaultObject))
		{
			return Source.GetClass();
		}
		const auto* Class = Template->GetTypedOuter<UClass>();
		if (not Class && Template->GetOuter() && Template->GetOuter()->HasAnyFlags(RF_ClassDefaultObject))
		{
			Class = Template->GetOuter()->GetClass();
		}
		if (not Class)
		{
			return Source.GetClass();
		}
		TemplateId = FRTSFeedbackCatalog::Identity(Template->GetPathName());
		return Class;
	}

	void TraceSkip(const FRTSNetEventPlayArgs& Args)
	{
#if RTS_WITH_MAP_TESTS
		if (not URTSTextPlayCheck::IsRequested())
		{
			return;
		}
		const bool bDying = IsValid(Args.Target) && Args.Target->IsActorBeingDestroyed();
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE TEXT_DROP unit=%s dying=%d end_only=%d reason=not_in_view"),
			*GetNameSafe(Args.Target), int32(bDying), int32(Args.bEndStateOnly));
#endif
	}

	bool Send(AActor& Subject, const UObject& Source)
	{
		const auto* Match = FRTSMatchStart::Find(Subject.GetWorld());
		auto* Channel = Match ? Match->Channel.Get() : nullptr;
		const auto* Host = FRTSNetHostEvents::Find(Subject.GetWorld());
		if (not Channel || not Match->bReleased || not Host || not Host->HasReader(Subject.GetWorld())
			|| not FRTSNetFeedback::Allowed(&Subject))
		{
			return false;
		}
		FRTSNetEvent Event;
		Event.Type = ERTSNetEventType::BehaviourFeedback;
		Event.Address = Channel->EventAddress(Subject);
		if (not Event.Address.Id)
		{
			return false;
		}
		Event.FeedbackSubject = &Subject;
		uint64 TemplateId = 0;
		const auto* Class = Provider(Source, TemplateId);
		const FString Path = Class->GetPathName();
		if (not Class->HasAnyClassFlags(CLASS_Native))
		{
			Channel->NoteClassInUse(Path);
		}
		FRTSNetEventBytes Writer(Event);
		Writer.Put(FRTSFeedbackCatalog::Identity(Path), sizeof(uint64));
		Writer.Put(TemplateId, sizeof(uint64));
		Channel->CollectEvent(Event, &Subject, FRTSNetAudibility(), 0);
		return true;
	}
}

uint64 FRTSFeedbackCatalog::Identity(const FString& Path)
{
	// FNV-1a over the canonical UTF-8 path. Never use process-local FName indices.
	constexpr uint64 OffsetBasis = 14695981039346656037ull;
	constexpr uint64 Prime = 1099511628211ull;
	const FTCHARToUTF8 Bytes(*Path);
	uint64 Value = OffsetBasis;
	for (int32 Index = 0; Index < Bytes.Length(); ++Index)
	{
		Value = (Value ^ uint8(Bytes.Get()[Index])) * Prime;
	}
	return Value;
}

void FRTSFeedbackCatalog::Initialize()
{
	// Native classes have no loadable asset record. Blueprint providers are also
	// learned from the world stream, including those loaded after channel startup.
	const auto Index = [this](const UClass* Base, const bool bNativeOnly)
	{
		TArray<UClass*> Classes;
		GetDerivedClasses(Base, Classes);
		Learn(Base->GetPathName());
		for (const UClass* Class : Classes)
		{
			if (bNativeOnly && not Class->HasAnyClassFlags(CLASS_Native))
			{
				continue;
			}
			Learn(Class->GetPathName());
		}
	};
	Index(UBehaviour::StaticClass(), false);
	Index(UAOEBehaviourComponent::StaticClass(), false);
	Index(AActor::StaticClass(), true);
}

void FRTSFeedbackCatalog::Learn(const FString& ClassPath)
{
	const uint64 Key = Identity(ClassPath);
	const FSoftObjectPath Path(ClassPath);
	if (auto* Existing = M_Classes.Find(Key))
	{
		if (*Existing != Path)
		{
			Existing->Reset();
		}
		return;
	}
	M_Classes.Add(Key, Path);
}

UClass* FRTSFeedbackCatalog::FindBehaviour(const uint64 Id) const
{
	const auto* const Path = M_Classes.Find(Id);
	auto* const Class = Path ? Cast<UClass>(Path->ResolveObject()) : nullptr;
	const bool bUsable = IsValid(Class) && not Class->HasAnyFlags(RF_NeedLoad | RF_NeedPostLoad)
		&& Class->IsChildOf(UBehaviour::StaticClass()) && not Class->HasAnyClassFlags(CLASS_Abstract);
	return bUsable ? Class : nullptr;
}

const UObject* FRTSFeedbackCatalog::Resolve(const FRTSNetEvent& Event) const
{
	if (Event.Type != ERTSNetEventType::BehaviourFeedback || Event.Size != sizeof(uint64) * 2)
	{
		return nullptr;
	}
	FRTSNetEventBytes Reader(Event.Body, Event.Size);
	const auto* Path = M_Classes.Find(Reader.Take(sizeof(uint64)));
	const uint64 TemplateId = Reader.Take(sizeof(uint64));
	auto* Class = Path ? Cast<UClass>(Path->ResolveObject()) : nullptr;
	if (not IsValid(Class) || Class->HasAnyFlags(RF_NeedLoad | RF_NeedPostLoad))
	{
		return nullptr;
	}
	if (not TemplateId)
	{
		return Class->IsChildOf(UBehaviour::StaticClass()) || Class->IsChildOf(UAOEBehaviourComponent::StaticClass())
			? Class->GetDefaultObject(false) : nullptr;
	}
	if (not Class->IsChildOf(AActor::StaticClass()))
	{
		return nullptr;
	}
	if (auto* Cached = M_Templates.FindRef(TemplateId).Get())
	{
		const auto* Defaults = Class->GetDefaultObject(false);
		return Cached->IsIn(Class) || (Defaults && Cached->IsIn(Defaults)) ? Cached : nullptr;
	}
	TArray<UObject*> Objects;
	GetObjectsWithOuter(Class, Objects);
	if (auto* Defaults = Class->GetDefaultObject(false))
	{
		TArray<UObject*> Components;
		GetObjectsWithOuter(Defaults, Components);
		Objects.Append(Components);
	}
	for (auto* Object : Objects)
	{
		if (Object->IsA<UAOEBehaviourComponent>() && Object->IsTemplate() && Identity(Object->GetPathName()) == TemplateId)
		{
			M_Templates.Add(TemplateId, Object);
			return Object;
		}
	}
	return nullptr;
}

bool FRTSNetFeedback::Allowed(const AActor* Subject)
{
	if (not IsValid(Subject) || Subject->IsActorBeingDestroyed() || Subject->IsHidden())
	{
		return false;
	}
	// The guest always sees the units of both players, also where the sight grid has no answer such as the map's edge.
	if (FRTSPlayers::IsActorAlliedToPlayer(Subject, FRTSMatchSlots::Guest))
	{
		return true;
	}
	const auto* Squad = Cast<ASquadController>(Subject);
	if (not Squad)
	{
		return FRTSVisionBindings::CanTarget(*Subject, RTSVision::Guest);
	}
	for (ASquadUnit* Soldier : Squad->GetSquadUnitsForNetRoster())
	{
		if (IsValid(Soldier) && Soldier->IsUnitAlive() && FRTSVisionBindings::CanTarget(*Soldier, RTSVision::Guest))
		{
			return true;
		}
	}
	return false;
}

AActor* FRTSNetFeedback::GuestAttachment(AActor* Subject)
{
	if (not IsValid(Subject) || Subject->IsActorBeingDestroyed() || Subject->IsHidden())
	{
		return nullptr;
	}
	const auto* Squad = Cast<ASquadController>(Subject);
	if (not Squad)
	{
		return FRTSVisionBindings::Eligible(Subject) ? Subject : nullptr;
	}

	// The guest controller does not tick. Follow the soldier nearest the visible group's centre.
	TArray<ASquadUnit*, TInlineAllocator<FRTSNetSquadSlotId::MaxSlots>> VisibleSoldiers;
	FVector Centre = FVector::ZeroVector;
	for (ASquadUnit* Soldier : Squad->GetSquadUnitsForNetRoster())
	{
		if (not IsValid(Soldier) || Soldier->IsActorBeingDestroyed() || not Soldier->IsUnitAlive()
			|| not Soldier->GetIsHostDrivenPuppet() || Soldier->IsHidden() || not FRTSVisionBindings::Eligible(Soldier))
		{
			continue;
		}
		Centre += Soldier->GetActorLocation();
		VisibleSoldiers.Add(Soldier);
	}
	if (VisibleSoldiers.IsEmpty())
	{
		return nullptr;
	}
	Centre /= VisibleSoldiers.Num();
	ASquadUnit* Closest = nullptr;
	double ClosestDistanceSquared = TNumericLimits<double>::Max();
	for (ASquadUnit* Soldier : VisibleSoldiers)
	{
		const double DistanceSquared = FVector::DistSquared(Centre, Soldier->GetActorLocation());
		if (DistanceSquared < ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			Closest = Soldier;
		}
	}
	return Closest;
}

bool FRTSNetFeedback::Display(AActor* Subject, const UObject& Source, const FBehaviourTextSettings& Text,
	const FBehaviourIconSettings& Icon)
{
	if (not IsValid(Subject) || FRTSNetRole::GetIsConnectedClient(*Subject) || not RTSFeedback::Configured(Text, Icon))
	{
		return false;
	}
	const bool bSent = RTSFeedback::Send(*Subject, Source);
	const bool bShown = RTSFeedback::Show(*Subject, Text, Icon);
#if RTS_WITH_MAP_TESTS
	uint64 TemplateId = 0;
	URTSTextPlayCheck::HostDisplay(Subject, *RTSFeedback::Provider(Source, TemplateId), bShown, bSent);
#endif
	// A missing local pool must not stop later displays in the other viewer.
	static_cast<void>(bShown);
	static_cast<void>(bSent);
	return true;
}

bool FRTSNetFeedback::Behaviour(AActor* Subject, const UBehaviour* Source)
{
	return IsValid(Source) && Display(Subject, *Source, Source->GetAnimatedTextSettings().TextSettings,
		Source->GetAnimatedIconSettings().IconSettings);
}

void FRTSNetFeedback::Area(const UAOEBehaviourComponent& Source, const TArray<UBehaviourComp*>& Targets)
{
	const auto& Settings = Source.GetAoeBehaviourSettings();
	if (not RTSFeedback::Configured(Settings.TextSettings, Settings.IconSettings))
	{
		return;
	}
	for (auto* Target : Targets)
	{
		if (not IsValid(Target))
		{
			continue;
		}
		Display(Target->GetOwner(), Source, Settings.TextSettings, Settings.IconSettings);
	}
}

void FRTSNetFeedback::Play(const FRTSNetEventPlayArgs& Args)
{
	AActor* const Attachment = GuestAttachment(Args.Target);
	if (Args.bEndStateOnly || not Args.Event || not IsValid(Args.Channel) || not Attachment)
	{
		RTSFeedback::TraceSkip(Args);
		return;
	}
	const UObject* Source = Args.Channel->GetClientWorld().Feedback.Resolve(*Args.Event);
	bool bShown = false;
	if (const auto* BehaviourDefaults = Cast<UBehaviour>(Source))
	{
		bShown = RTSFeedback::Show(*Attachment, BehaviourDefaults->GetAnimatedTextSettings().TextSettings,
			BehaviourDefaults->GetAnimatedIconSettings().IconSettings);
	}
	else if (const auto* AreaDefaults = Cast<UAOEBehaviourComponent>(Source))
	{
		const auto& Settings = AreaDefaults->GetAoeBehaviourSettings();
		bShown = RTSFeedback::Show(*Attachment, Settings.TextSettings, Settings.IconSettings);
	}
#if RTS_WITH_MAP_TESTS
	URTSTextPlayCheck::Shown(Args, bShown);
#else
	static_cast<void>(bShown);
#endif
}
