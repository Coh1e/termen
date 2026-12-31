# CTest treats skipped tests as a successful command. Check every result and require a few independent sentinels.
param([Parameter(Mandatory)][string]$Report, [Parameter(Mandatory)][string]$Expected)
$ErrorActionPreference = 'Stop'
[xml]$document = Get-Content -LiteralPath $Report -Raw -Encoding utf8
$cases = @($document.testsuite.testcase)
$names = @($cases | ForEach-Object { $_.name })
if (!$cases.Count -or $names -contains '' -or ($names | Sort-Object -Unique).Count -ne $cases.Count -or
    $document.testsuite.tests -ne [string]$cases.Count -or
    $document.testsuite.failures -ne '0' -or $document.testsuite.skipped -ne '0') {
    throw "$Report has empty, duplicate or inconsistent results"
}
foreach ($name in $Expected.Split('|')) {
    if ($names -cnotcontains $name) { throw "$Report missing $name" }
}
foreach ($case in $cases) {
    if ($case.status -cne 'run' -or $case.SelectSingleNode('skipped|failure|error')) {
        throw "$Report requires a passing result for $($case.name)"
    }
}
Write-Output "Verified $($cases.Count) tests in $Report"
