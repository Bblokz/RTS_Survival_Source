# Pictures of the Soviet Cold Mortar in a skirmish base: standing, firing, its strike landing and its wreck.
# Runs the -SkirmishColdMortar scenario rendered offscreen on the DebugGame build; pictures in Saved\ColdMortar\Capture.
# Waits (up to 20 minutes) for GPU memory: the open editor and other runs share the card.
$exe = "D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame.exe"
$out = "D:\UE5Projects\RTS_Survival\Saved\ColdMortar"
$log = "$out\capture.log"
$deadline = (Get-Date).AddMinutes(20)
while ((Get-Date) -lt $deadline) {
    $gpu = (& nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits) -as [int]
    if ($gpu -le 6500) { break }
    Start-Sleep -Seconds 20
}
"gpu used before: $gpu MiB"
if ($gpu -gt 6500) { "GPU too full, not starting"; exit 2 }
New-Item -ItemType Directory -Force "$out\Capture" | Out-Null
Remove-Item $log -ErrorAction SilentlyContinue
Remove-Item "$out\Capture\*.png" -ErrorAction SilentlyContinue
$ini = '-ini:Game:[/Script/RTS_Survival.FreezeStrikeSettings]:'
$arguments = @('"D:\UE5Projects\RTS_Survival\RTS_Survival.uproject"', '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
    '-game', '-unattended', '-nop4', '-nosound', '-nosplash', '-RenderOffscreen', '-windowed', '-ResX=1600', '-ResY=900',
    '-NoLiveCoding', '-DisablePlugins=Fab,BpGeneratorUltimate', '-SkirmishColdMortar', '-SkirmishColdMortarCapture',
    "${ini}SkirmishMortarFirstStrikeDelaySeconds=10", "${ini}SkirmishMortarSecondsBetweenStrikes=15",
    "${ini}SkirmishMortarStrikeTimeJitterSeconds=0", "-abslog=$log")
$process = Start-Process -PassThru -FilePath $exe -ArgumentList $arguments
if (-not $process.WaitForExit(540000)) { $process.Kill(); "timed out" }
Select-String -Path $log -Pattern "RTS_SKIRMISH_COLDMORTAR|cold_mortar (picture|destroyed|target)|RESULT|Fatal|Assertion failed" |
    Select-Object -Last 30 | ForEach-Object { $_.Line.Substring(0, [Math]::Min(260, $_.Line.Length)) }
Get-ChildItem "$out\Capture" -Filter *.png | ForEach-Object { "$($_.Name) $($_.Length)" }
