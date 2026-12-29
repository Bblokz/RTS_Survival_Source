# How many round 6 files can be opened by us alone (nobody else has them open)? free6.ps1 [-Wait minutes]
param([int]$Wait = 0)
$r = 'D:\UE5Projects\RTS_Survival\Content\RTS_Survival\Blueprints\Environment\Velbert\Heath'
$end = (Get-Date).AddMinutes($Wait)
do {
  $held = @(); $n = 0
  Get-ChildItem $r -Recurse -Filter *.uasset | Where-Object { $_.BaseName -match '_r6$|_n6$|Heath_Mats|M_VEL_Cap|MI_VEL_Lip|MI_VEL_Mats|MI_VEL_Wall6' } | ForEach-Object {
    $n++; $b = $_.BaseName; try { $f = [IO.File]::Open($_.FullName, 'Open', 'ReadWrite', 'None'); $f.Close() } catch { $held += $b } }
  if ($held.Count -eq 0 -or (Get-Date) -ge $end) { break }
  Start-Sleep 10
} while ($true)
"{0} files, held {1} {2} at {3:HH:mm:ss}" -f $n, $held.Count, (($held | Select-Object -First 4) -join ' '), (Get-Date)
if ($held.Count) { exit 1 } else { exit 0 }
