$ErrorActionPreference='Stop'
# S82b: split the packed ScriptsN.cpp into per-script .cpp files named after
# the registered script names (from Assets.cpp AddScript entries) + the
# prefix grouping for the unregistered internal helpers. No GML needed.
$gen="C:\Users\Administrator\Desktop\mi_integration\Mine-imator\CppProject\Generated"

# 1. the script registry from Assets.cpp: scriptName -> the C++ function
$reg=@{}
foreach($m in (Select-String -Path "$gen\Assets.cpp" -Pattern 'AddScript\((\w+),\s*\{')){
  $reg[$m.Matches[0].Groups[1].Value]=$m.Matches[0].Groups[1].Value
}
Write-Host ("registered scripts: " + $reg.Count)

# 2. parse every ScriptsN.cpp into the top-level function blocks
$blocks=New-Object System.Collections.ArrayList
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
      # attribution: the registered name match, else the name-prefix group
      $script="misc"
      if($reg.ContainsKey($fnName)){ $script=$fnName }
      elseif($fnName -match '^(xr_bridge|lib_xr_bridge)'){ $script="XrBridge" }
      elseif($fnName -match '^xr_anim_dump'){ $script="XrAnimDump" }
      elseif($fnName -match '^xr_auto_export'){ $script="XrAutoExport" }
      elseif($fnName -match '^xr_export_probe'){ $script="XrExportProbe" }
      elseif($fnName -match '^xr_geo_dump'){ $script="XrGeoDump" }
      else { $script=$fnName }
      [void]$blocks.Add(@{script=$script; fn=$fnName; file=$sf.Name; lines=$lines[$i..$j]})
      $i=$j+1
    } else { $i++ }
  }
}
Write-Host ("total function blocks: " + $blocks.Count)
$groups = $blocks | Group-Object { $_.script } | Sort-Object Name
Write-Host ("script groups: " + $groups.Count)
$groups | ForEach-Object { Write-Host ("  " + $_.Name + ": " + $_.Count + " blocks") }
