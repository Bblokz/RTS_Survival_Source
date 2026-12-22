// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "RTSNetUnitBars.generated.h"

/** The timed bars units show above themselves while they work. The numbers go over the wire. */
enum class ERTSNetUnitBar : uint8
{
	Reinforcement,
	FieldConstruction,
	TurretSwap,
	AircraftRearm,
	Count
};

/**
 * @brief Lets the guest show the timed bars of the host's units.
 * The host notes when it starts and stops a bar; the running time travels in the Timer look field of the unit, so a
 * guest who rejoins gets it too. The feature that owns the bar registers how to draw it. One bar per unit at a time.
 */
UCLASS()
class URTSNetUnitBars : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * @brief Guest only: draw the bar on the copy with the look the copy's own component is set up with.
	 * Returns the activation id of the pooled bar, or INDEX_NONE when there is nothing to draw it with.
	 */
	using FShow = int32 (*)(AActor& Copy, float Ratio, float SecondsLeft);

	static void Register(ERTSNetUnitBar Bar, FShow Show);

	/** @brief Host: call where the bar is shown. Does nothing in single player and on the guest. */
	static void Started(const AActor* Subject, ERTSNetUnitBar Bar, float Duration);
	/** @brief Host: call where the bar is taken away before its time. A bar that runs out needs no call. */
	static void Stopped(const AActor* Subject, ERTSNetUnitBar Bar);

	static int32 Read(const AActor& Actor, uint8 Field, TArrayView<uint8> Out);
	static void Apply(AActor& Actor, TConstArrayView<uint8> Bytes, float Late);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FHostBar
	{
		ERTSNetUnitBar Bar = ERTSNetUnitBar::Reinforcement;
		double StartSeconds = 0;
		float Duration = 0;
	};

	struct FShownBar
	{
		// The bytes as received, returned when a rejoining guest proves what it shows.
		TArray<uint8, TInlineAllocator<8>> Received;
		int32 ActivationId = INDEX_NONE;
		uint8 Kind = 0;
		double RatioSeconds = 0;
		float Ratio = 0;
		float Rate = 0;
	};

	TMap<TObjectKey<AActor>, FHostBar> M_HostBars;
	TMap<TObjectKey<AActor>, FShownBar> M_ShownBars;

	int32 ReadHost(const AActor& Actor, TArrayView<uint8> Out) const;
	void Show(AActor& Copy, FShownBar& Shown, uint8 Kind, float Ratio, float Rate);
	void Hide(FShownBar& Shown) const;
	void ForgetGoneActors();
};
