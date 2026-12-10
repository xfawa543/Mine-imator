param([string]$timing)
$lines = Get-Content $timing
# collect in the file order: the ts f N = the timestamp before the frame N
$recs = New-Object System.Collections.Generic.List[object]
foreach($l in $lines){
  if($l -match "^ts f(\d+) (\d+)"){
    $recs.Add([pscustomobject]@{ n=[int]$Matches[1]; ts=[double]$Matches[2]; t=-1.0; draws=-1 })
  }
  elseif($l -match "^frame (\d+): (\d+) draws, (\d+) ms,"){
    if($recs.Count -gt 0){ $recs[$recs.Count-1].t = [double]$Matches[3]; $recs[$recs.Count-1].draws = [int]$Matches[2] }
  }
}
# segment by n==0
$segs = New-Object System.Collections.Generic.List[int]
for($i=0; $i -lt $recs.Count; $i++){ if($recs[$i].n -eq 0){ $segs.Add($i) } }
Write-Output ("runs: {0}" -f $segs.Count)
if($segs.Count -eq 0){ return }
$s0 = $segs[$segs.Count-1]
$e0 = if($segs.Count -gt 1){ $segs[$segs.Count-1] } else { $recs.Count }
$last = $recs[$s0..($recs.Count-1)]
Write-Output ("last run frames: {0}" -f $last.Count)
# the wall: the ts deltas between the consecutive frames
for($i=0; $i -lt ($last.Count-1); $i++){
  $last[$i] | Add-Member -NotePropertyName wall -NotePropertyValue (($last[$i+1].ts - $last[$i].ts)/10000000.0) -Force
}
$steady = $last | Where-Object { $_.n -ge 20 -and $_.wall }
$wt = $steady | Measure-Object -Property wall -Average -Maximum
Write-Output ("steady frames: {0}" -f $steady.Count)
Write-Output ("wall: avg={0}s max={1}s => {2} fps avg" -f [math]::Round($wt.Average,3), [math]::Round($wt.Maximum,3), [math]::Round(1/$wt.Average,2))
$bt = $steady | Measure-Object -Property t -Average -Maximum
Write-Output ("bridge t: avg={0} max={1} (log units)" -f [math]::Round($bt.Average,1), [math]::Round($bt.Maximum,1))
$walls = ($steady | Sort-Object wall | Select-Object -ExpandProperty wall)
$p50 = $walls[[int]($walls.Count*0.5)]; $p90 = $walls[[int]($walls.Count*0.9)]; $p99 = $walls[[int]($walls.Count*0.99)]
Write-Output ("wall p50={0}s p90={1}s p99={2}s" -f [math]::Round($p50,3), [math]::Round($p90,3), [math]::Round($p99,3))
$top = $steady | Sort-Object wall -Descending | Select-Object -First 10
Write-Output "slowest 10 (wall):"
foreach($f in $top){ Write-Output ("  f{0}: wall={1}s bridge={2} draws={3}" -f $f.n, [math]::Round($f.wall,3), [math]::Round($f.t,1), $f.draws) }
