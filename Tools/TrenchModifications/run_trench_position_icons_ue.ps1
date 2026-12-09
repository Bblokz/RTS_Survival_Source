# Runs one of the two Unreal steps of the trench position pictures headless, in the Development commandlet, and
# repeats it until the script's done marker is in the log (headless startup often crashes in garbage collection).
#
#   .\run_trench_position_icons_ue.ps1 -Step export                      # ue_export_trench_icon_sources.py
#   .\run_trench_position_icons_ue.ps1 -Step setup                       # ue_setup_trench_positions.py: icons, rows, report
#   .\run_trench_position_icons_ue.ps1 -Step setup -SetupSteps report
#
# Before a setup attempt it waits until no other process holds the data table or a picture asset (a save over a
# held file fails with error 32) and names the holder.
# Logs go to Saved/TrenchPositionIcons/ue_<step>_<attempt>.log. Exit code 0 = the marker was found.
param(
    [Parameter(Mandatory = $true)] [ValidateSet('export', 'setup')] [string]$Step,
    [string]$SetupSteps = 'icons,rows,report',
    [int]$MaxAttempts = 6,
    # How long to wait for another process to let go of the assets before a setup attempt.
    [int]$MaxWaitSeconds = 900
)
$ErrorActionPreference = 'Stop'
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$LogDirectory = 'D:\UE5Projects\RTS_Survival\Saved\TrenchPositionIcons'
$Blueprints = 'D:\UE5Projects\RTS_Survival\Content\RTS_Survival\Blueprints'
if ($Step -eq 'export') {
    $ScriptPath = Join-Path $PSScriptRoot 'ue_export_trench_icon_sources.py'
    $Marker = 'TRENCH_ICON_EXPORT DONE'
}
else {
    $ScriptPath = Join-Path $PSScriptRoot 'ue_setup_trench_positions.py'
    $Marker = 'TRENCH_POSITION_SETUP DONE'
    # Without this the setup script runs every step, also the ones that save meshes and the menu layout.
    $env:TRENCH_POSITION_STEPS = $SetupSteps
}
New-Item -ItemType Directory -Force $LogDirectory | Out-Null

# Who holds a file open (Restart Manager).
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices; using System.Collections.Generic;
public static class TrenchIconFileHolders {
 [StructLayout(LayoutKind.Sequential)] struct UniqueProcess { public int Id; public System.Runtime.InteropServices.ComTypes.FILETIME Start; }
 [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)] struct ProcessInfo { public UniqueProcess Process; [MarshalAs(UnmanagedType.ByValTStr, SizeConst=256)] public string App; [MarshalAs(UnmanagedType.ByValTStr, SizeConst=64)] public string Service; public int Type; public int Status; public int Session; [MarshalAs(UnmanagedType.Bool)] public bool Restartable; }
 [DllImport("rstrtmgr.dll", CharSet=CharSet.Unicode)] static extern int RmStartSession(out uint handle, int flags, string key);
 [DllImport("rstrtmgr.dll")] static extern int RmEndSession(uint handle);
 [DllImport("rstrtmgr.dll", CharSet=CharSet.Unicode)] static extern int RmRegisterResources(uint handle, uint fileCount, string[] files, uint a, IntPtr b, uint c, string[] d);
 [DllImport("rstrtmgr.dll")] static extern int RmGetList(uint handle, out uint needed, ref uint count, [In, Out] ProcessInfo[] info, ref uint reasons);
 public static List<int> Of(string[] paths) { uint handle; var ids = new List<int>(); RmStartSession(out handle, 0, Guid.NewGuid().ToString());
  try { RmRegisterResources(handle, (uint)paths.Length, paths, 0, IntPtr.Zero, 0, null); uint needed = 0, count = 0, reasons = 0; RmGetList(handle, out needed, ref count, null, ref reasons);
   if (needed > 0) { var info = new ProcessInfo[needed]; count = needed; RmGetList(handle, out needed, ref count, info, ref reasons); for (int i = 0; i < count; i++) ids.Add(info[i].Process.Id); } }
  finally { RmEndSession(handle); } return ids; } }
'@

function Wait-UntilAssetsAreFree {
    $Files = @("$Blueprints\GameUI\TrainingUI\DT_TrainingOptions.uasset")
    $Files += Get-ChildItem "$Blueprints\Environment\Trenches\TrenchPositions\UI\*.uasset" | ForEach-Object { $_.FullName }
    for ($Waited = 0; $Waited -lt $MaxWaitSeconds; $Waited += 15) {
        $Holders = [TrenchIconFileHolders]::Of([string[]]$Files)
        if ($Holders.Count -eq 0) { return }
        $Names = $Holders | ForEach-Object { "{0} ({1})" -f $_, (Get-Process -Id $_ -ErrorAction SilentlyContinue).ProcessName }
        Write-Output ("held by {0}; waiting" -f ($Names -join ', '))
        Start-Sleep -Seconds 15
    }
    Write-Output 'Still held; trying anyway (the script itself tries each save again for a few minutes).'
}

for ($Attempt = 1; $Attempt -le $MaxAttempts; $Attempt++) {
    if ($Step -eq 'setup') { Wait-UntilAssetsAreFree }
    $Log = Join-Path $LogDirectory ("ue_{0}_{1}.log" -f $Step, $Attempt)
    if (Test-Path $Log) { Remove-Item $Log -Force }
    $Arguments = @("`"$Project`"", '-run=pythonscript', "-script=`"$ScriptPath`"", '-unattended', '-nullrhi',
        '-nosplash', '-nosound', '-nop4', "-abslog=`"$Log`"")
    $Process = Start-Process -FilePath $Editor -ArgumentList $Arguments -PassThru -WindowStyle Hidden -Wait
    $Found = (Test-Path $Log) -and (Select-String -Path $Log -Pattern $Marker -SimpleMatch -Quiet)
    Write-Output ("attempt {0}: exit {1}, marker {2}, log {3}" -f $Attempt, $Process.ExitCode, $Found, $Log)
    if ($Found) { exit 0 }
    if ((Test-Path $Log) -and (Select-String -Path $Log -Pattern 'TRENCH_POSITION_SETUP FAILED' -SimpleMatch -Quiet)) {
        Write-Output 'The script ran, but some assets did not save. See the log.'
    }
}
Write-Output "The marker '$Marker' never appeared."
exit 1
