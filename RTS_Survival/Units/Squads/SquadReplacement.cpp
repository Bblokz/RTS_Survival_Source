// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SquadReplacement.h"

FOnSquadReplaced& SquadReplacement::OnReplaced()
{
	static FOnSquadReplaced Delegate;
	return Delegate;
}
