#pragma once

#include "CoreMinimal.h"

class AActor;
class UAOEBehaviourComponent;
class UBehaviour;
struct FRTSNetEvent;
struct FRTSNetEventPlayArgs;
struct FBehaviourTextSettings;
struct FBehaviourIconSettings;

/** @brief Resolve only local defaults or templates beneath a class named by the reliable world stream. */
struct FRTSFeedbackCatalog
{
	void Initialize();
	void Learn(const FString& ClassPath);
	const UObject* Resolve(const FRTSNetEvent& Event) const;
	/** @return The behaviour class with this identity, or null while it is not loaded. */
	UClass* FindBehaviour(uint64 Id) const;
	static uint64 Identity(const FString& Path);

private:
	TMap<uint64, FSoftObjectPath> M_Classes;
	mutable TMap<uint64, TWeakObjectPtr<UObject>> M_Templates;
};

/** @brief Share the same attached widget calls between host displays and guest playout. */
struct FRTSNetFeedback
{
	static bool Behaviour(AActor* Subject, const UBehaviour* Source);
	static void Area(const UAOEBehaviourComponent& Source, const TArray<class UBehaviourComp*>& Targets);
	static bool Allowed(const AActor* Subject);
	// Keep the event addressed to the squad while its visible soldiers move independently on the guest.
	static AActor* GuestAttachment(AActor* Subject);
	static void Play(const FRTSNetEventPlayArgs& Args);

private:
	/** @brief Keep the attachment independent from the aura's emitter.
	 * @param Subject Unit displaying the cue.
	 * @param Source Behaviour or authored area component.
	 * @param Text Text options if icons are disabled.
	 * @param Icon Icon options, with precedence over text.
	 * @return Whether repeat scheduling should continue.
	 */
	static bool Display(AActor* Subject, const UObject& Source, const FBehaviourTextSettings& Text,
		const FBehaviourIconSettings& Icon);
};
