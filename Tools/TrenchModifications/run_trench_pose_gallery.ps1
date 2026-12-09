# Takes the close-up pictures of the soldiers at the trench positions (-TrenchPositionPoseGallery on
# TestCover/TestFieldTrench, rendered offscreen): one soldier at each of the five positions in his loop, during a
# shot, part of the way through a reload, and under enemy fire. The pictures are for a person to judge the poses.
# -SquadClass pictures a soldier of that squad (a class path, made for the player) in place of the map's own squad;
# -Only pictures one position alone (part of its type's name, such as DShK).
# A run that ends without a RESULT line (the editor's startup crash) is tried again.
param(
	[string]$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe',
	[string]$Project = (Resolve-Path "$PSScriptRoot\..\..\..\RTS_Survival.uproject"),
	[string]$PictureDirectory = (Join-Path (Split-Path (Resolve-Path "$PSScriptRoot\..\..\..\RTS_Survival.uproject")) 'Saved\TrenchPositionTests\PoseGallery'),
	[string]$SquadClass = '',
	[string]$Only = '',
	[int]$Attempts = 3
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $PictureDirectory | Out-Null
$Tag = 'RTS_TRENCH_POSE_GALLERY'
$Result = $null
for ($Attempt = 1; $Attempt -le $Attempts -and -not $Result; $Attempt++) {
	$Log = Join-Path $PictureDirectory ("PoseGallery_{0}.log" -f $Attempt)
	$Arguments = @("`"$Project`"", '/Game/RTS_Survival/Maps/TestCover/TestFieldTrench', '-game',
		"`"-TrenchPositionPoseGallery=$PictureDirectory`"", '-unattended', '-nosound', '-nop4', '-nosplash',
		'-DisablePlugins=Fab,BpGeneratorUltimate', "`"-abslog=$Log`"", '-RenderOffscreen', '-windowed', '-ResX=1280',
		'-ResY=720')
	if ($SquadClass) { $Arguments += "-TrenchPoseGallerySquad=$SquadClass" }
	if ($Only) { $Arguments += "-TrenchPoseGalleryOnly=$Only" }
	$Process = Start-Process $Editor -ArgumentList $Arguments -PassThru -WindowStyle Hidden
	if (-not $Process.WaitForExit(900000)) { $Process.Kill() }
	$Result = Select-String -Path $Log -Pattern ($Tag + ' RESULT') | Select-Object -Last 1
	if (-not $Result) { Write-Output "Attempt $Attempt ended without a result, see $Log" }
}
Select-String -Path $Log -Pattern $Tag | ForEach-Object { $_.Line -replace ('^.*?' + $Tag + ' '), '' }
if (-not $Result) { throw "The pose gallery did not finish. Log: $Log" }
Write-Output "Pictures in $PictureDirectory"
