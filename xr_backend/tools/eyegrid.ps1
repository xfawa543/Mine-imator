param([string]$bmp)
$bytes = [System.IO.File]::ReadAllBytes($bmp)
$off = [BitConverter]::ToInt32($bytes,10); $w = [BitConverter]::ToInt32($bytes,18); $h = [BitConverter]::ToInt32($bytes,22)
Write-Output ("frame {0}x{1}" -f $w, $h)
# the eye region: 4K x1500-2300, y950-1350 (the both-eye strip)
# the grid: 2x2-pixel cells = 400x200 cells -> too many; use 4x4 cells = 200x100
# dump as the text: each cell = the 2-hex-digit R value (the stripes = the R pattern)
$x0=1500; $x1=2300; $y0=950; $y1=1350
$gw = [math]::Floor(($x1-$x0)/4); $gh = [math]::Floor(($y1-$y0)/4)
Write-Output ("grid: {0}x{1} cells (4x4 px each, R channel)" -f $gw, $gh)
for($gy=0; $gy -lt $gh; $gy++){
  $line = ""
  for($gx=0; $gx -lt $gw; $gx++){
    $s=0; $n=0
    for($dy=0; $dy -lt 4; $dy+=2){
      $y = $y0 + $gy*4 + $dy
      $row = $off + [long](($h-1-$y)*$w*4)
      for($dx=0; $dx -lt 4; $dx+=2){
        $x = $x0 + $gx*4 + $dx
        $i=$row+[long]($x*4)
        $s += $bytes[$i+2]; $n++
      }
    }
    $v = [math]::Round($s/$n)
    $line += if($v -gt 200){"F"} elseif($v -gt 150){"E"} elseif($v -gt 120){"D"} elseif($v -gt 100){"C"} elseif($v -gt 80){"B"} elseif($v -gt 60){"A"} elseif($v -gt 45){"9"} elseif($v -gt 30){"8"} elseif($v -gt 20){"7"} elseif($v -gt 12){"6"} elseif($v -gt 6){"5"} elseif($v -gt 2){"4"} else{"."}
  }
  if($gy % 2 -eq 0){ Write-Output ("{0,4}|{1}" -f ($gy*4+$y0), $line) }
}
Write-Output "legend: F=255+ E=150+ D=120+ C=100+ B=80+ A=60+ 9=45+ 8=30+ 7=20+ 6=12+ 5=6+ 4=2+ .=0-2 (R channel, 0=black 255=white)"
