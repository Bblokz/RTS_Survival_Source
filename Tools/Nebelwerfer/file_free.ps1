# Reports whether each asset file can be opened exclusively (no other process holds it).
param([string[]]$Paths)
foreach ($p in $Paths) {
  try { $s = [IO.File]::Open($p, 'Open', 'ReadWrite', 'None'); $s.Close(); "FREE $p" } catch { "HELD $p : $($_.Exception.InnerException.Message)" }
}
