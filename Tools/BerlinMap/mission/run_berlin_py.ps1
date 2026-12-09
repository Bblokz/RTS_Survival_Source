# Runs one python file in a throwaway headless DebugGame editor on Ger_Berlin and prints the lines with a tag.
#   powershell -File run_berlin_py.ps1 -Script <py> -Tag DIVPROBE [-Log <path>]
param(
    [Parameter(Mandatory = $true)][string]$Script,
    [Parameter(Mandatory = $true)][string]$Tag,
    [string]$Log = "D:\UE5Projects\RTS_Survival\Saved\Berlin\run_berlin_py.log"
)
$ue = "D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame.exe"
$project = "D:\UE5Projects\RTS_Survival\RTS_Survival.uproject"
$scriptFwd = $Script -replace '\\', '/'
$arguments = @(
    $project,
    "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin",
    "-ExecCmds=`"py $scriptFwd`"",
    "-DisablePlugins=Fab,BpGeneratorUltimate",
    "-NoLiveCoding", "-unattended", "-nullrhi", "-nosplash",
    "-abslog=`"$Log`""
)
$process = Start-Process -FilePath $ue -ArgumentList $arguments -PassThru -Wait -NoNewWindow
Write-Output "exit=$($process.ExitCode)"
if (Test-Path $Log) {
    Select-String -Path $Log -Pattern $Tag | ForEach-Object { $_.Line -replace ('^.*' + $Tag + ' '), '' }
}
