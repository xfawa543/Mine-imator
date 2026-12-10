param([string]$timing)
$lines = Get-Content $timing
$frames = @()
$prevTs = -1
foreach($l in $lines){
  if($l -match "^frame (\d+): (\d+) draws, (\d+) ms, texCalls=(\d+) nonzero=(\d+) uvHits=(\d+) uvMiss=(\d+)"){
    $frames += [pscustomobject]@{ n=[int]$Matches[1]; draws=[int]$Matches[2]; t=[double]$Matches[3]; tex=[int]$Matches[4]; miss=[int]$Matches[7] }
  }
  elseif($l -match "^ts f(\d+) (\d+)"){
    $ts = [double]$Matches[2]
    if($prevTs -gt 0){
      $delta = ($ts - $prevTs) / 10000000.0
      if($frames.Count -gt 0){ $frames[$frames.Count-1] | Add-Member -NotePropertyName wall -NotePropertyValue $delta -Force }
    }
    $prevTs = $ts
  }
}
Write-Output ("frames total: {0}" -f $frames.Count)
$steady = $frames | Where-Object { $_.n -ge 20 }
Write-Output ("steady (frame 20+): {0}" -f $steady.Count)
$st = $steady | Measure-Object -Property t -Average -Maximum -Minimum
$med = $steady | Measure-Object -Property t -Median
Write-Output ("bridge render time: avg={0} med={1} max={2} min={3}" -f [math]::Round($st.Average,1), [math]::Round($med.Median,1), [math]::Round($st.Maximum,1), [math]::Round($st.Minimum,1))
$wt = $steady | Where-Object { $_.wall } | Measure-Object -Property wall -Average -Maximum
Write-Output ("wall frame interval (sec): avg={0} max={1} => throughput={2} fps" -f [math]::Round($wt.Average,3), [math]::Round($wt.Maximum,3), [math]::Round(1/$wt.Average,2))
$top = $steady | Sort-Object t -Descending | Select-Object -First 10
Write-Output "bridge slowest 10:"
foreach($f in $top){ Write-Output ("  f{0}: {1} ms, {2} draws, texCalls={3}" -f $f.n, [math]::Round($f.t,1), $f.draws, $f.tex) }
$d10 = $steady | Where-Object { $_.draws -ge 100 }
$d50 = $steady | Where-Object { $_.draws -ge 50 }
Write-Output ("draws>=50: {0} frames, avg {1} ms" -f $d50.Count, [math]::Round(($d50 | Measure-Object -Property t -Average).Average,1))
Write-Output ("draws>=100: {0} frames, avg {1} ms" -f $d10.Count, [math]::Round(($d10 | Measure-Object -Property t -Average).Average,1))
$missSum = ($steady | Measure-Object -Property miss -Sum).Sum
Write-Output ("uvMiss total: {0}" -f $missSum)
