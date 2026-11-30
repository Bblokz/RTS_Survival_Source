# Headless check of the merged build zone (see Source/Docs/UI/BuildRadiusZone.md).
# Needs a DebugGame (or Development) editor build that contains UBuildRadiusZoneTestSubsystem.
#   .\run_build_radius_zone_test.ps1                  # zone test + screenshots
#   .\run_build_radius_zone_test.ps1 -BuildMaterial   # (re)build M_BuildRadiusZone first, then the test
# Exit code 0 only when the log ends with RTS_BUILD_RADIUS_ZONE RESULT PASS.
param(
	[switch]$BuildMaterial,
	[string]$Map = '/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics',
	[string]$Configuration = 'DebugGame',
	[string]$OutputDirectory = ''
)

$Engine = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Configuration -eq 'Development') { "$Engine\UnrealEditor-Cmd.exe" } else { "$Engine\UnrealEditor-Win64-DebugGame-Cmd.exe" }
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$MaterialScript = Join-Path $PSScriptRoot 'build_build_radius_zone_material.py'
if ($OutputDirectory -eq '') {
	$OutputDirectory = 'D:\UE5Projects\RTS_Survival\Saved\BuildRadiusZone\' + (Get-Date -Format 'yyyyMMdd_HHmmss')
}
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null

if ($BuildMaterial) {
	$MaterialLog = Join-Path $OutputDirectory 'material.log'
	Write-Output "== building M_BuildRadiusZone -> $MaterialLog"
	# Nothing holds the asset in this throwaway editor, so the script deletes and rebuilds the whole graph.
	$env:RTS_BUILD_RADIUS_ZONE_REBUILD = '1'
	$MaterialArguments = @($Project, '-run=pythonscript', "-script=$MaterialScript", '-unattended', '-nop4', '-nosplash',
		'-DisablePlugins=Fab,BpGeneratorUltimate', "-abslog=$MaterialLog")
	$MaterialProcess = Start-Process -FilePath $Exe -ArgumentList $MaterialArguments -PassThru -WindowStyle Hidden
	$MaterialProcess.WaitForExit()
	$Built = Select-String -Path $MaterialLog -Pattern 'RTS_BUILD_RADIUS_ZONE built .* saved=True' | Select-Object -Last 1
	Select-String -Path $MaterialLog -Pattern '(Error|error X|Custom).*(BuildRadiusZone|M_BuildRadiusZone)' |
		ForEach-Object { $_.Line }
	if ($null -eq $Built) {
		Write-Output "RTS_BUILD_RADIUS_ZONE RESULT FAIL reasons=material_not_saved log=$MaterialLog"
		exit 1
	}
	Write-Output $Built.Line.Substring($Built.Line.IndexOf('RTS_BUILD_RADIUS_ZONE'))
}

$Log = Join-Path $OutputDirectory 'zone.log'
$Arguments = @($Project, $Map, '-game', '-unattended', '-nop4', '-nosound',
	# Not -nullrhi: the captures need a renderer.
	'-RenderOffscreen', '-windowed', '-ResX=1280', '-ResY=720', '-DisablePlugins=Fab,BpGeneratorUltimate',
	# The fog of war is a post-process material; off, so the captures show the whole cluster in true colour.
	'-ExecCmds="r.PostProcessing.DisableMaterials 1"',
	'-BuildRadiusZoneValidate', "-BuildRadiusZoneCapture=$OutputDirectory", "-abslog=$Log")

Write-Output "== build radius zone test -> $OutputDirectory"
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
# The test fails itself after 240 s; this is the backstop for a hang before the test ticks.
if (-not $Process.WaitForExit(600000)) {
	Write-Output 'RTS_BUILD_RADIUS_ZONE runner timeout, killing the game process'
	Stop-Process -Id $Process.Id -Force
}

$Result = $null
if (Test-Path $Log) {
	Select-String -Path $Log -Pattern 'RTS_BUILD_RADIUS_ZONE (check|cluster|capture)|BuildRadiusZone|M_BuildRadiusZone' |
		ForEach-Object { $_.Line }
	$Result = Select-String -Path $Log -Pattern 'RTS_BUILD_RADIUS_ZONE RESULT (PASS|FAIL)' | Select-Object -Last 1
}
if ($null -eq $Result) {
	$Line = "RTS_BUILD_RADIUS_ZONE RESULT FAIL reasons=no_result_line exit_code=$($Process.ExitCode) log=$Log"
} else {
	$Line = $Result.Line.Substring($Result.Line.IndexOf('RTS_BUILD_RADIUS_ZONE'))
}
Write-Output ''
Write-Output $Line
if ($Line -match 'RTS_BUILD_RADIUS_ZONE RESULT PASS') { exit 0 } else { exit 1 }
