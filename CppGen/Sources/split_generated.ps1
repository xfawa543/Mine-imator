$ErrorActionPreference='Stop'
# S82: split the packed Generated/ScriptsN.cpp files into per-script .cpp
# files named after their GML source script. Function -> script attribution
# comes from the .gml sources themselves (each script dir = one script,
# the functions declared inside it belong to it).
$gen="C:\Users\Administrator\Desktop\mi_integration\Mine-imator\CppProject\Generated"
$gmlRoot="C:\Users\Administrator\Desktop\mi_integration\Mine-imator\GmProject\scripts"

# 1. function-name -> script-name map (from the .gml sources)
$funcMap=@{}
Get-ChildItem $gmlRoot -Directory | ForEach-Object {
  $scriptName=$_.Name
  $gmlFile=Join-Path $_.FullName ($scriptName+".gml")
  if(Test-Path $gmlFile){
    foreach($m in (Select-String -Path $gmlFile -Pattern '^\s*function\s+(\w+)')){
      $fn=$m.Matches[0].Groups[1].Value
      if(-not $funcMap.ContainsKey($fn)){ $funcMap[$fn]=$scriptName }
    }
  }
}
Write-Host ("function->script map: " + $funcMap.Count + " functions")

# 2. parse every Scripts*.cpp into the top-level blocks
$allBlocks=New-Object System.Collections.ArrayList
foreach($sf in (Get-ChildItem $gen -Filter "Scripts*.cpp" | Sort-Object Name)){
  $lines=[string[]](Get-Content $sf.FullName)
  $i=0
  while($i -lt $lines.Count){
    $l=$lines[$i]
    if($l -match '^\t(RealType|VarType|StringType|BoolType|IntType|ArrType|void)\s+(\w+)\('){
      $fnName=$Matches[2]
      $depth=0; $j=$i
      while($j -lt $lines.Count){
        $cl=[regex]::Replace($lines[$j],'"(?:[^"\\]|\\.)*"','""')
        $cl=[regex]::Replace($cl,'//.*$','')
        $depth += ([regex]::Matches($cl,'\{')).Count
        $depth -= ([regex]::Matches($cl,'\}')).Count
        if($depth -le 0 -and $j -gt $i){ break }
        $j++
      }
      $script="unknown"
      if($funcMap.ContainsKey($fnName)){ $script=$funcMap[$fnName] }
      [void]$allBlocks.Add(@{script=$script; fn=$fnName; lines=$lines[$i..$j]})
      $i=$j+1
    } else { $i++ }
  }
}
Write-Host ("total blocks: " + $allBlocks.Count)
$unknown=@($allBlocks | Where-Object { $_.script -eq "unknown" })
Write-Host ("unknown-script blocks: " + $unknown.Count)
$unknown | Select-Object -First 10 | ForEach-Object { Write-Host ("  ? " + $_.fn) }
