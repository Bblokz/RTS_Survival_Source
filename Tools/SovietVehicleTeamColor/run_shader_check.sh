#!/usr/bin/env bash
# Compiles the shaders of the chevron materials for Windows on the processor (no graphics card) and prints any error.
# Usage: run_shader_check.sh [name regex]    leaves half of the processor free
W=D:/UE5Projects/RTS_Survival/Saved/SovietVehicleTeamColor; E=${RTS_EDITOR:-/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe}
M=$(python -c "import json,re,sys; print('+'.join(x for x in json.load(open('$W/parents58.json')) if re.search(sys.argv[1], x.split('.')[-1])))" "${1:-.}")
MSYS_NO_PATHCONV=1 "$E" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=CompileShadersTestBed "-materials=$M" -ExcludeGlobalShaders -ExcludeDefaultMaterials \
  -targetplatform=Windows -unattended -nullrhi -nosplash -nop4 -DisablePlugins=Fab,BpGeneratorUltimate "-ini:Engine:[DevOptions.Shaders]:PercentageUnusedShaderCompilingThreads=50" "-abslog=$W/shaders.log" > /dev/null 2>&1
echo "exit $?"; grep -E "requested materials|Shaders Compiled|Materials Translated" "$W/shaders.log" | sed 's/^.*Display: //'
B=$(grep -cE "Failed to compile Material|LogMaterial: (Error|Warning)|error X[0-9]|LogShaderCompilers: (Error|Warning)" "$W/shaders.log"); grep -E "Failed to compile Material|LogMaterial: (Error|Warning)|error X[0-9]|LogShaderCompilers: (Error|Warning)" "$W/shaders.log" | cut -c1-250 | head -20
[ "$B" = 0 ] && echo PASS || echo "FAIL $B"
