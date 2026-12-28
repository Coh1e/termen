param([Parameter(Mandatory)][string]$Exe, [string]$ConsoleProbe, [Parameter(Mandatory)][string]$WindowProbe,
      [string]$StreamProbe, [string]$StreamScript, [switch]$GeometryOnly, [string]$LoginProbe)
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
    [DllImport("user32.dll")] static extern bool IsZoomed(IntPtr w);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr w, out Rect r);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr w);
    [DllImport("user32.dll")] static extern IntPtr SendMessageW(IntPtr w, uint msg, IntPtr wp, IntPtr lp);
    [StructLayout(LayoutKind.Sequential)] struct Rect { public int left, top, right, bottom; }
    public static bool Applet(string title, int pid, int x, int y) {
        var w=FindWindow("TermoleCGui",title);
        Rect r;
        return Owner(title)==pid && IsWindowVisible(w) && GetWindowRect(w,out r) &&
            (x==int.MinValue || r.left==x) && (y==int.MinValue || r.top==y) &&
            SendMessageW(w,0x7f,IntPtr.Zero,IntPtr.Zero)!=IntPtr.Zero &&
            SendMessageW(w,0x7f,new IntPtr(1),IntPtr.Zero)!=IntPtr.Zero;
    }
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string title);
    public static bool Ready(string title,uint owner) {
        IntPtr w=FindWindow("TermoleCGui",title);
        uint pid;
        return w!=IntPtr.Zero && GetWindowThreadProcessId(w,out pid)!=0 && pid==owner &&
            IsWindowVisible(w) && IsWindowVisible(FindWindowEx(w,IntPtr.Zero,"TermoleViewWindow",null));
    }
    public static bool Maximized(string title) {
        return IsZoomed(FindWindow("TermoleCGui", title));
    }
    public static uint Owner(string title) {
        uint pid=0;
        GetWindowThreadProcessId(FindWindow("TermoleCGui",title),out pid);
        return pid;
    }
}
"@
function Start-HostedProbe([string[]]$Arguments, [string]$Directory = $root, [string]$ProfileRoot = $root) {
    $si = [Diagnostics.ProcessStartInfo]::new($Exe)
    $si.UseShellExecute = $false
    $si.WorkingDirectory = $Directory
    $si.Environment['XDG_CONFIG_HOME'] = $ProfileRoot
    $si.Environment['APPDATA'] = $root
    if ($Arguments[0] -eq '--server') {
        $si.Environment['TERMOLE_CLIENT_MARK'] = 'server'
        $si.Environment['TERMOLE_SERVER_ONLY'] = 'yes'
        $si.Environment['TERMOLE_TEST_RELOAD_PID'] = "$root/reload.pid"
    } else {
        $si.Environment['TERMOLE_CLIENT_MARK'] = '第一=one'
        $null = $si.Environment.Remove('TERMOLE_SERVER_ONLY')
        $si.Environment['TERMOLE_OVERRIDE'] = 'client'
        $si.Environment['TERMOLE_EMPTY'] = 'nonempty'
    }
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
    if ($GeometryOnly) {
        Copy-Item "$PSScriptRoot/../src/termole.ico" "$root/图标 test.ico"
        foreach ($bad in @('--center','--x','0'),@('--x','1.5'),@('--y=2147483648'),@('--x='),
                          @('--icon=missing.ico'),@('--icon','托管 script.js'),@('--icon='),@('--y'),@('--icon')) {
            $test=Start-HostedProbe (@('--gui','--no-config')+$bad)
            try {
                if (!$test.WaitForExit(3000) -or $test.ExitCode -ne 2) { throw "accepted invalid applet options $bad" }
            } finally {
                if (!$test.HasExited) { $test.Kill($true); $test.WaitForExit() }
                $test.Dispose()
            }
        }
        foreach ($point in @(90,120),@(-12,[int]::MinValue),@([int]::MinValue,0)) {
            $title="applet-$PID"
            $flags=@('--gui','--columns','40','--rows','12','-T',$title,'-o','locked-title=true')
            if ($point[0] -eq 90) { $flags+=@('--icon','图标 test.ico','--x','90','--y','120') }
            else {
                $flags+='--icon=图标 test.ico'
                if ($point[0] -eq -12) { $flags+='--x=-12' } else { $flags+='--y=0' }
            }
            $test=Start-HostedProbe ($flags+@('--','cmd.exe','/d','/q'))
            try {
                for ($j=0;$j -lt 150 -and !$test.HasExited;$j++) {
                    if ([HostedProbe]::Applet($title,$test.Id,$point[0],$point[1])) { break }
                    Start-Sleep -Milliseconds 20
                }
                if ($j -eq 150 -or $test.HasExited) { throw "applet icon or position mismatch $point" }
            } finally {
                if (!$test.HasExited) { $test.Kill($true); $test.WaitForExit() }
                $test.Dispose()
            }
        }
        foreach ($hosted in $false,$true) {
            $base=@()
            if ($hosted) { $base=@('--client',"$($server.Id)") }
            foreach ($bad in @(@('-H','--pipe','--','cmd.exe'),@('--pipe','--hold','--','cmd.exe'),
                              @('--hold','--js','missing.js'),@('-H','--check-config'))) {
                $test=Start-HostedProbe ($base+$bad)
                try {
                    if (!$test.WaitForExit(3000) -or $test.ExitCode -ne 2) { throw "accepted hold conflict $bad" }
                } finally {
                    if (!$test.HasExited) { $test.Kill(); $test.WaitForExit() }
                    $test.Dispose()
                }
            }
            foreach ($status in 0,47) {
                $flag=if ($status) {'-H'} else {'--hold'}
                $test=Start-HostedProbe ($base+@($flag,'-o','locked-title=true',
                    '-o','key-bindings.quit=F9','--script',"$PSScriptRoot/held_output.js",
                    '--','cmd.exe','/d','/q','/c',"echo retained-output&exit $status"))
                try {
                    $owner=if ($hosted) { $server.Id } else { $test.Id }
                    foreach ($phase in 'held','interactive') {
                        $name="$phase-output"
                        for ($i=0;$i -lt 150 -and !$test.HasExited -and [HostedProbe]::Owner($name) -ne $owner;++$i) {
                            Start-Sleep -Milliseconds 20
                        }
                        if ([HostedProbe]::Owner($name) -ne $owner) { throw "missing $name hosted=$hosted exit=$($test.ExitCode)" }
                        $key=if ($phase -eq 'held') {'F8'} else {'F9'}
                        $null=& $WindowProbe --shortcut $owner $name $key
                        if ($LASTEXITCODE) { throw "held shortcut $key failed" }
                    }
                    if (!$test.WaitForExit(3000) -or $test.ExitCode -ne $status) { throw "lost held status $status" }
                } finally {
                    if (!$test.HasExited) { $test.Kill(); $test.WaitForExit() }
                    $test.Dispose()
                }
            }
        }
        Set-Content "$root/geometry.toml" @'
[main]
initial-window-size-pixels='643x359'
initial-window-mode='windowed'
[colors]
search-box-match='ffffff 127456'
search-box-no-match='ffffff ab2345'
[key-bindings]
search-start='F5'
maximize='F6'
fullscreen='F7'
minimize='F9'
'@
        $failures = @()
        foreach ($hosted in $false,$true) {
            foreach ($pipe in $false,$true) {
                foreach ($mode in 'normal','maximized','fullscreen') {
                    $title = "geometry-$PID-$hosted-$pipe-$mode"
                    $options = @()
                    if ($hosted) { $options += @('--client',"$($server.Id)") }
                    $options += @('-c',"$root/geometry.toml",'-T',$title,'-o','locked-title=true')
                    if ($mode -eq 'normal') { $options += @('-a','Termole.Geometry') }
                    elseif ($mode -eq 'maximized') {
                        if ($pipe) { $options += '--app-id=Termole.Geometry' }
                        else { $options += @('--app-id','Termole.Geometry') }
                    } elseif ($pipe) { $options += '--class=Termole.Geometry' }
                    else { $options += @('--class','Termole.Geometry') }
                    if ($mode -eq 'maximized') { $options += @('-w','671x373','-F','--maximized') }
                    if ($mode -eq 'fullscreen') { $options += @('--window-size-pixels=671x373','-m','--fullscreen') }
                    if ($pipe) { $options += '--pipe' }
                    $p = Start-HostedProbe ($options + @('--','cmd.exe','/d','/q'))
                    $clients += $p
                    $owner = if ($hosted) { $server.Id } else { $p.Id }
                    & $WindowProbe --geometry $owner $title $mode
                    if ($LASTEXITCODE -or !$p.WaitForExit(10000) -or [HostedProbe]::Owner($title) -eq $owner) {
                        if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }
                        $failures += "$title exit=$($p.ExitCode) $($p.StandardError.ReadToEnd())"
                    }
                }
            }
        }
        if ($failures.Count) { throw ($failures -join [Environment]::NewLine) }
        return
    }
    function Assert-Reload([string[]]$Items,[int]$Code,[string]$Reason='') {
        $proc=Start-HostedProbe (@('reload')+$Items)
        try {
            if (!$proc.WaitForExit(12000)) { throw 'reload timeout' }
            $err=$proc.StandardError.ReadToEnd()
            if ($proc.ExitCode -ne $Code -or ($Reason -and $err -cne "termole: $Reason`n") -or (!$Code -and $err)) {
                throw "reload $Items returned $($proc.ExitCode) stderr=$([BitConverter]::ToString([Text.Encoding]::UTF8.GetBytes($err)))"
            }
        } finally { $proc.Dispose() }
    }
    function Assert-LiveDiagnostic($Client,[string]$Reason) {
        $line=$Client.StandardError.ReadLineAsync()
        if (!$line.Wait(3000)) { throw "missing live diagnostic $Reason" }
        if ($line.Result -cne "termole: reload failed ($Reason)") { throw "expected $Reason, got $($line.Result)" }
    }
    function Assert-ReloadTitle([string]$Title,[int]$Owner) {
        # The top-level title exists before the child view can receive shortcuts.
        for ($i=0;$i -lt 150 -and ![HostedProbe]::Ready($Title,$Owner);++$i) { Start-Sleep -Milliseconds 20 }
        if (![HostedProbe]::Ready($Title,$Owner)) { throw "missing visible view for $Title (owner $Owner)" }
    }
    $target="$($server.Id)"
    foreach ($bad in '0','1.2','-3','4294967296') { Assert-Reload @($bad) 2 }
    Assert-Reload @('1','2') 2
    Assert-Reload @($target) 1 WindowNotFound
    $hold=@('--','powershell.exe','-NoProfile','-NonInteractive','-Command',
        'Set-Content reload-ready ok; while (!(Test-Path release-reload)) { Start-Sleep -Milliseconds 40 }; exit 47')
    $plain=Start-HostedProbe (@('--client',$target)+$hold)
    $clients+=$plain
    for ($i=0;$i -lt 200 -and !(Test-Path "$root/reload-ready");++$i) { Start-Sleep -Milliseconds 20 }
    Assert-Reload @($target) 1 NoConfigSource
    function Set-ReloadFile($key,$version) {
        $label=if ($key -eq 'b') {'awaiting-peer'} else {"atomic-$target-$key-$version"}
        Set-Content "$root/$key.toml" "[main]`nfont='Consolas:pixelsize=$(14 + $version * 2)'`nlocked-title=true`ntitle='$label'"
    }
    $sharedScript=Get-Content "$PSScriptRoot/hosted_shared.js" -Raw -Encoding utf8
    foreach ($key in 'a','b') {
        $writer=if ($key -eq 'a') {'true'} else {'false'}
        Set-Content "$root/$key.js" "const writer=$writer, prefix='atomic-$target-b-';`n$sharedScript" -Encoding utf8
        Set-ReloadFile $key 1
        $clients+=Start-HostedProbe (@('--client',$target,'-c',"$key.toml",'--script',"$key.js")+$hold)
        Assert-ReloadTitle "atomic-$target-$key-1" $server.Id
    }
    foreach ($key in 'a','b') {
        Set-ReloadFile a 2
        Set-ReloadFile b 2
        Set-Content "$root/$key.toml" '[main'
        Assert-Reload @($target) 1 ReloadFailed
        $line=$clients[$(if ($key -eq 'a') {1} else {2})].StandardError.ReadLineAsync()
        if (!$line.Wait(3000) -or $line.Result -cnotlike 'termole: TOML:*') { throw 'missing syntax diagnostic' }
        Assert-ReloadTitle "atomic-$target-a-1" $server.Id
        Assert-ReloadTitle "atomic-$target-b-1" $server.Id
    }
    Set-Content "$root/b.toml" "[main]`nunknown-key=true"
    Assert-Reload @($target) 1 ReloadFailed
    Assert-LiveDiagnostic $clients[2] UnknownSetting
    Set-Content "$root/b.toml" "[url]`nlaunch='invalid.exe'"
    Assert-Reload @($target) 1 ReloadFailed
    Assert-LiveDiagnostic $clients[2] InvalidCommand
    Assert-ReloadTitle "atomic-$target-a-1" $server.Id
    Assert-ReloadTitle "atomic-$target-b-1" $server.Id
    Set-Content "$root/b.toml" "[main]`nletter-spacing=32767"
    Assert-Reload @($target) 1 ReloadFailed
    Assert-LiveDiagnostic $clients[2] FontMetrics
    Assert-ReloadTitle "atomic-$target-a-1" $server.Id
    Assert-ReloadTitle "atomic-$target-b-1" $server.Id
    Set-ReloadFile b 2
    function Invoke-WindowKey($Title,$Key) {
        $handle = & $WindowProbe --shortcut $target $Title $Key
        if ($LASTEXITCODE -or !$handle) { throw "shortcut probe failed $Title $Key" }
        return $handle
    }
    $writerTitle="atomic-$target-a-1"
    $writerHandle=Invoke-WindowKey $writerTitle id
    $originalWriter=[IO.File]::ReadAllBytes("$root/a.js")
    foreach ($case in (Get-Content "$PSScriptRoot/hosted_rejections.txt" -Encoding utf8)) {
        $reason,$candidate=$case -split '\|',2
        Set-Content "$root/a.js" $candidate -Encoding utf8
        Assert-Reload @($target) 1 ReloadFailed
        Assert-LiveDiagnostic $clients[1] $reason
        Assert-ReloadTitle "atomic-$target-a-1" $server.Id
        Assert-ReloadTitle "atomic-$target-b-1" $server.Id
    }
    [IO.File]::WriteAllBytes("$root/a.js",$originalWriter)
    if ((Invoke-WindowKey $writerTitle F8) -ne $writerHandle) { throw 'writer replaced after rejection' }
    $activeTitle="atomic-$target-b-resumed-1"
    Assert-ReloadTitle $activeTitle $server.Id
    if ((Invoke-WindowKey $activeTitle F7) -ne $writerHandle) { throw 'F8 changed window identity' }
    $timeout=$clients[1].StandardError.ReadLineAsync()
    if (!$timeout.Wait(4000) -or $timeout.Result -cne 'termole: script callback failed (ScriptTimeout)') {
        throw 'F7 timeout diagnostic missing'
    }
    Assert-ReloadTitle "atomic-$target-b-1" $server.Id
    $resumed=Start-HostedProbe @('--client',$target,'--script',"$PSScriptRoot/hosted_resume.js",'--','cmd.exe','/d','/q')
    try {
        if (!$resumed.WaitForExit(5000) -or $resumed.ExitCode -ne 48) { throw 'old script or shared data lost after rejection' }
    } finally {
        if (!$resumed.HasExited) { $resumed.Kill(); $resumed.WaitForExit() }
        $resumed.Dispose()
    }
    if ((Invoke-WindowKey $activeTitle F9) -ne $writerHandle) { throw 'writer replaced after timeout' }
    Assert-ReloadTitle "atomic-$target-b-peer-4" $server.Id
    Assert-Reload @($target) 0
    Assert-ReloadTitle "atomic-$target-a-2" $server.Id
    if ((Invoke-WindowKey "atomic-$target-a-2" id) -ne $writerHandle) { throw 'writer replaced on commit' } $server.Id
    Assert-ReloadTitle "atomic-$target-b-2" $server.Id
    if ($plain.HasExited) { throw 'no-source window exited' }
    $body="termole.on('ready',()=>termole.set('main.title','ready-$target'));termole.on('reload',()=>termole.set('main.title','loaded-$target'));"
    Set-Content "$root/atomic.js" $body
    $solo=Start-HostedProbe (@('--script','atomic.js','-o','locked-title=true')+$hold)
    $clients+=$solo
    Assert-ReloadTitle "ready-$target" $solo.Id
    Set-Content "$root/atomic.js" "throw Error('bad reload')"
    Assert-Reload @("$($solo.Id)") 1 ReloadFailed
    Assert-ReloadTitle "ready-$target" $solo.Id
    Set-Content "$root/atomic.js" $body
    Assert-Reload @("$($solo.Id)") 0
    Assert-ReloadTitle "loaded-$target" $solo.Id
    Set-Content "$root/release-reload" ok
    foreach ($proc in $clients) {
        if (!$proc.WaitForExit(5000) -or $proc.ExitCode -ne 47) { throw 'reload lost child' }
        $proc.Dispose()
    }
    $clients=@()
    $peerTitle = "peer-$PID-$($server.Id)"
    $peer = Start-HostedProbe @('--client',"$($server.Id)",'-T',$peerTitle,'-o','locked-title=true',
        '--','powershell.exe','-NoProfile','-NonInteractive','-Command',
        'while (!(Test-Path release-peer)) { Start-Sleep -Milliseconds 30 }; exit 39')
    $clients += $peer
    for ($n=0; $n -lt 200 -and [HostedProbe]::Owner($peerTitle) -ne $server.Id; ++$n) { Start-Sleep -Milliseconds 20 }
    if ([HostedProbe]::Owner($peerTitle) -ne $server.Id -or [HostedProbe]::Maximized($peerTitle)) {
        throw 'expected normal hosted peer'
    }
    $pipePeer = Start-HostedProbe @('--client',"$($server.Id)",'--pipe','--',
        'cmd.exe','/d','/q','/c','echo ready&set /p token=&exit /b 37')
    $clients += $pipePeer
    $readyLine = $pipePeer.StandardOutput.ReadLineAsync()
    if (!$readyLine.Wait(5000) -or $readyLine.Result -cne 'ready') { throw 'missing hosted pipe peer' }
    Copy-Item "$PSScriptRoot/hosted_sessions.js" "$root/sessions.js"
    $controller = Start-HostedProbe @('--client',"$($server.Id)",'--script','sessions.js','--','cmd.exe','/d','/q')
    $clients += $controller
    for ($n=0; $n -lt 200 -and ![HostedProbe]::Maximized($peerTitle); ++$n) { Start-Sleep -Milliseconds 20 }
    if (![HostedProbe]::Maximized($peerTitle)) { throw 'hosted peer did not maximize' }
    $pipePeer.StandardInput.WriteLine('finish')
    $pipePeer.StandardInput.Close()
    if (!$pipePeer.WaitForExit(5000) -or $pipePeer.ExitCode -ne 37 -or $peer.HasExited -or $controller.HasExited) {
        throw 'pipe exit affected another hosted session'
    }
    Set-Content "$root/release-peer" ok
    if (!$peer.WaitForExit(5000) -or $peer.ExitCode -ne 39 -or
        !$controller.WaitForExit(5000) -or $controller.ExitCode -ne 38) { throw 'stale hosted session' }
    # Later disconnect checks index only their long-running clients.
    $clients = @($clients | Where-Object { $_ -ne $peer -and $_ -ne $controller -and $_ -ne $pipePeer })
    Write-Output 'controller verified shell and pipe snapshots, pipe 37, shell 39, retired IDs rejected'
    $pipePeer.Dispose()
    $peer.Dispose()
    $controller.Dispose()
    & $WindowProbe --pid-file $Exe "$root/重定向 ready.pid"
    if ($LASTEXITCODE) { throw "PID redirect still open or invalid: $LASTEXITCODE" }
    $announcer = Start-HostedProbe @('--server','--print-pid=2')
    try {
        $record = $announcer.StandardError.ReadToEndAsync()
        if (!$record.Wait(3000) -or $record.Result -cne "$($announcer.Id)`n") { throw 'bad PID record' }
        $first = Start-HostedProbe @('--client',"$($announcer.Id)",'--','cmd.exe','/d','/c','exit 19')
        try {
            if (!$first.WaitForExit(10000) -or $first.ExitCode -ne 19 -or $announcer.HasExited) {
                throw 'listener not ready at PID announcement'
            }
        } finally {
            if (!$first.HasExited) { $first.Kill(); $first.WaitForExit() }
            $first.Dispose()
        }
    } finally {
        if (!$announcer.HasExited) { $announcer.Kill(); $announcer.WaitForExit() }
        $announcer.Dispose()
    }
    $title = "discovery-$PID-$($server.Id)"
    $null = New-Item -ItemType Directory "$root/termole","$root/client/termole"
    Set-Content "$root/client/termole/termole.toml" 'broken = ['
    Set-Content "$root/termole/termole.toml" "[main]`nlocked-title=true`ntitle='$title'"
    $discovery = Start-HostedProbe @('--client',"$($server.Id)",'-E','--','powershell.exe',
        '-NoProfile','-NonInteractive','-Command',
        'if ($env:XDG_CONFIG_HOME -ne (Join-Path $pwd client)) { exit 51 }; while (!(Test-Path discovered)) { Start-Sleep -Milliseconds 30 }; exit 37') -ProfileRoot (Join-Path $root client)
    try {
        # CreateWindow receives the configured title before the terminal view exists.
        $earlyTitle = $false
        for ($n=0; $n -lt 200 -and ![HostedProbe]::Ready($title,$server.Id); ++$n) {
            if ($discovery.HasExited) { throw "discovery exited early $($discovery.ExitCode)" }
            if ([HostedProbe]::Owner($title) -eq $server.Id) { $earlyTitle = $true }
            Start-Sleep -Milliseconds 20
        }
        if (![HostedProbe]::Ready($title,$server.Id)) { throw 'server profile or discovery view missing' }
        $original = & $WindowProbe --shortcut $target $title id
        if ($LASTEXITCODE -or !$original) { throw "missing discovery window handle rc=$LASTEXITCODE" }
        Write-Output "discovery title before visible view=$earlyTitle hwnd=$original"
        Remove-Item -LiteralPath "$root/termole/termole.toml"
        Assert-Reload @($target) 1 ReloadFailed
        $retained = & $WindowProbe --shortcut $target $title id
        if ($LASTEXITCODE -or $retained -ne $original) { throw 'missing config replaced discovery window' }
        Set-Content "$root/termole/termole.toml" "[main]`nlocked-title=true`ntitle='$title-updated'"
        Assert-Reload @($target) 0
        Assert-ReloadTitle "$title-updated" $server.Id
        $updated = & $WindowProbe --shortcut $target "$title-updated" id
        if ($LASTEXITCODE -or $updated -ne $original) { throw 'restored config replaced discovery window' }
        Set-Content "$root/discovered" ok
        if (!$discovery.WaitForExit(5000) -or $discovery.ExitCode -ne 37) { throw "client profile not forwarded, exit=$($discovery.ExitCode)" }
    } finally {
        if (!$discovery.HasExited) { $discovery.Kill(); $discovery.WaitForExit() }
        $discovery.Dispose()
    }
    $fixedTitle="identity-$PID"
    $fixed=Start-HostedProbe @('--client',$target,'-T',$fixedTitle,'--class','Termole.Geometry',
                               '-o','locked-title=true','-o','key-bindings.quit=F9','--','cmd.exe','/d','/q')
    try {
        Assert-ReloadTitle $fixedTitle $server.Id
        $before=& $WindowProbe --shortcut $target $fixedTitle identity
        if ($LASTEXITCODE -or !$before) { throw "missing initial CLI identity rc=$LASTEXITCODE" }
        Set-Content "$root/termole/termole.toml" "[main]`ntitle='from-file'`napp-id='Termole.FromFile'"
        Assert-Reload @($target) 0
        $after=& $WindowProbe --shortcut $target $fixedTitle identity
        if ($LASTEXITCODE -or $before -ne $after) { throw 'lost CLI identity on reload' }
        & $WindowProbe --shortcut $target $fixedTitle F9
        if ($LASTEXITCODE -or !$fixed.WaitForExit(5000) -or $fixed.ExitCode -ne 130) { throw 'identity close failed' }
    } finally {
        if (!$fixed.HasExited) { $fixed.Kill(); $fixed.WaitForExit() }
        $fixed.Dispose()
    }
    Remove-Item -LiteralPath "$root/termole/termole.toml"
    Copy-Item "$PSScriptRoot/hosted_gate.js" "$root/gate.js"
    [IO.File]::WriteAllText("$root/release","wait")
    $pending = Start-HostedProbe @('--client',"$($server.Id)",'--script','gate.js',
        '--','cmd.exe','/d','/c','echo unexpected>orphan')
    try {
        for ($n=0; $n -lt 200 -and !(Test-Path "$root/waiting"); ++$n) { Start-Sleep -Milliseconds 10 }
        if (!(Test-Path "$root/waiting") -or $pending.HasExited) { throw 'missing startup gate' }
        $sibling = Start-HostedProbe @('--client',"$($server.Id)",'--','cmd.exe','/d','/c','exit 23')
        try {
            if (!$sibling.WaitForExit(3000) -or $sibling.ExitCode -ne 23 -or $pending.HasExited) {
                throw 'independent client blocked during startup'
            }
        } finally {
            if (!$sibling.HasExited) { $sibling.Kill(); $sibling.WaitForExit() }
            $sibling.Dispose()
        }
        $pending.Kill()
        $pending.WaitForExit()
        [IO.File]::WriteAllText("$root/release","go")
        for ($n=0; $n -lt 200 -and !(Test-Path "$root/released"); ++$n) { Start-Sleep -Milliseconds 10 }
        if (!(Test-Path "$root/released")) { throw 'startup gate did not finish' }
    } finally {
        if (!$pending.HasExited) { $pending.Kill(); $pending.WaitForExit() }
        $pending.Dispose()
    }
    $WindowProbe = (Resolve-Path $WindowProbe).Path
    $title = "IPC-$PID-$($server.Id)"
    Set-Content "$root/visual.toml" "[main]" -Encoding utf8NoBOM
    $visual = Start-HostedProbe @('--client',"$($server.Id)",'-c','visual.toml','-T',$title,'-W','80x24','--',$WindowProbe,'--child')
    try {
        & $WindowProbe $server.Id $title
        if ($LASTEXITCODE -or !$visual.WaitForExit(5000) -or $visual.ExitCode -ne 7) {
            throw "hosted window failed, probe=$LASTEXITCODE client=$($visual.ExitCode)"
        }
    } finally {
        if (!$visual.HasExited) { $visual.Kill(); $visual.WaitForExit() }
        $visual.Dispose()
    }
    if (Test-Path "$root/orphan") { throw 'command started after client disconnect' }
    # Keep the exited caller's process object alive. Opening its handle can
    # still succeed, so the window must check the signaled state before spawn.
    $startup = [IO.Directory]::CreateDirectory("$root/startup").FullName
    Copy-Item "$PSScriptRoot/hosted_gate.js" "$startup/gate.js"
    [IO.File]::WriteAllText("$startup/release","wait")
    $launch = @'
