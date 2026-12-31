# Run after bootstrapping termen_check in a clean Ninja Release tree.
# Keep expected names independent of CTest discovery so omissions fail.
#Requires -Version 7.3
param([string]$Build='build/ci')
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$Build=(Resolve-Path $Build).Path
$check=Join-Path $Build 'termen_check.exe'

function Test-Suite($Name, $Expected, [string[]]$Filter) {
    & $check @Filter --output-junit "$Name.xml"
    & "$PSScriptRoot/cli/verify_report.ps1" -Report "$Build/$Name.xml" -Expected $Expected
}

& $check --build --target cli_parser_test 2>&1 | Tee-Object "$Build/build.log"
Test-Suite parser 'cli_parser' -Filter '-R','^cli_parser$'

& $check --build 2>&1 | Tee-Object "$Build/build.log" -Append
Test-Suite fast 'cli_help|licenses|windows_cli_contract|config_cli' -Filter '-L','^cli$','-E','^cli_parser$'
Test-Suite integration 'windows_interactive_conpty|server_ready|hosted_io|hosted_streams|hosted_geometry' -Filter '-L','^(integration|hosted)$'

& $check --build --target release_artifact 2>&1 | Tee-Object "$Build/build.log" -Append
$exe="$Build/dist/termen.exe"
$report="$Build/contract.json"
& $check -- "$Build/cli_contract.exe" $exe $report
& "$PSScriptRoot/cli/verify_package.ps1" -Exe $exe -Report $report -Reference "$Build/windows-cli.json"
