# Export mockup boards to 1080x720 PNGs (and @2x) with headless Edge.
# Requires the preview server: python -m http.server 8731 --bind 127.0.0.1 (repo root).
#   .\export.ps1                                   # v1 boards
#   .\export.ps1 -Page master-spark-ui-v2.html -Boards reso,modal,kit -Prefix v2-
param(
    [string]$Page = 'master-spark-ui.html',
    [string[]]$Boards = @('shell', 'reso', 'modal', 'kit'),
    [string]$Prefix = ''
)
$base = "http://127.0.0.1:8731/docs/ui-redesign/mockups/$Page"
$edge = @("${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe") |
    Where-Object { Test-Path $_ } | Select-Object -First 1
$out = Join-Path $PSScriptRoot 'png'
New-Item -ItemType Directory -Force $out | Out-Null
$profileDir = Join-Path $env:TEMP 'ms-mockup-edge'
foreach ($skin in 'graphite', 'porcelain') {
    foreach ($board in $Boards) {
        foreach ($scale in 1, 2) {
            $suffix = if ($scale -eq 2) { '@2x' } else { '' }
            $file = Join-Path $out "$Prefix$board-$skin$suffix.png"
            & $edge --headless=new --disable-gpu --hide-scrollbars --user-data-dir="$profileDir" `
                --force-device-scale-factor=$scale --window-size=1080,720 --virtual-time-budget=3000 `
                --screenshot="$file" "$base`?board=$board&skin=$skin" 2>$null | Out-Null
            Write-Output $file
        }
    }
}
