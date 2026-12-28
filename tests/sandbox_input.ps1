# Run the archived input probe against both public entry points. Only the
# fresh artifact directory is writable from the guest.
param(
    [Parameter(Mandatory)][string]$Probe,
    [Parameter(Mandatory)][string]$Child,
    [Parameter(Mandatory)][string]$App,
    [Parameter(Mandatory)][string]$Capture
)
$ErrorActionPreference = 'Stop'
& "$PSScriptRoot/require_schedule.ps1"
$cli = Join-Path (Get-AppxPackage MicrosoftWindows.WindowsSandbox).InstallLocation 'wsb.exe'
$id = [guid]::NewGuid().ToString()
$results = (New-Item -ItemType Directory -Path "legacy-input-$id").FullName
$stage = [IO.Directory]::CreateTempSubdirectory('termole-input-').FullName
$files = @{'probe.exe'=$Probe; 'child.exe'=$Child; 'termole.exe'=$App; 'capture.ps1'=$Capture}
$config = '<Configuration><Networking>Disable</Networking><ClipboardRedirection>Disable</ClipboardRedirection><AudioInput>Disable</AudioInput><VideoInput>Disable</VideoInput></Configuration>'
$started = $false

function Invoke-GuestInputCommand([string]$Command) {
    $raw = & $cli exec --id $id -r ExistingLogin -c "cmd.exe /d /c cd /d C:\Windows\Temp && $Command" --raw
    if ($LASTEXITCODE) { throw "Sandbox command failed: $raw" }
    $code = ($raw | ConvertFrom-Json).ExitCode
    if ($code -isnot [int] -and $code -isnot [long]) { throw "Missing exit code: $raw" }
    return $code
}

try {
    foreach ($name in $files.Keys) {
        Copy-Item -LiteralPath $files[$name] -Destination "$stage\$name"
    }
    & $cli start --id $id --config $config --raw
    if ($LASTEXITCODE) { throw 'Could not start Windows Sandbox' }
    $started = $true
    Start-Process -FilePath $cli -ArgumentList @('connect','--id',$id) -WindowStyle Hidden
    & $cli share --id $id -f $stage -s C:\TermoleTests
    if ($LASTEXITCODE) { throw 'Could not share the read-only probe folder' }
    for ($i = 0; $i -lt 30; $i++) {
        Start-Sleep -Seconds 2
        & $cli exec --id $id -r ExistingLogin -c 'cmd.exe /d /c exit 0' --raw *> $null
        if (!$LASTEXITCODE) { break }
    }
    if ($LASTEXITCODE) { throw 'Sandbox login timed out' }
    & $cli share --id $id -f $results -s C:\Results -w
    if ($LASTEXITCODE) { throw 'Could not share the empty output directory' }
    if (Invoke-GuestInputCommand 'copy /y C:\TermoleTests\* .') { throw 'Could not stage probes' }

    $failed = $false
    foreach ($mode in 'input-interaction','input-standalone') {
        $code = Invoke-GuestInputCommand "probe.exe --mode $mode --app C:\Windows\Temp\termole.exe --input-child C:\Windows\Temp\child.exe --powershell C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe --capture C:\Windows\Temp\capture.ps1 --artifacts C:\Windows\Temp\$mode >C:\Results\$mode.txt 2>&1"
        $copy = Invoke-GuestInputCommand "mkdir C:\Results\$mode && copy /y $mode\*.png C:\Results\$mode\ && copy /y $mode\$mode-work\input.log C:\Results\$mode\"
        $frames = @(Get-ChildItem -LiteralPath "$results\$mode" -Filter '*.png' -File).Count
        Write-Output "$mode exit=$code export=$copy frames=$frames artifacts=$results"
        if ($code -or $copy -or $frames -ne 27) {
            $failed = $true
            Select-String -LiteralPath "$results\$mode.txt" -Pattern '^FAIL:'
        }
    }
    if ($failed) { throw 'Historical window input checks failed' }
} finally {
    if ($started) {
        & $cli stop --id $id
        if ($LASTEXITCODE) { throw "Unable to close test sandbox $id" }
    }
    foreach ($name in $files.Keys) {
        Remove-Item -LiteralPath "$stage\$name" -ErrorAction SilentlyContinue
    }
    Remove-Item -LiteralPath $stage
}
