// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

// Only in editor builds, where run_crash_suite.ps1 runs it uncooked. The Shipping test targets also switch
// RTS_WITH_MAP_TESTS on, but have no use for this suite.
#define RTS_WITH_CRASH_SUITE (RTS_WITH_MAP_TESTS && WITH_EDITOR)
