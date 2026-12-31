#requires -Version 5.1
<#
.SYNOPSIS
Capture an HWND with PrintWindow and report tolerant non-background pixel
statistics.

.DESCRIPTION
Writes a PNG of the window and prints (or writes next to the PNG) simple
statistics that a test can assert on:

  captured     1 when PrintWindow reported success
  width        captured bitmap width in pixels
  height       captured bitmap height in pixels
  colors          number of distinct RGB values
  background      most frequent RGB value (the window background)
  inkPixels       pixels whose strongest channel differs from the background
  inkRatio        inkPixels / (width * height)
  strongPixels    pixels whose strongest channel differs by >= 96
  bandStrongPixels strong pixels inside the optional row band

"ink" deliberately tolerates font antialiasing, theme colours and DPI: it
counts a pixel as text/foreground when its strongest channel differs from the
most frequent background by at least 24. "strong" uses 96 so a filled selection
highlight is distinguishable from glyph antialiasing; both are reported, not
asserted. The script never asserts what the pixels mean; callers decide the
threshold. A blank window has one colour and zero ink.

The window size is taken from GetWindowRect unless -Width/-Height are given.
Passing the size explicitly is more reliable from a DPI-unaware caller.

.EXAMPLE
build\termen_check.exe -- pwsh -NoProfile -File scripts/capture-window.ps1 `
  -Hwnd 0x000A1234 -OutputPath out\view.png -Width 1000 -Height 640

.EXAMPLE
build\termen_check.exe -- pwsh -NoProfile -File scripts/capture-window.ps1 `
  -Hwnd 12345678 -OutputPath out\view.png -StatsPath out\view.txt -Quiet
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Hwnd,

    [Parameter(Mandatory = $true)]
    [string]$OutputPath,

    [int]$Width = 0,
    [int]$Height = 0,

    [string]$StatsPath,
    [int]$BandTop = -1,
    [int]$BandBottom = -1,
    [string]$TempPath,
    [switch]$Quiet
)

$ErrorActionPreference = 'Stop'

& "$PSScriptRoot/../tests/require_schedule.ps1"
$tool = Join-Path (Split-Path $env:TERMOLE_CHECK_RUNNER) 'termen_capture.exe'
$OutputPath = [IO.Path]::GetFullPath($OutputPath)
[void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($OutputPath))
$lines = & $tool window $Hwnd $OutputPath $Width $Height $BandTop $BandBottom
if ($LASTEXITCODE) { throw "Cannot capture window $Hwnd" }
if ($StatsPath) {
    $StatsPath = [IO.Path]::GetFullPath($StatsPath)
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($StatsPath))
    [IO.File]::WriteAllLines($StatsPath,[string[]]$lines,[Text.Encoding]::ASCII)
}
if (!$Quiet) {
    $lines
    "png=$OutputPath"
}
