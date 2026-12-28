# Run clipboard, layout or visible desktop probes as the ordinary sandbox user.
# No clipboard redirection, host profiles or writable host folders.
param(
    [Parameter(Mandatory)][string]$Probe, [switch]$Layout,
    [ValidateSet('desktop','desktop-fonts','hardware','warp')][string]$Visual,
    [string]$App, [string]$WindowConfig
)
$name = if ($Visual) { $Visual } elseif ($Layout) { 'keyboard layout' } else { 'clipboard' }
$ErrorActionPreference = 'Stop'
& "$PSScriptRoot/require_schedule.ps1"
$cli = Join-Path (Get-AppxPackage MicrosoftWindows.WindowsSandbox).InstallLocation 'wsb.exe'
$id = [guid]::NewGuid().ToString()
$stage = [IO.Directory]::CreateTempSubdirectory('termole-clipboard-').FullName
$config = '<Configuration><Networking>Disable</Networking><ClipboardRedirection>Disable</ClipboardRedirection><AudioInput>Disable</AudioInput><VideoInput>Disable</VideoInput></Configuration>'
$started = $false
try {
    Copy-Item -LiteralPath $Probe -Destination "$stage/probe.exe"
    if ($Visual) {
        $config = $config.Replace('<Configuration>', '<Configuration><VGpu>Enable</VGpu>')
        if ($Visual -eq 'desktop') {
            Copy-Item -LiteralPath $App -Destination "$stage/termole.exe"
            Copy-Item -LiteralPath $WindowConfig -Destination "$stage/window.toml"
        }
    }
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
    if ($Visual) {
        # Dismiss the guest shell overlay only inside the new VM.
        & $cli exec --id $id -r ExistingLogin -c 'powershell.exe -NoProfile -NonInteractive -Command "(New-Object -ComObject WScript.Shell).SendKeys(''{ESC}'')"' --raw
        if ($LASTEXITCODE) { throw 'Guest desktop unavailable' }
        $arguments = if ($Visual -eq 'desktop') { 'termole.exe window.toml desktop' } else { $Visual }
        $timeout = if ($Visual -eq 'desktop') { 25000 } else { 30000 }
        $guest = @"
Set-Location C:\Windows\Temp
Copy-Item C:\TermoleTests\* .
`$p = Start-Process .\probe.exe -ArgumentList '$arguments' -PassThru -NoNewWindow
if (-not `$p.WaitForExit($timeout)) { exit 124 }
exit `$p.ExitCode
"@
        $encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($guest))
        $command = "powershell.exe -NoProfile -NonInteractive -EncodedCommand $encoded"
    }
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
    if ($Visual -eq 'desktop') {
        Remove-Item -LiteralPath "$stage/termole.exe","$stage/window.toml" -ErrorAction SilentlyContinue
    }
    Remove-Item -LiteralPath $stage
}
