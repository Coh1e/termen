param([Parameter(Mandatory)][string]$Exe)
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path $Exe).Path
$root = [IO.Directory]::CreateTempSubdirectory('termole-hosted-').FullName
$clients = @()
$server = $null
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class HostedProbe {
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr FindWindow(string cls, string title);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w, out uint pid);
    public static uint Owner(string title) {
        uint pid=0;
        GetWindowThreadProcessId(FindWindow("TermoleCGui",title),out pid);
        return pid;
    }
}
"@
function Start-HostedProbe([string[]]$Arguments) {
    $si = [Diagnostics.ProcessStartInfo]::new($Exe)
    $si.UseShellExecute = $false
    $si.WorkingDirectory = $root
    $si.Environment['XDG_CONFIG_HOME'] = $root
    $si.RedirectStandardInput = $true
    $si.RedirectStandardOutput = $true
    $si.RedirectStandardError = $true
    $si.StandardOutputEncoding = [Text.Encoding]::UTF8
    $si.StandardErrorEncoding = [Text.Encoding]::UTF8
    $si.StandardInputEncoding = [Text.UTF8Encoding]::new($false)
    foreach ($arg in $Arguments) { $si.ArgumentList.Add($arg) }
    [Diagnostics.Process]::Start($si)
}
try {
    Copy-Item "$PSScriptRoot/hosted_io.js" "$root/托管 script.js"
    $server = Start-HostedProbe @('--server','--print-pid=1')
    $ready = $server.StandardOutput.ReadToEndAsync()
    if (!$ready.Wait(3000) -or $ready.Result.Trim() -ne "$($server.Id)") { throw 'not ready' }
    foreach ($i in 0,1,2) {
        $token = "TUI-$PID-$i"
        $p = Start-HostedProbe @('--client',"$($server.Id)",'--pipe','--stderr','-T',$token,
            '--js','托管 script.js','--',$token,"$(37+$i)")
        $clients += $p
        $limit = [DateTime]::UtcNow.AddSeconds(3)
        while ([HostedProbe]::Owner($token) -ne $server.Id) {
            if ($p.HasExited -or [DateTime]::UtcNow -gt $limit) { throw "missing hosted window $token" }
            Start-Sleep -Milliseconds 20
        }
    }
    $work = New-Item -ItemType Directory -Path "$root/目录 space"
    Set-Content "$work/marker" 'ok'
    $external = Start-HostedProbe @('--client',"$($server.Id)",'-D','目录 space',
        '--env','HOSTED_TEST=value','--','cmd.exe','/d','/c',
        'if exist marker if "%HOSTED_TEST%"=="value" exit 19')
    $clients += $external
    if (!$external.WaitForExit(5000) -or $external.ExitCode -ne 19) {
        throw "hosted cmd failed: $($external.ExitCode)"
    }
    $detach = Start-HostedProbe @('--client',"$($server.Id)",'-N','-D','目录 space',
        '--','powershell.exe','-NoProfile','-NonInteractive','-Command',
        'while (!(Test-Path gate)) { Start-Sleep -Milliseconds 30 }; Set-Content finished ok; exit 42')
    $clients += $detach
    if (!$detach.WaitForExit(4000) -or $detach.ExitCode -ne 0) { throw 'detach failed' }
    Set-Content "$work/gate" 'go'
    for ($n=0; $n -lt 150 -and !(Test-Path "$work/finished"); ++$n) {
        Start-Sleep -Milliseconds 30
    }
    if (!(Test-Path "$work/finished")) {
        $children = Get-CimInstance Win32_Process -Filter "ParentProcessId = $($server.Id)"
        throw "detached process lost, server exited=$($server.HasExited), children=$($children.Name), files=$((Get-ChildItem $work).Name)"
    }
    foreach ($bad in @(@('--no-wait','--','missing-termole-18b77.exe'),
                       @('-N','--pipe','--','cmd.exe','/d','/c','exit 0'))) {
        $probe = Start-HostedProbe (@('--client',"$($server.Id)") + $bad)
        $clients += $probe
        if (!$probe.WaitForExit(3000) -or !$probe.ExitCode) { throw "accepted $bad" }
    }
    $clients[2].Kill()
    $clients[2].WaitForExit()
    for ($n=0; $n -lt 100 -and [HostedProbe]::Owner("TUI-$PID-2"); ++$n) {
        Start-Sleep -Milliseconds 20
    }
    if ([HostedProbe]::Owner("TUI-$PID-2")) { throw 'orphan window' }
    foreach ($i in 1,0) {
        $p = $clients[$i]
        $token = "TUI-$PID-$i"
        if ([HostedProbe]::Owner($token) -ne $server.Id) { throw 'window lost' }
        $out = $p.StandardOutput.ReadToEndAsync()
        $err = $p.StandardError.ReadToEndAsync()
        $text = ('a'*16383) + "中文🙂$i" + ('b'*50000)
        $p.StandardInput.Write($text)
        $p.StandardInput.Close()
        if (!$p.WaitForExit(5000) -or $p.ExitCode -ne 37+$i -or
            $out.Result -cne "${token}:$text" -or $err.Result -cne "error-$token") {
            throw "stream mismatch $i rc=$($p.ExitCode) length=$($out.Result.Length)"
        }
    }
} finally {
    foreach ($p in ($clients + $server)) {
        if ($p) {
            if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }
            $p.Dispose()
        }
    }
    [IO.Directory]::Delete($root,$true)
}
