# Makes sure the one shared NullRHI editor (with the MCP server) is running.
# Safe to run from any session: it reuses a running one and never closes anything.
$ErrorActionPreference = 'Stop'
$Editor  = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor.exe'
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$Log     = 'D:\UE5Projects\RTS_Survival\Saved\Logs\AgentEditor.log'

function Get-SharedEditor {
    Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' OR Name='UnrealEditor-Win64-DebugGame.exe'" |
        Where-Object {
            $_.CommandLine -match 'RTS_Survival\.uproject' -and
            $_.CommandLine -match '-nullrhi' -and
            $_.CommandLine -notmatch '-run=|-game\b|BpGeneratorUltimate'
        } | Select-Object -First 1
}

function Test-Serving([int]$ProcessId) {
    [bool](Get-NetTCPConnection -State Listen -OwningProcess $ProcessId -ErrorAction SilentlyContinue |
        Where-Object { $_.LocalPort -ge 30000 -and $_.LocalPort -lt 30100 })
}

# Only one session at a time may decide to start the editor.
$Mutex = New-Object System.Threading.Mutex($false, 'Local\RTS_AgentEditor')
try { [void]$Mutex.WaitOne() } catch [System.Threading.AbandonedMutexException] { }
try {
    $Found = Get-SharedEditor
    if ($Found) {
        $EditorId = [int]$Found.ProcessId
        Write-Output "Shared editor already running (PID $EditorId)."
    } else {
        $Owner = @(& (Join-Path $PSScriptRoot 'status.ps1'))
        if ($Owner[0] -ne 'AWAY') {
            Write-Output "Not starting the shared editor: $($Owner -join ' ')"
            return
        }
        $Command = "`"$Editor`" `"$Project`" -nullrhi -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab -abslog=`"$Log`""
        # Created through WMI so the editor outlives the session that started it.
        $Created = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ CommandLine = $Command }
        if ($Created.ReturnValue -ne 0) { throw "Could not start the editor (code $($Created.ReturnValue))." }
        $EditorId = [int]$Created.ProcessId
        Write-Output "Starting the shared editor (PID $EditorId)."
    }

    $Deadline = (Get-Date).AddMinutes(8)
    while (-not (Test-Serving $EditorId)) {
        if (-not (Get-Process -Id $EditorId -ErrorAction SilentlyContinue)) { throw "The editor exited. See $Log" }
        if ((Get-Date) -gt $Deadline) { throw "No MCP server after 8 minutes. See $Log" }
        Start-Sleep -Seconds 5
    }
    Write-Output "MCP server is up. If your uecp connector shows as failed, reconnect it."
} finally {
    $Mutex.ReleaseMutex()
}
