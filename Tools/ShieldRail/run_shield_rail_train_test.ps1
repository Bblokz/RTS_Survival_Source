# The armoured train of the rail base in a match, through the menus. Run it through Source/Tools/ParisMap/run_locked.py
# (ue, or gpu with -Shots <folder> for pictures).
param(
	[string]$Map = 'SK_Greenhouse',
	# Try number of the factory's place (see the log line 'building 32 at try'); -1 takes the first that fits.
	[int]$FactoryTry = -1,
	[string]$Shots = '',
	# The train together with cannons, magazine, crane yard, bays and all carts.
	[switch]$Joint,
	[string]$Log = 'D:\UE5Projects\RTS_Survival\Saved\ShieldRailKit\train_match.log',
	[string]$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe'
)
$Project = (Resolve-Path "$PSScriptRoot\..\..\..\RTS_Survival.uproject").Path
$Look = if ($Shots) { @("-ShieldRailTrainShots=$Shots", '-RenderOffscreen', '-windowed', '-ForceRes', '-ResX=1920', '-ResY=1080') } else { @('-nullrhi') }
$Arguments = @("`"$Project`"", "/Game/RTS_Survival/Maps/Skirmish/$Map", '-game', '-unattended', '-nosound', '-nop4', '-NoLiveCoding',
	'-DisablePlugins=Fab,BpGeneratorUltimate', '-ShieldRailTrain', '"-LogCmds=LogShieldRailTraffic Verbose"', "-SkirmishRailMap=$Map", "`"-abslog=$Log`"") + $Look
if ($Joint) { $Arguments += '-ShieldRailJoint' }
if ($FactoryTry -ge 0) { $Arguments += "-ShieldRailFactoryTry=$FactoryTry" }
$Process = Start-Process $Editor -ArgumentList $Arguments -PassThru -WindowStyle Hidden
if (-not $Process.WaitForExit(3300000)) { $Process.Kill(); Write-Output 'timed out' }
Select-String -Path $Log -Pattern 'RTS_SHIELD_TRAIN|RTS_SHIELD_JOINT|SHIELD_RAIL_ASIDE|SHIELD_RAIL_THROUGH|SHIELD_TRAIN_|Fatal error|Assertion failed|Ensure condition' | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[ \d]*\]', '' }
if (-not (Select-String -Path $Log -Pattern 'RTS_SHIELD_TRAIN RESULT PASS')) { exit 1 }
