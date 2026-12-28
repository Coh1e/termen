#Requires -Version 7.3
# Recheck the private-desktop probes without the host's text services.
# Guest exit codes are independent evidence. Never overwrite the host CTest log.
param(
    [Parameter(Mandatory)][string]$Build,
    [Parameter(Mandatory)][string]$ClinkDir,
    [string]$Configuration = 'Release',
    [string]$Package
)
$ErrorActionPreference = 'Stop'
& "$PSScriptRoot/require_schedule.ps1"
$Build = (Resolve-Path -LiteralPath $Build).Path
$names = @(
    'windows_osc52','windows_osc52_dialog','windows_ime','windows_dialog',
    'windows_dialog_app','windows_words','control_keys','windows_clink_exe',
    'windows_history_powershell_exe','windows_history_powershell_exe_bound',
    'windows_history_pwsh_exe','windows_history_pwsh_exe_bound'
)
$listing = & ctest --test-dir $Build -C $Configuration --show-only=json-v1
if ($LASTEXITCODE) { throw 'CTest inventory failed' }
$tests = ($listing | ConvertFrom-Json).tests
$cases = foreach ($name in $names) {
    $test = @($tests | Where-Object name -eq $name)
    if ($test.Count -ne 1) { throw "Expected one CTest entry for $name" }
    $command = $test[0].command
    $limit = ($test[0].properties | Where-Object name -eq TIMEOUT).value
    if (!$command -or !$limit) { throw "Missing command or timeout for $name" }
    $arguments = foreach ($arg in ($command | Select-Object -Skip 1)) {
        if ([IO.Path]::GetFileName($arg) -eq 'termole.exe') { 'C:\Windows\Temp\termole.exe' }
        else { $arg }
    }
    [pscustomobject]@{Name=$name; Image=$command[0]; Arguments=@($arguments); Limit=$limit}
}
$dir = Split-Path $cases[0].Image
if (!$Package) { $Package = Join-Path $dir 'termole.exe' }
$cli = Join-Path (Get-AppxPackage MicrosoftWindows.WindowsSandbox).InstallLocation 'wsb.exe'
$id = [guid]::NewGuid().ToString()
$stage = [IO.Directory]::CreateTempSubdirectory('termole-input-').FullName
$started = $false
function Invoke-GuestProbe([string]$Command) {
    $reply = & $cli exec --id $id -r ExistingLogin -c $Command --raw
    if ($LASTEXITCODE) { throw "Sandbox command failed $reply" }
    $status = ($reply | ConvertFrom-Json).ExitCode
    if ($status -isnot [int] -and $status -isnot [long]) { throw "Missing exit code $reply" }
    return $status
}
try {
    foreach ($image in ($cases.Image | Sort-Object -Unique)) {
        Copy-Item -LiteralPath $image -Destination $stage
    }
    Copy-Item -LiteralPath $Package -Destination "$stage/termole.exe"
    Write-Output "Termole SHA256 $((Get-FileHash "$stage/termole.exe").Hash)"
    foreach ($file in 'osc-decision.js','dialog-error.js') {
        Copy-Item -LiteralPath "$Build/$file" -Destination $stage
    }
    $dialog = Get-Content -LiteralPath "$Build/dialog-test.toml" -Raw
    if ($dialog -notmatch "(?m)^paste='([^']+)'") { throw 'Missing paste fixture' }
    Copy-Item -LiteralPath $Matches[1] -Destination "$stage/paste.js"
    $dialog.Replace($Matches[1],'C:/Windows/Temp/paste.js') | Set-Content "$stage/dialog-test.toml"
    foreach ($file in 'clink_x64.exe','clink_dll_x64.dll','clink.lua','_default_settings','_default_inputrc') {
        Copy-Item -LiteralPath "$ClinkDir/$file" -Destination $stage
    }
    '@clink_x64.exe %*' | Set-Content "$stage/clink.cmd" -Encoding ascii
    $cases | Select-Object Name,@{n='Image';e={Split-Path $_.Image -Leaf}},Arguments,Limit |
        ConvertTo-Json -Depth 4 | Set-Content "$stage/cases.json"
    @'
param([int]$Index)
$ErrorActionPreference = 'Stop'
Set-Location C:\Windows\Temp
$env:PATH = "$PWD;$PWD\ps;$env:PATH"
$env:TERMOLE_HISTORY_EXE = "$PWD\termole.exe"
$case = (Get-Content cases.json -Raw | ConvertFrom-Json)[$Index]
$si = [Diagnostics.ProcessStartInfo]::new("$PWD\$($case.Image)")
$si.WorkingDirectory = $PWD.Path
# Let each shell discover its own bundled PSReadLine, as with a native CTest parent.
$null = $si.Environment.Remove('PSModulePath')
foreach ($arg in $case.Arguments) { $si.ArgumentList.Add($arg) }
$clock = [Diagnostics.Stopwatch]::StartNew()
$process = [Diagnostics.Process]::Start($si)
$process.WaitForExit()
if ($process.ExitCode) { exit $process.ExitCode }
if ($clock.Elapsed.TotalSeconds -gt $case.Limit) { exit 124 }
exit 0
'@ | Set-Content "$stage/check.ps1"
    $config = '<Configuration><Networking>Disable</Networking><ClipboardRedirection>Disable</ClipboardRedirection><AudioInput>Disable</AudioInput><VideoInput>Disable</VideoInput></Configuration>'
    & $cli start --id $id --config $config --raw
    if ($LASTEXITCODE) { throw 'Sandbox startup failed' }
    $started = $true
    Start-Process -FilePath $cli -ArgumentList @('connect','--id',$id) -WindowStyle Hidden
    & $cli share --id $id -f $stage -s C:\TermoleTests
    if ($LASTEXITCODE) { throw 'Probe share failed' }
    & $cli share --id $id -f $PSHOME -s C:\TermolePowerShell
    if ($LASTEXITCODE) { throw 'PowerShell runtime share failed' }
    for ($i=0; $i -lt 30; ++$i) {
        Start-Sleep -Seconds 2
        & $cli exec --id $id -r ExistingLogin -c 'cmd.exe /d /c exit 0' --raw *> $null
        if (!$LASTEXITCODE) { break }
    }
    if ($LASTEXITCODE) { throw 'Sandbox login timed out' }
    $copy = 'cmd.exe /d /c cd /d C:\Windows\Temp && copy /y C:\TermoleTests\* . && xcopy /q /y /i /e C:\TermolePowerShell ps'
    if ((Invoke-GuestProbe $copy) -ne 0) { throw 'Guest staging failed' }
    $failed = 0
    for ($i=0; $i -lt $cases.Count; ++$i) {
        $code = Invoke-GuestProbe "C:\Windows\Temp\ps\pwsh.exe -NoProfile -File C:\Windows\Temp\check.ps1 $i"
        Write-Output "$($cases[$i].Name) exit=$code"
        if ($code) { ++$failed }
    }
    if ($failed) { throw "$failed private desktop tests failed" }
} finally {
    if ($started) {
        & $cli stop --id $id
        if ($LASTEXITCODE) { throw "Sandbox shutdown failed for $id" }
    }
    # Only files staged directly by this invocation. Both guest shares are read-only.
    Get-ChildItem -LiteralPath $stage -File | Remove-Item
    Remove-Item -LiteralPath $stage
}
