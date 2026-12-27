# Run the native clipboard or keyboard layout probe as the ordinary sandbox user.
# No clipboard redirection, host profiles or writable host folders.
param([Parameter(Mandatory)][string]$Probe, [switch]$Layout)
$name = if ($Layout) { 'keyboard layout' } else { 'clipboard' }
$ErrorActionPreference = 'Stop'
$cli = Join-Path (Get-AppxPackage MicrosoftWindows.WindowsSandbox).InstallLocation 'wsb.exe'
$id = [guid]::NewGuid().ToString()
$stage = [IO.Directory]::CreateTempSubdirectory('termole-clipboard-').FullName
$config = '<Configuration><Networking>Disable</Networking><ClipboardRedirection>Disable</ClipboardRedirection><AudioInput>Disable</AudioInput><VideoInput>Disable</VideoInput></Configuration>'
$started = $false
try {
    Copy-Item -LiteralPath $Probe -Destination "$stage/probe.exe"
    & $cli start --id $id --config $config --raw
    if ($LASTEXITCODE) { throw 'Could not start Windows Sandbox' }
    $started = $true
    Start-Process -FilePath $cli -ArgumentList @('connect','--id',$id) -WindowStyle Hidden
    & $cli share --id $id -f $stage -s C:\TermoleTests
    if ($LASTEXITCODE) { throw 'Could not share the read-only probe folder' }

    # ExistingLogin is unavailable until the first desktop connection completes.
    for ($i = 0; $i -lt 30; $i++) {
        Start-Sleep -Seconds 2
        & $cli exec --id $id -r ExistingLogin -c 'cmd.exe /d /c exit 0' --raw *> $null
        if (!$LASTEXITCODE) { break }
    }
    if ($LASTEXITCODE) { throw 'Sandbox login timed out' }
    # Execute from local storage, not the restricted mapped folder.
    $command = 'cmd.exe /d /c copy /y C:\TermoleTests\probe.exe C:\Windows\Temp\probe.exe && C:\Windows\Temp\probe.exe'
    if ($Layout) { $command += ' --layout' }
    $output = & $cli exec --id $id -r ExistingLogin -c $command --raw
    if ($LASTEXITCODE) { throw "Guest command failed: $output" }
    $result = $output | ConvertFrom-Json
    if ($result.ExitCode -isnot [int] -and $result.ExitCode -isnot [long]) {
        throw "Missing guest exit code: $output"
    }
    if ($result.ExitCode -ne 0) { throw "Native $name probe failed: $output" }
    Write-Output "Native $name probe passed in $id"
} finally {
    if ($started) {
        & $cli stop --id $id
        if ($LASTEXITCODE) { throw "Unable to close test sandbox $id" }
    }
    Remove-Item -LiteralPath "$stage/probe.exe" -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $stage
}
