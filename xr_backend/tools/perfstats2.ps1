param([string]$timing)
$lines = Get-Content $timing
# segment by the "frame 0:" lines (the run restarts)
$segs = New-Object System.Collections.Generic.List[object]
$cur = $null
$prevTs = -1.0
$pendingTs = -1.0
foreach($l in $lines){
  if($l -match "^ts f(\d+) (\d+)"){
    if($pendingTs -ge 0 -and $cur -ne $null -and $cur.Count -gt 0){ $cur[$cur.Count-1] | Add-Member -NotePropertyName wall -NotePropertyValue (($ts - $pendingTs)/10000000.0) -Force }
    $ts = [double]$Matches[2]
    if($pendingTs -ge 0 -and $cur -ne $null){ $pendingTs = $ts }
    $pendingTs = $ts
  }
  elseif($l -match "^frame (\d+): (\d+) draws, (\d+) ms, texCalls=(\d+)"){
    $n = [int]$Matches[1]
    if($n -eq 0){
      if($cur -ne $null -and $cur.Count -gt 5){ $segs.Add($cur) }
      $cur = New-Object System.Collections.Generic.List[object]
    }
    if($cur -ne $null){
      $cur.Add([pscustomobject]@{ n=$n; draws=[int]$Matches[2]; t=[double]$Matches[3]; tex=[int]$Matches[4] })
    }
  }
}
if($cur -ne $null -and $cur.Count -gt 5){ $segs.Add($cur) }
Write-Output ("runs found: {0}" -f $segs.Count)
$last = $segs[$segs.Count-1]
Write-Output ("last run: {0} frames" -f $last.Count)
$steady = $last | Where-Object { $_.n -ge 20 -and $_.wall }
$st = $steady | Measure-Object -Property t -Average -Maximum
Write-Output ("bridge t: avg={0} max={1}" -f [math]::Round($st.Average,1), [math]::Round($st.Maximum,1))
$wt = $steady | Measure-Object -Property wall -Average -Maximum
Write-Output ("wall interval: avg={0}s max={1}s => {2} fps" -f [math]::Round($wt.Average,3), [math]::Round($wt.Maximum,3), [math]::Round(1/$wt.Average,2))
$sorted = $steady | Sort-Object wall -Descending | Select-Object -First 12
Write-Output "slowest 12 by wall:"
foreach($f in $sorted){ Write-Output ("  f{0}: wall={1}s bridge_t={2}ms draws={3}" -f $f.n, [math]::Round($f.wall,3), [math]::Round($f.t/1000.0,1), $f.draws) }
# the percentiles of the wall
$walls = ($steady | Where-Object { $_.wall -gt 0 } | Sort-Object wall | Select-Object -ExpandProperty wall)
if($walls.Count -gt 10){
  $p50 = $walls[[int]($walls.Count*0.5)]; $p90 = $walls[[int]($walls.Count*0.9)]; $p99 = $walls[[int]($walls.Count*0.99)]
  Write-Output ("wall percentiles: p50={0}s p90={1}s p99={2}s" -f [math]::Round($p50,3), [math]::Round($p90,3), [math]::Round($p99,3))
}
# the correlation: the bridge t vs the draws (the top decile)
$heavy = $last | Where-Object { $_.draws -ge 130 }
Write-Output ("draws>=130 frames: {0}" -f $heavy.Count)
$ht = $heavy | Measure-Object -Property t -Average
Write-Output ("  bridge t avg: {0}" -f [math]::Round($ht.Average,1))
