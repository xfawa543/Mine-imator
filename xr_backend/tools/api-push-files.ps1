param(
	[Parameter(Mandatory=$true)][string[]]$Files,   # the absolute file paths
	[Parameter(Mandatory=$true)][string[]]$RepoPaths # the matching repo-relative paths
)
# api-push-files.ps1
# Pushes the given files to the repo master via the GitHub API (blobs -> tree -> commit -> ref).
# Usage: pwsh api-push-files.ps1 -Files a.cpp,b.gml -RepoPaths "CppProject/x.cpp","GmProject/y.gml"
$ErrorActionPreference='Stop'
$tok=(Get-Content "$env:TEMP\opencode\eyexr\gh_token.txt" -Raw).Trim()
$h=@{Authorization="Bearer $tok"; "User-Agent"="xfawa"; Accept="application/vnd.github+json"}
$repo="https://api.github.com/repos/xfawa543/Mine-imator"
$ref=Invoke-RestMethod -Uri "$repo/git/refs/heads/master" -Headers $h -TimeoutSec 60
$head=$ref.object.sha
$c=Invoke-RestMethod -Uri "$repo/git/commits/$head" -Headers $h -TimeoutSec 60
$baseTree=$c.tree.sha
Write-Host ("head: " + $head.Substring(0,10))
$items=@()
for($i=0;$i -lt $Files.Count;$i++){
  $content=[Convert]::ToBase64String([IO.File]::ReadAllBytes($Files[$i]))
  $b=Invoke-RestMethod -Uri "$repo/git/blobs" -Method Post -Headers $h -Body (@{content=$content; encoding="base64"} | ConvertTo-Json) -ContentType "application/json" -TimeoutSec 60
  $items += @{path=$RepoPaths[$i]; mode="100644"; type="blob"; sha=$b.sha}
  Write-Host ("blob " + (Split-Path $Files[$i] -Leaf) + ": " + $b.sha.Substring(0,10))
}
$tb=@{base_tree=$baseTree; tree=$items} | ConvertTo-Json -Depth 5
$tree=Invoke-RestMethod -Uri "$repo/git/trees" -Method Post -Headers $h -Body $tb -ContentType "application/json" -TimeoutSec 60
$cb=@{message="update via api-push-files"; tree=$tree.sha; parents=@($head)} | ConvertTo-Json -Depth 4
$nc=Invoke-RestMethod -Uri "$repo/git/commits" -Method Post -Headers $h -Body $cb -ContentType "application/json" -TimeoutSec 60
Invoke-RestMethod -Uri "$repo/git/refs/heads/master" -Method Patch -Headers $h -Body (@{sha=$nc.sha; force=$false} | ConvertTo-Json) -ContentType "application/json" -TimeoutSec 60 | Out-Null
Write-Host ("pushed: " + $nc.sha.Substring(0,10))
