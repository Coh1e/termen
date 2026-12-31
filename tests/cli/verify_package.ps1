# Only delivery metadata belongs here. CLI observations come from cli_contract.
param([Parameter(Mandatory)][string]$Exe, [Parameter(Mandatory)][string]$Report,
      [Parameter(Mandatory)][string]$Reference)
$ErrorActionPreference = 'Stop'
$exeFile = Get-Item -LiteralPath $Exe
$digest = (Get-FileHash -LiteralPath $Exe -Algorithm SHA256).Hash
if ((Get-Content -LiteralPath "$Exe.sha256" -Raw).Trim() -ne "$digest  termen.exe" -or
    @(Get-ChildItem -LiteralPath $exeFile.DirectoryName -Force).Count -ne 2) {
    throw "Invalid package contents or checksum for $Exe"
}
$version = $exeFile.VersionInfo
$cases = Get-Content -LiteralPath $Report -Raw -Encoding utf8 | ConvertFrom-Json

if (!$cases -or ($cases.name | Sort-Object -CaseSensitive -Unique).Count -ne $cases.Count -or
    (Get-FileHash -LiteralPath $Report).Hash -ne (Get-FileHash -LiteralPath $Reference).Hash) {
    throw 'Duplicate cases or different CLI observations in the package and build'
}
$banner = @($cases | Where-Object name -CEQ 'version')
if ($banner.Count -ne 1 -or !$version.FileVersion -or
    $version.FileVersion -cne $version.ProductVersion -or
    $banner[0].stdout.Split("`n")[0].Trim() -cne "Termen $($version.FileVersion)") {
    throw "Incomplete contract or mismatched CLI and PE versions for $Exe"
}
