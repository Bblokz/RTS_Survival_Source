// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Tickable.h"
#include "UObject/StrongObjectPtr.h"

class UWorldBuilderFilmShow;
class UWorldBuilderKeepHQMission;
class UW_WorldBuilderFilmTitles;
struct FWorldBuilderFilm;
struct FWorldBuilderMission;

/** @brief Keeps a match's timeline on the mission camera's clock and gives the screen and map back when it ends. */
class FWorldBuilderMatchFilm final : public FTickableGameObject
{
public:
	FWorldBuilderMatchFilm();
	virtual ~FWorldBuilderMatchFilm() override;

	/**
	 * @brief Each PC takes its own shots and pieces from the same film number.
	 * @param Map The local copy of the map.
	 * @param Flight The number shared by the shots and pieces.
	 * @param GetGroundZ Places the camera above the ground.
	 * @return The flight, empty when the number has no shots.
	 */
	static FWorldBuilderFilm MakeFlight(const FWorldBuilderMission& Map, int32 Flight, TFunctionRef<double(const FVector2D&)> GetGroundZ);
	/**
	 * @brief Starts following a tour once the mission has accepted it.
	 * @param World The local match.
	 * @param Mission The mission playing the camera tour.
	 * @param Film The pieces and shot duration for that tour.
	 */
	void Begin(UWorld& World, UWorldBuilderKeepHQMission& Mission, const FWorldBuilderFilm& Film);
	void End();
	/** Call before the world goes away, when audio must stop at once. */
	void Stop();

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual UWorld* GetTickableGameObjectWorld() const override;

private:
	void BeginReturn(UWorldBuilderFilmShow& Show, float Seconds, bool bWasSkipped);
	void EndWithFade(float FadeSeconds);

	TStrongObjectPtr<UWorldBuilderFilmShow> M_Show;
	TStrongObjectPtr<UW_WorldBuilderFilmTitles> M_Titles;
	TWeakObjectPtr<UWorldBuilderKeepHQMission> M_Mission;
	TWeakObjectPtr<UWorld> M_World;
	float M_ShotSeconds = 0.f;
	TOptional<float> M_LastShownSeconds;
};
