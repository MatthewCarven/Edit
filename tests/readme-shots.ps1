# Turns the README scenes that the end-to-end tests capture
# (build\pty\readme-*.html) into PNGs in docs\. Run `build.cmd pty` first.
# Needs Google Chrome or Microsoft Edge; it runs headless with a throwaway
# profile, so it doesn't touch your own browser profile.
#   pwsh tests\readme-shots.ps1

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$browser = @(
  'C:\Program Files\Google\Chrome\Application\chrome.exe',
  "$env:LOCALAPPDATA\Google\Chrome\Application\chrome.exe",
  'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe',
  'C:\Program Files\Microsoft\Edge\Application\msedge.exe'
) | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $browser) { throw 'readme-shots needs Google Chrome or Microsoft Edge' }

$shotProfile = Join-Path $env:TEMP 'edit-readme-shots'
New-Item -ItemType Directory -Force (Join-Path $root 'docs') | Out-Null

# The terminal is 120 x 30 cells; in Cascadia Mono 16px at line-height 1.15
# that's 1125 x 552 CSS pixels (1.15, not more, or thin gaps show between
# rows). Rendered at 2x for sharp text.
foreach ($name in 'readme-classic', 'readme-dark') {
  $html = Join-Path $root "build\pty\$name.html"
  if (-not (Test-Path $html)) { throw "$html is missing: run build.cmd pty first" }
  $png = Join-Path $root "docs\$name.png"
  $url = 'file:///' + (($html -replace '\\', '/') -replace ' ', '%20')
  if (Test-Path $png) { Remove-Item $png }
  $chromeArgs = @('--headless=new', '--disable-gpu', '--hide-scrollbars', '--no-first-run',
                  "--user-data-dir=`"$shotProfile`"", '--force-device-scale-factor=2',
                  '--window-size=1125,552', "--screenshot=`"$png`"", $url)
  Start-Process -FilePath $browser -ArgumentList $chromeArgs -Wait -WindowStyle Hidden
  if (-not (Test-Path $png)) { throw "no screenshot came out for $name" }
  Write-Output ("{0}  {1:N0} bytes" -f $png, (Get-Item $png).Length)
}
