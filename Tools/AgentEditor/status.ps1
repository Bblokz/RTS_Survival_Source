# What is the owner doing? Prints AWAY, WORKING, PLAYTESTING or HANDS_OFF, then what an agent may do.
# -Hook: used as a PreToolUse hook on the uecp MCP tools; exit code 2 blocks the call.
param([switch]$Hook)

$ProjectDir = 'D:\UE5Projects\RTS_Survival'
$SignalDir  = Join-Path $ProjectDir 'Saved\AgentSignal'
$Automated  = '-nullrhi|-unattended|-run=|-game\b|-ExecutePythonScript|-ExecCmds|-abslog'

$Editors = @(Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' OR Name='UnrealEditor-Win64-DebugGame.exe'" |
    Where-Object {
        # This project's main folder (not another worktree), or an editor opened through the project browser.
        ($_.CommandLine -match 'RTS_Survival\.uproject' -and $_.CommandLine -notmatch 'RTS_Shorts|RTS_WorldBuilder') -or
        ($_.CommandLine -notmatch '\.uproject')
    })

$Rank = @{ AWAY = 0; WORKING = 1; PLAYTESTING = 2; HANDS_OFF = 3 }
$State = 'AWAY'
$Note = ''
function Set-State([string]$New, [string]$Why) {
    if ($Rank[$New] -gt $Rank[$script:State]) { $script:State = $New; $script:Note = $Why }
}

foreach ($Editor in $Editors) {
    if ($Editor.CommandLine -match '-PIEVIACONSOLE') { Set-State 'PLAYTESTING' 'A standalone game is running.'; continue }
    if ($Editor.CommandLine -match $Automated) { continue }

    $File = Join-Path $SignalDir "editor_$($Editor.ProcessId).json"
    $Signal = $null
    if (Test-Path $File) { try { $Signal = Get-Content $File -Raw | ConvertFrom-Json } catch { } }

    $HasMcp = [bool](Get-NetTCPConnection -State Listen -OwningProcess $Editor.ProcessId -ErrorAction SilentlyContinue |
        Where-Object { $_.LocalPort -ge 30000 -and $_.LocalPort -lt 30100 })

    if (-not $Signal) {
        Set-State 'PLAYTESTING' "The owner's editor (PID $($Editor.ProcessId)) sends no signal (still starting, or opened before the signal existed), so assume play."
    } elseif ($Signal.hands_off) {
        Set-State 'HANDS_OFF' 'The owner pressed "Agents: HANDS OFF".'
    } elseif ($Signal.playing) {
        Set-State 'PLAYTESTING' 'The owner is in Play mode.'
    } else {
        $Mcp = if ($HasMcp) { 'It has MCP: use it.' } else { 'It has no MCP: use headless Python runs.' }
        Set-State 'WORKING' "The owner's editor is open (PID $($Editor.ProcessId)). $Mcp"
    }
}

$Advice = @{
    AWAY        = 'Use the shared NullRHI editor (ensure.ps1).'
    WORKING     = 'Do not keep the shared NullRHI editor open. Save only your own assets.'
    PLAYTESTING = 'No MCP. Only create new assets, with headless Python runs. Leave shared data for later.'
    HANDS_OFF   = 'Change no assets and make no MCP calls. Do other work and check again later.'
}[$State]

if ($Hook) {
    if ($State -eq 'PLAYTESTING' -or $State -eq 'HANDS_OFF') {
        [Console]::Error.WriteLine("Blocked: $State. $Note $Advice")
        exit 2
    }
    exit 0
}
Write-Output $State
if ($Note) { Write-Output $Note }
Write-Output $Advice
