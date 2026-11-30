$ErrorActionPreference='Continue'
$tok=(Get-Content "$env:TEMP\opencode\eyexr\gh_token.txt" -Raw).Trim()
$h=@{Authorization="Bearer $tok"; "User-Agent"="xfawa"}
$repo="https://api.github.com/repos/xfawa543/Mine-imator"
$runId=(Get-Content "$env:TEMP\opencode\eyexr\ci_run_id.txt" -Raw).Trim()
Write-Host ("watching run " + $runId)
$deadline=(Get-Date).AddMinutes(100)
while((Get-Date) -lt $deadline){
  Start-Sleep -Seconds 60
  try {
    $r=Invoke-RestMethod -Uri "$repo/actions/runs/$runId" -Headers $h -TimeoutSec 60
    if($r.status -eq "completed"){
      Write-Host ("completed: " + $r.conclusion)
      if($r.conclusion -eq "success"){
        $arts=Invoke-RestMethod -Uri "$repo/actions/runs/$runId/artifacts" -Headers $h -TimeoutSec 60
        foreach($a in $arts.artifacts){
          if($a.name -notmatch "manifest"){
            $zip="$env:TEMP\opencode\eyexr\ci_dl.zip"
            Invoke-WebRequest -Uri "https://api.github.com/repos/xfawa543/Mine-imator/actions/artifacts/$($a.id)/zip" -Headers $h -OutFile $zip -TimeoutSec 600
            if(Test-Path "$env:TEMP\opencode\eyexr\ci_app"){ Remove-Item "$env:TEMP\opencode\eyexr\ci_app" -Recurse -Force }
            Expand-Archive $zip "$env:TEMP\opencode\eyexr\ci_app" -Force
            Get-ChildItem "$env:TEMP\opencode\eyexr\ci_app" -Recurse -Filter "*.zip" | ForEach-Object { Expand-Archive $_.FullName "$($_.DirectoryName)\x" -Force }
            $exe=Get-ChildItem "$env:TEMP\opencode\eyexr\ci_app" -Recurse -Filter "Mine-imator.exe" | Select-Object -First 1
            if($exe){ Copy-Item $exe.FullName "C:\Users\Administrator\Desktop\mineimator\releases\Mine-imator_S4_d922b0b_s57\Mine-imator.exe" -Force; Write-Host ("DEPLOYED: " + (Get-Item "C:\Users\Administrator\Desktop\mineimator\releases\Mine-imator_S4_d922b0b_s57\Mine-imator.exe").LastWriteTime) }
          }
        }
      } else {
        $jobs=Invoke-RestMethod -Uri "$repo/actions/runs/$runId/jobs" -Headers $h -TimeoutSec 60
        $logReq=Invoke-WebRequest -Uri "$repo/actions/jobs/$($jobs.jobs[0].id)/logs" -Headers $h -TimeoutSec 120 -MaximumRedirection 5
        $logReq.Content | Out-File "$env:TEMP\opencode\eyexr\ci_failure.log" -Encoding utf8
        Write-Host "failure log saved"
      }
      break
    } else { Write-Host ((Get-Date -Format HH:mm:ss) + " " + $r.status) }
  } catch { Write-Host ("poll error: " + $_.Exception.Message) }
}
