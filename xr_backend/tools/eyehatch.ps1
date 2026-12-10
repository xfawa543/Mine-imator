param([string]$bmp, [string]$bboxLog)
# the eyelid family's screen boxes from the bbox log
$lines = Get-Content $bboxLog
$boxes = @()
foreach($l in $lines){
  if($l -match "bbox f=450 d=(\d+) tex=(\d+) vc=(\d+) px=\[([-\d\.]+),([-\d\.]+)\] py=\[([-\d\.]+),([-\d\.]+)\]"){
    $px0=[double]$Matches[4]; $px1=[double]$Matches[5]; $py0=[double]$Matches[6]; $py1=[double]$Matches[7]
    # the 4K space -> the half (the XAA 2x supersample!)
    $px0/=2; $px1/=2; $py0/=2; $py1/=2
    # keep the eye-area boxes (the small ones, the upper half of the frame)
    if(($px1-$px0) -lt 800 -and ($py1-$py0) -lt 600 -and $py0 -lt 1500 -and $px0 -gt 800){
      $boxes += [pscustomobject]@{ d=[int]$Matches[1]; tex=[int]$Matches[2]; px0=$px0; px1=$px1; py0=$py0; py1=$py1 }
    }
  }
}
Write-Output ("eye-area boxes: {0}" -f $boxes.Count)
$bytes = [System.IO.File]::ReadAllBytes($bmp)
$off = [BitConverter]::ToInt32($bytes,10); $w = [BitConverter]::ToInt32($bytes,18); $h = [BitConverter]::ToInt32($bytes,22)
foreach($b in ($boxes | Select-Object -First 6)){
  $x0=[int][math]::Floor($b.px0); $x1=[int][math]::Ceiling($b.px1); $y0=[int][math]::Floor($b.py0); $y1=[int][math]::Ceiling($b.py1)
  $x0=[math]::Max(0,$x0); $y0=[math]::Max(0,$y0); $x1=[math]::Min($w,$x1); $y1=[math]::Min($h,$y1)
  # the per-column luminance inside this box: the stripe count = the sign changes of (v - mean)
  $cols = @()
  for($x=$x0; $x -lt $x1; $x++){
    $s=0.0; $n=0
    for($y=$y0; $y -lt $y1; $y+=2){
      $row = $off + [long](($h-1-$y)*$w*4); $i=$row+[long]($x*4)
      $s += ($bytes[$i]+$bytes[$i+1]+$bytes[$i+2])/3.0; $n++
    }
    $cols += ($s/$n)
  }
  $mean = ($cols | Measure-Object -Average).Average
  $swings = 0; $state = 0; $prev = $cols[0]
  foreach($v in $cols){
    if($state -ge 0 -and $v -lt $prev - 25){ $swings++; $state = -1 }
    elseif($state -le 0 -and $v -gt $prev + 25){ $swings++; $state = 1 }
    $prev = $v
  }
  # the colors inside: the dominant
  $rs=0;$gs=0;$bs=0;$n=0
  for($y=$y0; $y -lt $y1; $y+=2){
    $row = $off + [long](($h-1-$y)*$w*4)
    for($x=$x0; $x -lt $x1; $x+=2){ $i=$row+[long]($x*4); $rs+=$bytes[$i+2]; $gs+=$bytes[$i+1]; $bs+=$bytes[$i]; $n++ }
  }
  Write-Output ("d{0} px=[{1},{2}] py=[{3},{4}] colSwings={5} meanRGB=({6},{7},{8})" -f $b.d, $x0, $x1, $y0, $y1, $swings, [math]::Round($rs/$n), [math]::Round($gs/$n), [math]::Round($bs/$n))
}
