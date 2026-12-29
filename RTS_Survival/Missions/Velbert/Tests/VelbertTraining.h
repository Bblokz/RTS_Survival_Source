// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AVelbertDirector;

/**
 * @brief Works the training menus for a script, so that a playthrough can earn its units instead of being given them.
 * Every function reads the words of a console command (Words[0] is the command itself) and answers in one line.
 * @note Does nothing in a shipping build.
 */
namespace VelbertTraining
{
	/**
	 * @brief One left click on a unit in the training menu, with the checks and the payment of that click.
	 * The price is taken bit by bit while the unit trains, so the stock is the same right after the click.
	 * @param Words {"Train", "Tank_PzI_Harvester"}: the subtype name of a vehicle, a squad or a building truck. A
	 * number behind it: only while fewer than so many are queued there, so that a script can repeat the command.
	 * @return Building, unit, price, seconds and stock before and after, or why nothing was queued.
	 */
	RTS_SURVIVAL_API FString Order(AVelbertDirector& Director, const TArray<FString>& Words);

	/**
	 * @brief Lists the player's trainers: whether they can train, what is in the queue and what holds it up.
	 * @param Words {"Trainers"}, or {"Trainers", "Menu"} to read the units on each menu too.
	 */
	RTS_SURVIVAL_API FString ListTrainers(AVelbertDirector& Director, const TArray<FString>& Words);

	/**
	 * @brief Orders a trained truck to drive to a place and become a building there; its menu only works after that.
	 * The green or red preview of the player is not asked, so the script has to name free and level ground.
	 * @param Words {"Unfold", "Nomadic_GerBarracks", "-230,-215"}: the truck, then a layout point or metres north,east.
	 */
	RTS_SURVIVAL_API FString Unfold(AVelbertDirector& Director, const TArray<FString>& Words);

	/**
	 * @brief Sends idle harvesters to the nearest field, what the player does with a right click. A new one stands
	 * still until its first order; after that it goes on by itself.
	 * @param Words {"Harvest", "Radixite"} or {"Harvest", "Metal", "1"}; the number is how many of them go, else all.
	 */
	RTS_SURVIVAL_API FString Harvest(AVelbertDirector& Director, const TArray<FString>& Words);
}