$info = [Diagnostics.ProcessStartInfo]::new($env:TEST_EXE,
    '-dinfo --pipe --script gate.js -- cmd.exe /d /c echo unexpected>abandoned')
$info.UseShellExecute = $false
$info.RedirectStandardInput = $true
$info.RedirectStandardOutput = $true
$child = [Diagnostics.Process]::Start($info)
[Console]::WriteLine($child.Id)
if ([Console]::ReadLine() -eq 'exit') { exit 12 }
exit 13
'@
    $info = [Diagnostics.ProcessStartInfo]::new('powershell.exe',
        '-NoProfile -NonInteractive -EncodedCommand ' + [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($launch)))
    $info.UseShellExecute = $false
    $info.WorkingDirectory = $startup
    $info.Environment['TEST_EXE'] = $Exe
    $info.Environment['XDG_CONFIG_HOME'] = $startup
    $info.RedirectStandardInput = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $launcher = [Diagnostics.Process]::Start($info)
    $clients += $launcher
    $line = $launcher.StandardOutput.ReadLineAsync()
    if (!$line.Wait(5000) -or !$line.Result) { throw 'missing gated process' }
    $gated = [Diagnostics.Process]::GetProcessById([int]$line.Result)
    $clients += $gated
    for ($n=0; $n -lt 200 -and !(Test-Path "$startup/waiting"); ++$n) { Start-Sleep -Milliseconds 10 }
    if (!(Test-Path "$startup/waiting") -or $gated.HasExited) { throw 'missing standalone gate' }
    $launcher.StandardInput.WriteLine('exit')
    $launcher.StandardInput.Flush()
    if (!$launcher.WaitForExit(2000) -or $launcher.ExitCode -ne 12) { throw 'caller failed to exit' }
    [IO.File]::WriteAllText("$startup/release","go")
    if (!$gated.WaitForExit(5000) -or !(Test-Path "$startup/released")) { throw 'gate failed to release' }
    $startupLog = $launcher.StandardError.ReadToEnd()
    if ($startupLog -match 'pipe started' -or (Test-Path "$startup/abandoned")) {
        throw "pipe started after caller exit: $startupLog"
    }
    $clients = @($clients | Where-Object { $_ -ne $launcher -and $_ -ne $gated })
    $launcher.Dispose()
    $gated.Dispose()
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
    $timed = Start-HostedProbe @('--client',"$($server.Id)",'-o','tweak.render-timer=both',
        '--pipe','--','powershell.exe','-NoProfile','-NonInteractive','-Command',
        '[Console]::OpenStandardInput().CopyTo([Console]::OpenStandardOutput());exit 39')
    $clients += $timed
    $timing = $timed.StandardError.ReadLineAsync()
    if (!$timing.Wait(4000) -or $timing.Result -notmatch '^termole: frame rendered in [0-9]+\.[0-9]{2} us$') {
        throw 'missing live frame timing'
    }
    $raw = [byte[]](0,255,114,97,119)
    $timed.StandardInput.BaseStream.Write($raw,0,$raw.Length)
    $timed.StandardInput.Close()
    if (!$timed.WaitForExit(5000) -or $timed.ExitCode -ne 39) { throw 'timed child failed' }
    foreach ($byte in $raw) {
        if ($timed.StandardOutput.BaseStream.ReadByte() -ne $byte) { throw 'timing corrupted stdout' }
    }
    if ($timed.StandardOutput.BaseStream.ReadByte() -ne -1) { throw 'timing leaked to stdout' }
    $work = New-Item -ItemType Directory -Path "$root/目录 space"
    Set-Content "$work/marker" 'ok'
    if (!$LoginProbe) { $LoginProbe = Join-Path (Split-Path $WindowProbe) 'login probe.exe' }
    $LoginProbe = (Resolve-Path $LoginProbe).Path
    Set-Content "$work/login.toml" "[main]`nlogin-shell=true"
    foreach ($case in 'default','toml','short','long','pipe') {
        $options = @('--client',"$($server.Id)",'--env',"TERMOLE_TEST_IMAGE=$LoginProbe")
        switch ($case) {
            toml { $options += @('-c','login.toml') }
            short { $options += '-L' }
            long { $options += '--login-shell' }
            pipe { $options += @('--login-shell','--pipe') }
        }
        $separator = if ($case -eq 'short') { '-e' } else { '--' }
        $expected = if ($case -in 'default','pipe') { 'regular' } else { 'login' }
        Set-Content "$work/login.result" 'missing'
        $probe = Start-HostedProbe ($options + @($separator,$LoginProbe,'中文 a','','a"b','tail\')) $work.FullName
        $clients += $probe
        $probe.StandardInput.Close()
        if (!$probe.WaitForExit(5000) -or $probe.ExitCode -ne 0 -or
            (Get-Content "$work/login.result" -Raw) -ne $expected) {
            throw "hosted login $case exit=$($probe.ExitCode) expected=$expected"
        }
    }
    Set-Content "$work/配置=a.toml" "[environment]`nTERMOLE_PATH_MARK='config'"
    $null = New-Item -ItemType Directory "$work/sub=dir"
    Set-Content "$work/sub=dir/inside" ok
    Set-Content "$work/relative.toml" "[main]`nworking-directory='sub=dir'"
    foreach ($sourceKind in 'default','config','override') {
        $options = @('--client',"$($server.Id)")
        if ($sourceKind -eq 'config') { $options += @('-c','relative.toml') }
        if ($sourceKind -eq 'override') { $options += '--override=working-directory=sub=dir' }
        $marker = if ($sourceKind -eq 'default') { 'marker' } else { 'inside' }
        $probe = Start-HostedProbe ($options + @('--','cmd.exe','/d','/c',"if exist $marker exit 39")) $work.FullName
        $clients += $probe
        if (!$probe.WaitForExit(5000) -or $probe.ExitCode -ne 39) {
            throw "client directory source=$sourceKind exit=$($probe.ExitCode)"
        }
    }
    foreach ($hosted in $false,$true) {
        $options = @()
        if ($hosted) { $options += @('--client',"$($server.Id)") }
        $options += @('--config=配置=a.toml','--working-directory=sub=dir','--override=term=overridden',
            '--term=term-client','--','cmd.exe','/d','/c',
            'if exist inside if "%TERM%"=="term-client" if "%TERMOLE_PATH_MARK%"=="config" exit 38')
        $probe = Start-HostedProbe $options $work.FullName
        $clients += $probe
        if (!$probe.WaitForExit(5000) -or $probe.ExitCode -ne 38) {
            throw "inline options hosted=$hosted exit=$($probe.ExitCode)"
        }
    }
    Set-Content "$work/cwd.cmd" '@exit /b 42' -Encoding ascii
    $source = Get-Content "$PSScriptRoot/hosted_directory.js" -Raw -Encoding utf8
    $scripts = New-Item -ItemType Directory -Path "$root/scripts"
    [IO.File]::WriteAllText("$scripts/phase", "initial")
    Set-Content "$scripts/init.js" 'if (globalThis.loaded) throw Error("duplicate"); globalThis.loaded=true;'
    $directories = @{}
    foreach ($code in 43,44,45) {
        $project = New-Item -ItemType Directory -Path "$root/project $code"
        Set-Content "$project/cwd.cmd" "@exit /b $code" -Encoding ascii
        Set-Content "$project/init.js" 'throw Error("unexpected project script");'
        $header = 'import "./INIT.JS"; const command="cmd.exe /d /c .\\cwd.cmd", expected=' + $code + ';'
        Set-Content "$scripts/$code.js" ($header + $source) -Encoding utf8
        $argsForProbe = @('--script',"../scripts/$code.js",'--','cmd.exe','/d','/q')
        if ($code -eq 44) { $argsForProbe = @('-E') + $argsForProbe }
        if ($code -ne 45) { $argsForProbe = @('--client',"$($server.Id)") + $argsForProbe }
        $probe = Start-HostedProbe $argsForProbe $project.FullName
        $clients += $probe
        $directories[$code] = $probe
    }
    foreach ($code in $directories.Keys) {
        $probe = $directories[$code]
        if (!$probe.WaitForExit(6000)) { throw "directory probe timeout expected=$code" }
        if ($probe.ExitCode -ne $code) {
            throw "directory probe expected=$code exit=$($probe.ExitCode) $($probe.StandardError.ReadToEnd())"
        }
    }
    if ([IO.File]::ReadAllText("$scripts/phase") -cne 'committed') { throw 'hosted reload did not commit' }
    $checked = Start-HostedProbe @('-dinfo','-C','-o','title=1024','--override=locked-title=true')
    $clients += $checked
    if (!$checked.WaitForExit(3000) -or $checked.ExitCode -or
        $checked.StandardError.ReadToEnd().Trim() -cne 'termole: configuration valid' -or
        $checked.StandardOutput.ReadToEnd()) { throw 'config log routing' }
    foreach ($item in @(
        @{args=@('-dinfo','-C','-lalways'); status=0; message="`e[36mtermole:`e[0m configuration valid"},
        @{args=@('--log-level','info','--log-colorize=always','--client',"$($server.Id)",'--','cmd.exe','/d','/c','exit 27'); status=27; message="`e[36mtermole:`e[0m terminal started"},
        @{args=@('--client',"$($server.Id)",'-dinfo','-lalways','-lnever','--','cmd.exe','/d','/c','exit 28'); status=28; message='termole: terminal started'}
    )) {
        $log = Start-HostedProbe $item.args
        $clients += $log
        if (!$log.WaitForExit(4000) -or $log.ExitCode -ne $item.status -or
            $log.StandardError.ReadToEnd().Trim() -cne $item.message -or $log.StandardOutput.ReadToEnd()) {
            throw "log routing failed for $($item.args)"
        }
    }
    [IO.File]::WriteAllText("$root/broken.toml", '[main')
    foreach ($flags in @(@('-lnever','-lalways'), @('-lalways','-l'), @('-lalways','-lnever'))) {
        $bad = Start-HostedProbe (@('-C','-c','broken.toml','-derror') + $flags)
        $clients += $bad
        if (!$bad.WaitForExit(3000) -or $bad.ExitCode -ne 230 -or $bad.StandardOutput.ReadToEnd()) {
            throw "misrouted configuration error for $flags"
        }
        $prefix = if ($flags[-1] -eq '-lalways') { "`e[31mtermole:`e[0m " } else { 'termole: ' }
        $text = $bad.StandardError.ReadToEnd()
        if (!$text.StartsWith($prefix) -or $text.Substring($prefix.Length) -cnotmatch '^TOML: [^\r\n\x1b]+\n\z') {
            throw "unexpected error color or reset for $flags"
        }
    }
    $silent = Start-HostedProbe @('--log-level=none','-C','-o','locked-title=invalid')
    $clients += $silent
    if (!$silent.WaitForExit(3000) -or $silent.ExitCode -ne 230 -or
        $silent.StandardError.ReadToEnd()) { throw 'silent check failed' }
    $external = Start-HostedProbe @('--client',"$($server.Id)",'-D','目录 space',
        '-d','info','-o','environment.HOSTED_TEST=base','--env','HOSTED_TEST=value',
        '--override','locked-title=yes','--','cmd.exe','/d','/c',
        'if exist marker if "%HOSTED_TEST%"=="value" exit 19')
    $clients += $external
    if (!$external.WaitForExit(5000) -or $external.ExitCode -ne 19 -or
        $external.StandardError.ReadToEnd().Trim() -cne 'termole: terminal started') {
        throw "hosted cmd failed: $($external.ExitCode)"
    }
    $detach = Start-HostedProbe @('--client',"$($server.Id)",'-E','-N','-D','目录 space',
        '--','powershell.exe','-NoProfile','-NonInteractive','-Command',
        'while (!(Test-Path gate)) { Start-Sleep -Milliseconds 30 }; if ($env:TERMOLE_CLIENT_MARK -eq ''第一=one'') { Set-Content finished ok }; exit 42')
    $clients += $detach
    if (!$detach.WaitForExit(4000) -or $detach.ExitCode -ne 0) { throw 'detach failed' }
    Set-Content "$root/settings.toml" @"
[environment]
termole_override='config'
TERMOLE_FROM_SCRIPT='base'
TERMOLE_FROM_CLI='base'
TERMOLE_EMPTY=''
TERMOLE_VALUE='中文=a=b'
"@
    Set-Content "$root/settings.js" "termole.set('environment.TERMOLE_FROM_SCRIPT','script'); termole.set('environment.TERMOLE_FROM_CLI','script');"
    foreach ($forward in $true,$false) {
        $prefix = @('--client',"$($server.Id)")
        if ($forward) { $prefix += '--client-environment' }
        $expected = if ($forward) { '第一=one|' } else { 'server|yes' }
        $check = 'if ($env:TERMOLE_FROM_CLI -ne ''cli'' -or $env:TERMOLE_OVERRIDE -ne ''config'' -or $env:TERMOLE_FROM_SCRIPT -ne ''script'' -or $env:TERMOLE_EMPTY -or $env:TERMOLE_VALUE -ne ''中文=a=b'') { exit 51 }; if (($env:TERMOLE_CLIENT_MARK + ''|'' + $env:TERMOLE_SERVER_ONLY) -ne ''' + $expected + ''') { exit 52 }; exit 37'
        $probe = Start-HostedProbe ($prefix + @('-c','settings.toml','--script','settings.js','--env','TERMOLE_FROM_CLI=cli',
            '--','powershell.exe','-NoProfile','-NonInteractive','-Command',$check))
        $clients += $probe
        if (!$probe.WaitForExit(5000) -or $probe.ExitCode -ne 37) {
            throw "client environment forward=$forward exit=$($probe.ExitCode)"
        }
    }
    Set-Content "$work/gate" 'go'
    for ($n=0; $n -lt 150 -and !(Test-Path "$work/finished"); ++$n) {
        Start-Sleep -Milliseconds 30
    }
    if (!(Test-Path "$work/finished")) {
        $children = Get-CimInstance Win32_Process -Filter "ParentProcessId = $($server.Id)"
        throw "detached process lost, server exited=$($server.HasExited), children=$($children.Name), files=$((Get-ChildItem $work).Name)"
    }
    foreach ($bad in @(@('--no-wait','--','missing-termole-18b77.exe'),
                       @('-e'), @('-N','--pipe','--','cmd.exe','/d','/c','exit 0'))) {
        $probe = Start-HostedProbe (@('--client',"$($server.Id)") + $bad)
        $clients += $probe
        if (!$probe.WaitForExit(3000) -or !$probe.ExitCode) { throw "accepted $bad" }
        if ($bad[0] -ne '--no-wait' -and ($probe.ExitCode -ne 2 -or $probe.StandardOutput.ReadToEnd() -or
            !$probe.StandardError.ReadToEnd().StartsWith('Usage: termole --client PID '))) { throw "missing client usage for $bad" }
    }
    $two = Start-HostedProbe @('--client',"$($server.Id)",'--','cmd.exe','/d','/c','exit 2')
    $clients += $two
    if (!$two.WaitForExit(5000) -or $two.ExitCode -ne 2 -or $two.StandardError.ReadToEnd()) {
        throw 'child status 2 misreported as client usage'
    }
    $wire = Start-HostedProbe @('--client',"$($server.Id)",'--pipe','--stderr','-E',
        '--','powershell.exe','-NoProfile','-NonInteractive','-Command',
        '$out=[Console]::OpenStandardOutput(); $out.WriteByte(255); $out.Flush(); [Console]::OpenStandardInput().CopyTo($out); [Console]::OpenStandardError().WriteByte(254); exit 37')
    $clients += $wire
    $first = [byte[]]::new(1)
    $read = $wire.StandardOutput.BaseStream.ReadAsync($first,0,1)
    if (!$read.Wait(4000) -or $read.Result -ne 1 -or $first[0] -ne 255) {
        throw 'missing live byte before stdin'
    }
    $copy = [IO.MemoryStream]::new()
    $drain = $wire.StandardOutput.BaseStream.CopyToAsync($copy)
    $payload = [byte[]]::new(131073)
    [Random]::new(42).NextBytes($payload)
    $wire.StandardInput.BaseStream.Write($payload,0,$payload.Length)
    $wire.StandardInput.Close()
    if (!$wire.WaitForExit(5000) -or $wire.ExitCode -ne 37 -or !$drain.Wait(2000) -or
        $wire.StandardError.BaseStream.ReadByte() -ne 254 -or
        [Convert]::ToBase64String($payload) -cne [Convert]::ToBase64String($copy.ToArray())) {
        throw 'external stream mismatch'
    }
    if ($ConsoleProbe) {
        $null = New-Item -ItemType Directory "$root/tests"
        [IO.File]::WriteAllText("$root/empty.toml",'')
        foreach ($hosted in $false,$true) {
            foreach ($pipes in $false,$true) {
                foreach ($custom in $false,$true) {
                    $flags = @()
                    if ($hosted) { $flags += @('--client',"$($server.Id)") }
                    $flags += @('-c',"$root/empty.toml")
                    if ($custom) { $flags += @('-D','tests','-W','55x12') }
                    if ($pipes) { $flags += @('--pipe','--stderr') }
                    $status = if ($pipes) { 0x81234567L } elseif ($hosted) { 259 } else { 0 }
                    $kind = if ($pipes) { 'pipes' } else { 'console' }
                    $grid = if ($custom) { 'custom' } else { 'default' }
                    $marker = "once-$hosted-$kind-$grid"
                    $p = Start-HostedProbe ($flags + @('--',$ConsoleProbe,'--exit-probe',$marker,$kind,$grid,"$status"))
                    $clients += $p
                    $buffer = [IO.MemoryStream]::new()
                    $copy = $p.StandardOutput.BaseStream.CopyToAsync($buffer)
                    $errors = $p.StandardError.ReadToEndAsync()
                    $p.StandardInput.Close()
                    if (!$p.WaitForExit(10000)) { throw "exit probe timeout $marker" }
                    $copy.GetAwaiter().GetResult() | Out-Null
                    $actual = [BitConverter]::ToUInt32([BitConverter]::GetBytes($p.ExitCode),0)
                    $bytes = [Convert]::ToHexString($buffer.ToArray())
                    $buffer.Dispose()
                    if ($actual -ne $status -or ($pipes -and ($bytes -cne 'FF0080' -or $errors.Result -cne 'diagnostic'))) {
                        throw "exit probe $marker expected=$status actual=$actual stdout=$bytes stderr=$($errors.Result)"
                    }
                    Write-Output "$marker exit=$actual stdout=$bytes"
                }
            }
        }
        $env:TERMOLE_PROBE_EXE = $Exe
        & $ConsoleProbe --direct-console
        if ($LASTEXITCODE) { throw "direct outer console failed $LASTEXITCODE" }
        & $ConsoleProbe --hosted-console $server.Id
        if ($LASTEXITCODE) { throw "outer console failed $LASTEXITCODE" }
    }
    $blocked = Start-HostedProbe @('--client',"$($server.Id)",'--pipe',
        'powershell.exe','-NoProfile','-NonInteractive','-Command',
        '[Console]::WriteLine($PID); [Console]::Error.WriteLine(''tty only''); Start-Sleep -Seconds 60')
    $clients += $blocked
    $childId = $blocked.StandardOutput.ReadLineAsync()
    if (!$childId.Wait(4000) -or !$childId.Result) { throw 'external child not ready' }
    $child = [Diagnostics.Process]::GetProcessById([int]$childId.Result)
    $blocked.Kill()
    $blocked.WaitForExit()
    if (!$child.WaitForExit(4000) -or $blocked.StandardError.ReadToEnd()) {
        throw 'external child survived client or stderr leaked'
    }
    # Losing the caller must cancel the task even when the client survives
    # and no output is being drained. Closing stdin alone is tested separately.
    $callerScript = @'
$info = [Diagnostics.ProcessStartInfo]::new($env:TEST_EXE)
$info.UseShellExecute = $false
$info.RedirectStandardInput = $true
$info.RedirectStandardOutput = $true
$info.Arguments = $env:TEST_TARGET + '--pipe -- powershell.exe -NoProfile -NonInteractive -EncodedCommand ' + $env:TEST_CHILD
$client = [Diagnostics.Process]::Start($info)
[Console]::WriteLine("$($client.Id) $($client.StandardOutput.ReadLine())")
if ($env:TEST_CALLER_MODE -eq 'normal') {
    if ([Console]::ReadLine() -eq 'exit 12') { exit 12 }
    exit 13
}
$client.WaitForExit()
'@
    $writer = '[Console]::WriteLine($PID); $s=[Console]::OpenStandardOutput(); $b=[byte[]]::new(65536); while($true){$s.Write($b,0,$b.Length)}'
    # Neither process touches the pipes after reporting its PID. A normal
    # caller exit must wake the owner without a failed write or a stdin read.
    $idleTree = @'
$info = [Diagnostics.ProcessStartInfo]::new('powershell.exe','-NoProfile -NonInteractive -Command Start-Sleep 30')
$info.UseShellExecute = $false
$info.CreateNoWindow = $true
$leaf = [Diagnostics.Process]::Start($info)
[Console]::WriteLine("$PID $($leaf.Id)")
Start-Sleep 30
'@
    foreach ($target in @('',"--client $($server.Id) ")) {
        $info = [Diagnostics.ProcessStartInfo]::new('powershell.exe',
            '-NoProfile -NonInteractive -EncodedCommand ' + [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($callerScript)))
        $info.UseShellExecute = $false
        $info.WorkingDirectory = $root
        $info.RedirectStandardOutput = $true
        $info.Environment['XDG_CONFIG_HOME'] = $root
        $info.Environment['TEST_EXE'] = $Exe
        $info.Environment['TEST_TARGET'] = $target
        $info.Environment['TEST_CHILD'] = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($writer))
        $caller = [Diagnostics.Process]::Start($info)
        $clients += $caller
        $line = $caller.StandardOutput.ReadLineAsync()
        if (!$line.Wait(8000) -or $line.Result -notmatch '^(\d+) (\d+)$') { throw 'missing pipe process IDs' }
        $client = [Diagnostics.Process]::GetProcessById([int]$Matches[1])
        $task = [Diagnostics.Process]::GetProcessById([int]$Matches[2])
        $clients += $client,$task
        if ($task.WaitForExit(100)) { throw 'writer exited early' }
        $caller.Kill()
        if (!$client.WaitForExit(5000) -or !$task.WaitForExit(5000)) { throw "pipe survived caller $target" }

        $info.RedirectStandardInput = $true
        $info.Environment['TEST_CALLER_MODE'] = 'normal'
        $info.Environment['TEST_CHILD'] = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($idleTree))
        $caller = [Diagnostics.Process]::Start($info)
        $clients += $caller
        $line = $caller.StandardOutput.ReadLineAsync()
        if (!$line.Wait(8000) -or $line.Result -notmatch '^(\d+) (\d+) (\d+)$') { throw 'missing idle tree IDs' }
        $owned = foreach ($index in 1,2,3) {
            [Diagnostics.Process]::GetProcessById([int]$Matches[$index])
        }
        $clients += $owned
        foreach ($process in $owned) {
            $null = $process.Handle
            if ($process.WaitForExit(0)) { throw "idle process exited early: $($process.Id)" }
        }
        $caller.StandardInput.WriteLine('exit 12')
        $caller.StandardInput.Flush()
        if (!$caller.WaitForExit(5000) -or $caller.ExitCode -ne 12) { throw 'lost caller status' }
        $deadline = [Diagnostics.Stopwatch]::StartNew()
        foreach ($process in $owned) {
            if (!$process.WaitForExit([Math]::Max(0, 5000 - [int]$deadline.ElapsedMilliseconds))) {
                throw "idle process survived normal caller exit: $target PID $($process.Id)"
            }
        }
        if ($clients[0].HasExited -or $clients[1].HasExited) { throw 'caller closed unrelated session' }
        Write-Output "caller exit=12 target=${target}--pipe client/root/leaf stopped in $($deadline.ElapsedMilliseconds) ms"
    }
    # Keep the descendant off the pseudoconsole. Its lifetime must be
    # bounded by the session job, even when the root exits successfully.
    $treeCommand = @'
$info = [Diagnostics.ProcessStartInfo]::new('powershell.exe','-NoProfile -NonInteractive -Command Start-Sleep 30')
$info.UseShellExecute = $false
$info.CreateNoWindow = $true
$leaf = [Diagnostics.Process]::Start($info)
[Console]::WriteLine("$PID $($leaf.Id)")
if ([Console]::ReadLine() -eq 'finish') { exit 19 }
exit 21
'@
    foreach ($finish in $true,$false) {
        $tree = Start-HostedProbe @('--client',"$($server.Id)",'--pipe','--',
            'powershell.exe','-NoProfile','-NonInteractive','-Command',$treeCommand)
        $clients += $tree
        $ids = $tree.StandardOutput.ReadLineAsync()
        if (!$ids.Wait(5000) -or $ids.Result -notmatch '^(\d+) (\d+)$') { throw 'no process tree' }
        $parent = [Diagnostics.Process]::GetProcessById([int]$Matches[1])
        $leaf = [Diagnostics.Process]::GetProcessById([int]$Matches[2])
        try {
            # Retain actual handles so the root status remains queryable after exit.
            $null = $parent.Handle
            $null = $leaf.Handle
            if ($leaf.HasExited -or $parent.HasExited) { throw 'missing live descendant' }
            if ($finish) {
                $tree.StandardInput.WriteLine('finish')
                $tree.StandardInput.Flush()
            } else {
                $tree.Kill()
            }
            if (!$tree.WaitForExit(5000) -or !$parent.WaitForExit(5000) -or !$leaf.WaitForExit(5000)) {
                throw "process tree survived finish=$finish exited client=$($tree.HasExited) root=$($parent.HasExited) leaf=$($leaf.HasExited)"
            }
            if ($finish -and ($tree.ExitCode -ne 19 -or $parent.ExitCode -ne 19)) {
                throw "lost root status, client=$($tree.ExitCode) root=$($parent.ExitCode)"
            }
            if ($clients[0].HasExited -or $clients[1].HasExited) { throw 'unrelated session closed' }
        } finally {
            $parent.Dispose()
            $leaf.Dispose()
        }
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
    foreach ($concurrent in $false,$true) {
        if (!$StreamProbe) { break }
        $peer = $null
        if ($concurrent) {
            [IO.File]::Delete("$root/reload.pid")
            # Hold a second client on stdin until the reload child is running.
            $peer = Start-HostedProbe @('--client',"$($server.Id)",'--pipe','--',
                'cmd.exe','/d','/q','/c','echo ready&set /p token=&exit /b 37')
            $clients += $peer
            $readyLine = $peer.StandardOutput.ReadLineAsync()
            if (!$readyLine.Wait(5000) -or $readyLine.Result -cne 'ready') { throw 'reload peer not ready' }
        }
        $stream = Start-HostedProbe @('--client',"$($server.Id)",'-dinfo','-lnever','--script',$StreamScript,
            '-e',$StreamProbe,'session')
        $clients += $stream
        $log = $stream.StandardError.ReadToEndAsync()
        $deadline = [Diagnostics.Stopwatch]::StartNew()
        $child = $null
        try {
            while (!$stream.HasExited -and $deadline.ElapsedMilliseconds -lt 20000) {
                if ([IO.File]::Exists("$root/reload.pid")) {
                    try {
                        $record = [IO.File]::ReadAllText("$root/reload.pid")
                        if ($record -match '^([0-9]+)\n$') {
                            $child = [Diagnostics.Process]::GetProcessById([int]$Matches[1])
                            $null = $child.Handle
                            break
                        }
                    } catch [IO.IOException] { }
                }
                Start-Sleep -Milliseconds 10
            }
            if ($peer) {
                if (!$child -or $child.HasExited -or $peer.HasExited) { throw 'reload did not overlap peer' }
                $peer.StandardInput.WriteLine('finish')
                $peer.StandardInput.Close()
                if (!$peer.WaitForExit(5000) -or $peer.ExitCode -ne 37) {
                    throw "reload peer exit=$($peer.ExitCode)"
                }
            }
            if (!$stream.WaitForExit([Math]::Max(0,20000-[int]$deadline.ElapsedMilliseconds))) {
                throw 'hosted pipe reload timed out'
            }
            $status = if (!$child) { 'unobserved' } elseif ($child.HasExited) { $child.ExitCode } else { 'running' }
            $diagnostic = if ($log.Wait(1000)) { $log.Result.Trim() } else { 'stderr still open' }
            Write-Output "hosted reload child=$status client=$($stream.ExitCode) serverExited=$($server.HasExited) elapsed=$($deadline.ElapsedMilliseconds)ms concurrent=$concurrent log=$diagnostic"
            if ($stream.ExitCode -ne 43 -or $status -ne 43 -or $server.HasExited) {
                throw 'hosted pipe reload failed'
            }
        } finally {
            if ($child) { $child.Dispose() }
        }
    }
    # Terminating the server must release both jobs without help from stdin
    # closure or client-side cleanup. Keep handles open to observe the exits.
    $pendingClients = @()
    $descendants = @()
    foreach ($n in 1,2) {
        $active = Start-HostedProbe @('--client',"$($server.Id)",'--pipe','--',
            'powershell.exe','-NoProfile','-NonInteractive','-Command',$idleTree)
        $clients += $active
        $pendingClients += $active
        $line = $active.StandardOutput.ReadLineAsync()
        if (!$line.Wait(5000) -or $line.Result -notmatch '^(\d+) (\d+)$') { throw 'missing shutdown tree' }
        foreach ($index in 1,2) {
            $member = [Diagnostics.Process]::GetProcessById([int]$Matches[$index])
            $null = $member.Handle
            $descendants += $member
            $clients += $member
        }
    }
    if (($descendants.Id | Sort-Object -Unique).Count -ne 4) { throw 'expected two distinct trees' }
    foreach ($member in ($pendingClients + $descendants)) {
        if ($member.HasExited) { throw "process exited before shutdown: $($member.Id)" }
    }
    $shutdown = [Diagnostics.Stopwatch]::StartNew()
    $server.Kill()
    if (!$server.WaitForExit(5000)) { throw 'server shutdown timed out' }
    foreach ($member in ($pendingClients + $descendants)) {
        if (!$member.WaitForExit([Math]::Max(0,5000 - [int]$shutdown.ElapsedMilliseconds))) {
            throw "process survived shutdown: $($member.Id)"
        }
    }
    if ($pendingClients.ExitCode -contains 0) { throw 'canceled command reported success' }
    Write-Output "server shutdown reaped both active trees $($descendants.Id)"
} finally {
    foreach ($p in ($clients + $server)) {
        if ($p) {
            if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }
            $p.Dispose()
        }
    }
    # A canceled client can exit before its ConPTY child releases the cwd.
    for ($attempt=0; ; ++$attempt) {
        try { [IO.Directory]::Delete($root,$true); break }
        catch [IO.IOException] {
            if ($attempt -ge 40) { throw }
            Start-Sleep -Milliseconds 50
        }
    }
}
