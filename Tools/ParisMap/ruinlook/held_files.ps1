# held_files.ps1   how many live Paris assets another Unreal process has open (they cannot be saved then). Changes nothing. Exit 1 = some are held.
$n = 0; $held = @()
foreach ($d in 'Haussmann', 'ArcInvalides', 'Landmarks', 'Seine', 'Terrain\Meshes') {
  foreach ($f in Get-ChildItem "D:\UE5Projects\RTS_Survival\Content\RTS_Survival\Blueprints\Environment\Paris\$d" -Recurse -Filter *.uasset) {
    $n++
    try { $s = [IO.File]::Open($f.FullName, 'Open', 'ReadWrite', 'ReadWrite'); $s.Close() } catch { $held += $f.Name }
  }
}
"held files: $($held.Count) of $n $($held | Select-Object -First 5)"
if ($held.Count) { exit 1 }
