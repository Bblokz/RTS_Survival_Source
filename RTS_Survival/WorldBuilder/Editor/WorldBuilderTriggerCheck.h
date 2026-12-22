// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UWorldBuilderCatalog;
struct FWorldBuilderDocument;
struct FWorldBuilderIssue;

/** The part of the map check about triggers. */
namespace WorldBuilderTriggerCheck
{
	/**
	 * @brief Finds triggers that miss something or can never happen, and objectives that therefore never start.
	 * @param Document A mission or co-op map.
	 * @param Catalog Knows which objects are enemy buildings.
	 * @param Issues Receives what is wrong.
	 */
	void Check(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, TArray<FWorldBuilderIssue>& Issues);
}
