param([Parameter(Mandatory)][string]$Exe,[Parameter(Mandatory)][string]$Probe)
$ErrorActionPreference='Stop'
& "$PSScriptRoot/require_schedule.ps1"
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class SpawnWindow {
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindow(string cls,string title);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr p,IntPtr prev,string cls,string title);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr w,out uint pid);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr w,uint msg,uint wp,IntPtr lp);
    public static IntPtr Find(string title) { return FindWindow("TermoleCGui",title); }
    public static uint Owner(IntPtr w) {
        uint pid;
        return GetWindowThreadProcessId(w,out pid)==0 ? 0 : pid;
    }
    [DllImport("user32.dll")] static extern IntPtr GetDC(IntPtr w);
    [DllImport("user32.dll")] static extern int ReleaseDC(IntPtr w, IntPtr dc);
    [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr w,IntPtr dc,uint flags);
    [DllImport("gdi32.dll")] static extern IntPtr CreateCompatibleDC(IntPtr dc);
    [DllImport("gdi32.dll")] static extern IntPtr CreateCompatibleBitmap(IntPtr dc,int width,int height);
    [DllImport("gdi32.dll")] static extern IntPtr SelectObject(IntPtr dc,IntPtr obj);
    [DllImport("gdi32.dll")] static extern bool DeleteObject(IntPtr obj);
    [DllImport("gdi32.dll")] static extern bool DeleteDC(IntPtr dc);
    [DllImport("gdi32.dll")] static extern uint GetPixel(IntPtr dc,int x,int y);
    public static string Pixels;
    public static bool Sixel(IntPtr w,uint owner) {
        IntPtr view=FindWindowEx(w,IntPtr.Zero,"TermoleViewWindow",null);
        if (owner==0 || Owner(view)!=owner) return false;
        IntPtr dc=GetDC(view), target=CreateCompatibleDC(dc);
        IntPtr bitmap=CreateCompatibleBitmap(dc,128,64), old=SelectObject(target,bitmap);
        try {
            if (!PrintWindow(view,target,3)) { Pixels="PrintWindow failed"; return false; }
            Pixels=String.Format("{0:X6}/{1:X6}/{2:X6}",GetPixel(target,40,3),GetPixel(target,90,3),GetPixel(target,124,3));
            for (int y=0;y<64;y++) {
                if (GetPixel(target,40,y)==0xff0000 && GetPixel(target,90,y)==0x0000ff)
                    return GetPixel(target,124,y)==0x00ff00;
            }
            return false;
        } finally {
            SelectObject(target,old);
            DeleteObject(bitmap);
            DeleteDC(target);
            ReleaseDC(view,dc);
        }
    }
    [DllImport("user32.dll")] static extern bool ClientToScreen(IntPtr view,ref Point point);
    struct Point { public int x,y; }
    public static void Input(IntPtr w,uint owner,int phase) {
        IntPtr v=FindWindowEx(w,IntPtr.Zero,"TermoleViewWindow",null);
        void Post(uint m,uint k=0,uint l=0) {
            if (owner==0 || Owner(v)!=owner || !PostMessageW(v,m,k,(IntPtr)unchecked((int)l)))
                throw new Exception("probe input delivery failed");
        }
        Point p=new Point{x=1,y=1};
        if (!ClientToScreen(v,ref p)) throw new Exception("missing view");
        void Wheel(int delta,char mark) {
            Post(0x20a,(uint)delta<<16,((uint)p.y<<16)|(ushort)p.x);
            Post(0x102,mark,1);
        }
        if (phase==0) { Wheel(39,'a'); Wheel(1,'b'); Wheel(-40,'c'); }
        else if (phase<=2) { Wheel(40,'d'); Wheel(-40,'e'); }
        else if (phase==3) {
            foreach(char c in "ghi") Wheel(40,c);
            void KeyPair(uint vk,uint scan) {
                uint bits=(scan<<16)|1;
                Post(256,vk,bits); Post(257,vk,bits|0xc0000000);
            }
            KeyPair(13,0x1c); KeyPair(13,0x11c); KeyPair(37,0x14b); KeyPair(37,0x4b);
            KeyPair(0x67,0x47); KeyPair(0xba,0x27); KeyPair(0xc0,0x29); KeyPair(0xde,0x28);
            KeyPair(0x84,0x6d); KeyPair(0x61,0x4f); KeyPair(0x79,0x44); KeyPair(0x7a,0x57);
            KeyPair(0x7c,0x64); KeyPair(0x7e,0x66); KeyPair(0x87,0x76);
            foreach(uint flags in new uint[]{65536,65540,131072,131076}) {
                Post(0x20b,flags); Post(0x20c,flags);
            }
            Post(0x201); Post(0x204); Post(0x1f); Post(0x102,'!',1);
            Post(0x202); Post(0x205); Post(0x106,'x',0x20000001);
        } else {
            Post(0x10d); Post(257,16,0xc0360001); Post(257,17,0xc01d0001); Post(0x10e);
            Post(256,32,0x00390001); Post(256,32,0x40390001); Post(257,32,0xc0390001);
            Post(257,0x5d,0xc15d0001); Post(257,0xb0,0xc1190001);
            Post(256,0x87,0x00760001); Post(256,0x87,0x40760001); Post(257,0x87,0xc0760001);
            Post(0x102,'!',1);
        }
    }
    [DllImport("user32.dll")]public static extern bool ShowWindowAsync(IntPtr w,int n);
    [DllImport("user32.dll")]public static extern bool GetWindowRect(IntPtr w,[Out]int[] r);
    [DllImport("user32.dll")]public static extern bool GetClientRect(IntPtr w,[Out]int[] r);
    [DllImport("user32.dll")]public static extern bool SetWindowPos(IntPtr w,IntPtr a,int x,int y,int cx,int cy,int flags);
    [DllImport("user32.dll")]public static extern int GetWindowLongW(IntPtr w,int index);
    [DllImport("user32.dll")]public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
    [DllImport("user32.dll")] public static extern bool IsZoomed(IntPtr w);
    [DllImport("user32.dll")] public static extern IntPtr SendMessageTimeoutW(IntPtr w,uint msg,
        IntPtr wp,IntPtr lp,uint flags,uint timeout,out UIntPtr result);
    public static void CheckDisabledDoubleClick(IntPtr w,uint owner) {
        if (owner==0 || Owner(w)!=owner || IsZoomed(w) ||
            SendMessageTimeoutW(w,0xa3,(IntPtr)2,IntPtr.Zero,2,1000,out _) == IntPtr.Zero ||
            IsZoomed(w)) throw new Exception("disabled caption double-click maximized the window or timed out");
    }
    public static void ContinueProbe(IntPtr w,uint owner) {
        IntPtr view=FindWindowEx(w,IntPtr.Zero,"TermoleViewWindow",null);
        if (Owner(view)!=owner || owner==0 || !PostMessageW(view,258,'v',(IntPtr)1))
            throw new Exception("resize probe input failed");
    }
    public static void Button(IntPtr w,uint owner,uint message,uint button) {
        IntPtr view=FindWindowEx(w,IntPtr.Zero,"TermoleViewWindow",null);
        if (owner==0 || Owner(view)!=owner || !PostMessageW(view,message,button<<16,IntPtr.Zero))
            throw new Exception("mouse delivery failed");
    }
    public static void Close(IntPtr w,uint owner) {
        if (owner==0 || Owner(w)!=owner || !PostMessageW(w,16,0,IntPtr.Zero))
            throw new Exception("close delivery failed");
    }
    public static void Key(IntPtr w,uint owner,uint vk) {
        IntPtr view=FindWindowEx(w,IntPtr.Zero,"TermoleViewWindow",null);
        if (owner==0 || Owner(view)!=owner || !PostMessageW(view,256,vk,(IntPtr)1) ||
            !PostMessageW(view,257,vk,(IntPtr)unchecked((int)0xc0000001))) throw new Exception("key delivery failed");
    }
}
'@
$Exe=(Resolve-Path $Exe).Path
$lab=[IO.Directory]::CreateTempSubdirectory('termole-spawn-').FullName
$tool="$lab/hosted-test.exe"
function Start-SpawnProbe([string[]]$Arguments) {
    $si=[Diagnostics.ProcessStartInfo]::new($Exe)
    $si.UseShellExecute=$false
    $si.WorkingDirectory=$lab
    $si.Environment['XDG_CONFIG_HOME']=$lab
    $si.Environment['APPDATA']=$lab
    $si.RedirectStandardOutput=$true
    $si.RedirectStandardError=$true
    foreach($arg in $Arguments){$si.ArgumentList.Add($arg)}
    [Diagnostics.Process]::Start($si)
}
function Wait-SpawnWindow([string]$Title) {
    for($i=0;$i -lt 500;$i++){
        $w=[SpawnWindow]::Find($Title)
        if($w -ne [IntPtr]::Zero){return $w}
        if($source.HasExited){throw "source exit $($source.ExitCode) $($source.StandardError.ReadToEnd())"}
        Start-Sleep -Milliseconds 20
    }
    throw "missing window $Title"
}
function Test-HostedFrameReload {
    $js="$lab/second.js"
    $cfg="$lab/second.toml"
    $font="$lab/font.toml"
    $plugin="$lab/count.js"
    $base=@'
termole.set("main.locked-title", true);
function count(event) {
    const state = termole.sharedGet("test/windows") ?? {count: 0};
    termole.sharedSet("test/windows", {count: ++state.count});
    termole.set("main.title", event.type + "-" + state.count);
}
termole.on("ready", count);
termole.on("reload", count);
'@
    $base|Set-Content $plugin
    $base+';termole.bind("F8",()=>termole.set("main.title","resumed-"+termole.sharedGet("test/windows").count));'|Set-Content $js
    @('[csd]',"preferred='none'")|Set-Content $cfg
    ''|Set-Content $font
    $prefix=@('--client',"$($server.Id)")
    $cmd=@('--','cmd.exe','/d','/q')
    function Get-Style($w){[SpawnWindow]::GetWindowLongW($w,-16)}
    function Send-System($w,$code){
        [UIntPtr]$result=0
        if([SpawnWindow]::Owner($w) -ne $server.Id -or ![SpawnWindow]::SendMessageTimeoutW($w,0x112,$code,0,2,2000,[ref]$result)){throw 'system command timeout'}
    }
    function Wait-Style($w,$expect){
        for($i=0;$i -lt 100;$i++){
            if(((Get-Style $w) -band 0xcc0000) -eq $expect){return}
            Start-Sleep -Milliseconds 20
        }
        throw ("style mismatch: {0:x8} expected {1:x8}" -f (Get-Style $w),$expect)
    }
    $first=$source=Start-SpawnProbe ($prefix+@('-o','csd.hide-when-maximized=true','--script',$plugin)+$cmd)
    $framed=Wait-SpawnWindow ready-1
    Send-System $framed 0xf030
    if(![SpawnWindow]::IsZoomed($framed) -or ((Get-Style $framed) -band 0xc00000)){throw 'maximized caption'}
    Send-System $framed 0xf120
    if([SpawnWindow]::IsZoomed($framed) -or !((Get-Style $framed) -band 0xc00000)){throw 'restored caption'}
    'maximized and restored'
    $second=$source=Start-SpawnProbe ($prefix+@('-c',$cfg,'-o','key-bindings.fullscreen=F11','--script',$js)+$cmd)
    $plain=Wait-SpawnWindow ready-2
    $first.Kill();$first.WaitForExit()
    $first.Dispose()
    Wait-Style $plain 0x80000
    [SpawnWindow]::Key($plain,$server.Id,122)
    Wait-Style $plain 0
    [SpawnWindow]::Key($plain,$server.Id,122)
    Wait-Style $plain 0x80000
    'borderless fullscreen restored'
    # Keep validation busy across the coordinator's 200 ms disconnect check.
    # Queue F8 while the window thread is evaluating the replacement.
    $base+';const until=Date.now()+750;while(Date.now()<until){}'|Set-Content $js
    [uint32]$owner=0
    $tid=[SpawnWindow]::GetWindowThreadProcessId($plain,[ref]$owner)
    function Read-WindowTime {
        $server.Refresh()
        ($server.Threads|Where-Object Id -eq $tid).TotalProcessorTime.TotalMilliseconds
    }
    $initial=Read-WindowTime
    $abort=Start-SpawnProbe @('reload',"$($server.Id)")
    $clock=[Diagnostics.Stopwatch]::StartNew()
    do {
        Start-Sleep -Milliseconds 10
        $elapsed=(Read-WindowTime)-$initial
    }while($elapsed -lt 100 -and $clock.ElapsedMilliseconds -lt 500)
    if($elapsed -lt 100){throw 'window did not begin validation'}
    "validation active, thread CPU delta $elapsed ms at $($clock.ElapsedMilliseconds) ms"
    [SpawnWindow]::Key($plain,$server.Id,119)
    if($abort.HasExited){throw "premature exit $($abort.ExitCode)"}
    $abort.Kill();$abort.WaitForExit();$abort.Dispose()
    "caller terminated before candidate finished"
    if((Wait-SpawnWindow resumed-2) -ne $plain){throw 'lost realm'}
    'aborted reload retained shared value and F8'
    $third=$source=Start-SpawnProbe ($prefix+@('-c',$font,'--script',$plugin)+$cmd)
    $thirdWindow=Wait-SpawnWindow ready-3
    $base|Set-Content $js
    @('[main]',"font='Consolas:pixelsize=23:fontfeatures=ss01:fontfeatures=cv01=1'")|Set-Content $font
    @('[main]','unknown-key=true')|Set-Content $cfg
    $reject=Start-SpawnProbe @('reload',"$($server.Id)")
    if(!$reject.WaitForExit(5000) -or $reject.ExitCode -ne 1){throw 'rejection failed'}
    Wait-Style $plain 0x80000
    ''|Set-Content $cfg
    $commit=Start-SpawnProbe @('reload',"$($server.Id)")
    if(!$commit.WaitForExit(5000) -or $commit.ExitCode){throw "commit failed $($commit.StandardError.ReadToEnd())"}
    $after=@((Wait-SpawnWindow reload-1),(Wait-SpawnWindow reload-2))
    if($plain -notin $after -or $thirdWindow -notin $after){throw 'window identities changed'}
    if(!((Get-Style $plain) -band 0xc00000)){throw 'missing caption after reload'}
    'two windows preserved and caption restored'
    foreach($w in $after){[SpawnWindow]::Close($w,$server.Id)}
    foreach($p in $second,$third){
        if(!$p.WaitForExit(5000) -or $p.ExitCode -ne 130){throw "close $($p.ExitCode)"}
    }
    foreach($p in $second,$third,$reject,$commit){$p.Dispose()}
}
$server=$null
try {
    $null=New-Item -ItemType Directory "$lab/src","$lab/tests"
    Copy-Item -LiteralPath $Probe -Destination $tool
    $server=Start-SpawnProbe @('--server','--print-pid=1')
    $ready=$server.StandardOutput.ReadToEndAsync()
    if(!$ready.Wait(3000) -or $ready.Result.Trim() -ne "$($server.Id)"){throw 'server unavailable'}
    # The original resize probe replies to the theme report immediately with OSC 133.
    # Its new commandEnd handler must see the new widths and the preceding rows.
    $previousDpi=[SpawnWindow]::SetThreadDpiAwarenessContext(-4)
    $p=$null
    try {
        $listener='let count = 0;
       termole.bind("F9", () => { throw Error("staged shortcut"); });
       termole.on("commandEnd", e => {
         const rows = tag === "new" ? 4 : count + 1;
         let marks = "";
         for (let y = 0; y < rows; y++) {
           const x = y >= 2 ? 4 : 2;
           termole.select(x, y, x, y);
           marks += termole.text("selected");
         }
         termole.select();
         termole.send(tag + (++count) + ":" + e.exitCode + marks);
       });'
        $base="$lab/base.toml"
        $theme="$lab/theme.toml"
        $scriptPath="$lab/shell.js"
        @("[main]","initial-color-theme='dark'","[key-bindings]","reload-config='F6'")|Set-Content $base
        @("[main]","initial-color-theme='light'","[csd]","color='123456'","button-color='abcdef'","border-color='112233'","double-click-to-maximize=false")|Set-Content $theme
        ('const tag="old";'+$listener)|Set-Content $scriptPath
        $p=Start-SpawnProbe @('--client',"$($server.Id)",'-W','47x13','--script',$scriptPath,'-o',"main.include=['$base', '$theme']",'-o','key-bindings.color-theme-toggle=F8','--',$tool,'--resize-probe')
        $err=$p.StandardError.ReadToEndAsync()
        function Wait-Stage($name) {
            for ($i=0;$i -lt 500;$i++) {
                $hwnd=[SpawnWindow]::Find($name)
                if ($hwnd -and [SpawnWindow]::Owner($hwnd) -eq $server.Id) { return $hwnd }
                if ($p.HasExited) { throw ("$name exit={0:x8} {1}" -f $p.ExitCode,$err.Result) }
                Start-Sleep -Milliseconds 20
            }
            throw "timeout $name"
        }
        $w=Wait-Stage visibility-ready

        $orig=[int[]]::new(4)
        $null=[SpawnWindow]::GetClientRect($w,$orig)
        [SpawnWindow]::CheckDisabledDoubleClick($w,$server.Id)
        "initial $orig, caption double-click disabled"
        [SpawnWindow]::ContinueProbe($w,$server.Id)
        $null=Wait-Stage visibility-minimize
        $null=[SpawnWindow]::ShowWindowAsync($w,6)
        $null=Wait-Stage visibility-restore
        $null=[SpawnWindow]::ShowWindowAsync($w,9)
        $null=Wait-Stage theme-reload-ready
        $dark=@("[main]","initial-color-theme='dark'","[csd]","preferred='none'","[tweak]","grapheme-width-method='wcswidth'")
        ('const tag="new";'+$listener)|Set-Content $scriptPath
        ($dark+'unknown-key=true')|Set-Content $theme
        $reload=Start-SpawnProbe @('reload',"$($server.Id)")
        if(!$reload.WaitForExit(5000) -or $reload.ExitCode -ne 1){throw "reload not rejected"}
        if(!([SpawnWindow]::GetWindowLongW($w,-16) -band 0xc00000)){throw "caption lost"}
        [SpawnWindow]::ContinueProbe($w,$server.Id)
        $null=Wait-Stage theme-retry-ready
        $dark|Set-Content $theme
        [SpawnWindow]::Key($w,$server.Id,117)
        $null=Wait-Stage theme-toggle-ready
        $r=[int[]]::new(4)
        $null=[SpawnWindow]::GetWindowRect($w,$r)
        "outer $r"
        if($r[2]-$r[0] -ne $orig[2] -or $r[3]-$r[1] -ne $orig[3] -or ([SpawnWindow]::GetWindowLongW($w,-16) -band 0xc40000)){throw 'borderless mismatch'}
        [SpawnWindow]::Key($w,$server.Id,119)
        $null=Wait-Stage size-probe-ready
        $null=[SpawnWindow]::SetWindowPos($w,0,0,0,($r[2]-$r[0]+129),($r[3]-$r[1]+85),22)
        if(!$p.WaitForExit(10000) -or $p.ExitCode -ne 42){throw "resize status $($p.ExitCode)"}
        "theme reload and resize exit=$($p.ExitCode)"
    } finally {
        if ($previousDpi) { $null=[SpawnWindow]::SetThreadDpiAwarenessContext($previousDpi) }
        if ($p) {
            if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }
            $p.Dispose()
        }
    }
    $keys=Start-SpawnProbe @('--client',"$($server.Id)",'-o','text-bindings.a=Return',
        '-o','text-bindings.b=KP_Enter','-o','text-bindings.c=Left','-o','text-bindings.d=KP_Left',
        '-o','text-bindings.e=KP_7','-o','text-bindings.f=semicolon','-o','text-bindings.g=quoteleft',
        '-o','text-bindings.h=quoteright','-o','text-bindings.i=R1','-o','text-bindings.中文\x00\x1b[A=F10 L1',
        '-o','mouse-bindings.noop=BTN_SIDE BTN_EXTRA','--',$tool,'--keypad-probe')
    try {
        $phase=0
        foreach ($title in 'wheel-probe-ready','wheel-disabled','wheel-application','keypad-probe-ready','kitty-probe-ready') {
            $view=Wait-SpawnWindow $title
            Write-Output "phase $phase $title"
            [SpawnWindow]::Input($view,$server.Id,$phase++)
        }
        if (!$keys.WaitForExit(10000) -or $keys.ExitCode -ne 43) { throw 'keypad mismatch' }
        Write-Output "keypad status $($keys.ExitCode)"
    } finally {
        if (!$keys.HasExited) { $keys.Kill(); $keys.WaitForExit() }
        if ($keys.ExitCode -ne 43) { Write-Output ("exit={0:X8} {1}" -f $keys.ExitCode,$keys.StandardError.ReadToEnd()) }
        $keys.Dispose()
    }
    foreach($hosted in $false,$true){
        $options=@()
        $report='-'
        $title='spawn-src'
        if($hosted){
            $options=@('--client',"$($server.Id)")
            $report="$lab/tests".Replace('\','/')
            $title='spawn-tests'
        }
        $source=Start-SpawnProbe ($options+@('-D','src','-o',"shell=`"$tool`" --spawn-child",
            '-o','key-bindings.spawn-terminal=F6','-o','key-bindings.quit=F8','--',$tool,'--spawn-source',$report))
        try {
            $owner=if($hosted){$server.Id}else{$source.Id}
            $parent=Wait-SpawnWindow 'spawn-source-ready'
            if([SpawnWindow]::Owner($parent) -ne $owner){throw 'wrong parent owner'}
            [SpawnWindow]::Key($parent,$owner,0x75)
            $child=Wait-SpawnWindow $title
            $pid2=[SpawnWindow]::Owner($child)
            if($child -eq $parent -or !$pid2){throw 'missing child'}
            $same=$pid2 -eq $owner
            Write-Output "hosted=$hosted title=$title parent=$owner child=$pid2 same=$same"
            [SpawnWindow]::Key($child,$pid2,0x77)
            for($i=0;$i -lt 500 -and [SpawnWindow]::Owner($child);$i++){Start-Sleep -Milliseconds 20}
            if([SpawnWindow]::Owner($child) -or $source.HasExited -or
               [SpawnWindow]::Find('spawn-source-ready') -ne $parent){throw 'child close affected parent'}
            [SpawnWindow]::Key($parent,$owner,0x77)
            if(!$source.WaitForExit(10000) -or $source.ExitCode -ne 130 -or
               [SpawnWindow]::Owner($parent) -or $server.HasExited){throw "parent close exit=$($source.ExitCode)"}
            if($same -ne $hosted){throw 'spawned window ownership mismatch'}
        } finally {
            if(!$source.HasExited){$source.Kill($true);$source.WaitForExit()}
            $source.Dispose()
        }
    }
    # v0.2.9 hosted.zig --sixel-probe and --pipe-sink. Keep the original
    # snapshot, DEC 5 background and child exit-code checks across reload.
    $first='["'+$tool+'" --pipe-sink "'+$lab+'\first"]'
    $second='["'+$tool+'" --pipe-sink "'+$lab+'\second"]'
    Set-Content "$lab/pipes.toml" @"
[colors]
foreground="00ff00"
background="000000"
[key-bindings]
pipe-visible=['''$second F7''','''$first F8 F9''']
[mouse-bindings]
pipe-visible=['''$first BTN_EXTRA''','''$second BTN_EXTRA-2''']
"@
    $override="key-bindings.pipe-visible=['''$first F7''','''$second F8 F9''']"
    $held=Start-SpawnProbe @('--client',"$($server.Id)",'--hold','-T','held terminal',
        '-o','mouse-bindings.quit=BTN_SIDE','-o','locked-title=yes','-c','pipes.toml',
        '-o',$override,'-D','src','-e',$tool,'--sixel-probe',"$lab/tests".Replace('\','/'))
    try {
        $window=Wait-SpawnWindow 'held terminal'
        if ($held.WaitForExit(500)) { throw 'premature held exit' }
        for ($i=0;$i -lt 100 -and ![SpawnWindow]::Sixel($window,$server.Id);$i++) {
            Start-Sleep -Milliseconds 20
        }
        if ($i -eq 100) { Write-Output ([SpawnWindow]::Pixels); throw 'missing Sixel or wrong DEC 5 background' }
        Write-Output 'held Sixel blue/red and green DEC 5 background passed'
        foreach ($step in 'F7','F9','extra','double') {
            if ($step -eq 'F9') {
                $reload=Start-SpawnProbe @('reload',"$($server.Id)")
                try {
                    if (!$reload.WaitForExit(10000)) { throw 'held reload timeout' }
                    if ($reload.ExitCode) {
                        $reason=$held.StandardError.ReadLineAsync()
                        if ($reason.Wait(1000)) { Write-Output $reason.Result }
                        throw "held reload failed $($reload.ExitCode) $($reload.StandardError.ReadToEnd())"
                    }
                    if ([SpawnWindow]::Owner($window) -ne $server.Id -or
                        ![SpawnWindow]::Sixel($window,$server.Id)) { throw 'held window or Sixel lost on reload' }
                    if ([SpawnWindow]::Find('held terminal') -ne $window) { throw 'held title lost on reload' }
                } finally { $reload.Dispose() }
            }
            $path=if ($step -in 'F7','extra') { "$lab/first" } else { "$lab/second" }
            [IO.File]::WriteAllText($path,'')
            $diagnostic=$held.StandardError.ReadLineAsync()
            switch ($step) {
                F7 { [SpawnWindow]::Key($window,$server.Id,0x76) }
                F9 { [SpawnWindow]::Key($window,$server.Id,0x78) }
                extra { [SpawnWindow]::Button($window,$server.Id,0x20b,2) }
                double { [SpawnWindow]::Button($window,$server.Id,0x20d,2) }
            }
            if (!$diagnostic.Wait(5000)) { throw "$step diagnostic timeout" }
            $snapshot=[IO.File]::ReadAllText($path)
            Write-Output "$step snapshot=[$snapshot] diagnostic=[$($diagnostic.Result)]"
            if ($snapshot -cne 'tests|END' -or $diagnostic.Result -cne 'termole: pipe process exited (23)') {
                throw "$step pipe mismatch"
            }
        }
        [SpawnWindow]::Button($window,$server.Id,0x20b,1)
        if (!$held.WaitForExit(10000) -or $held.ExitCode -ne 57) { throw 'lost held status 57' }
        Write-Output 'held terminal closed with status 57'
    } finally {
        if (!$held.HasExited) { $held.Kill(); $held.WaitForExit() }
        $held.Dispose()
    }
    Set-Content -LiteralPath "$lab/pipe-selection.js" -Encoding utf8NoBOM @'
termole.bind("F6", () => {
  if (termole.text("command-output") !== "历史\nABCDE\n末尾\n") throw Error("command snapshot mismatch");
  termole.select(1, 0, 3, 0);
  termole.set("main.locked-title", true);
  termole.set("main.title", "pipe-selected-ready");
});
'@
    $actions='visible','scrollback','command-output','selected'
    $visible="ABCDE`n末尾`nprompt`n1`n2`n3`n4`n5`n6`n7`n8`n9`nEND"
    $mismatches=@()
    $expected=$visible,"> cmd`n历史`n$visible","历史`nABCDE`n末尾`n",'BCD'
    $marker="$lab/snapshot"
    foreach ($hosted in $false,$true) {
        $items=@()
        if ($hosted) { $items+=@('--client',"$($server.Id)") }
        $items+=@('--hold','--script','pipe-selection.js','-W','47x13','-D','src')
        for ($i=0;$i -lt 4;$i++) {
            $items+=@('-o',('key-bindings.pipe-'+$actions[$i]+'=["'+$tool+'" --pipe-sink "'+$marker+'" --exact] F'+(7+$i)))
        }
        $items+=@('-o','key-bindings.search-start=F4','-o','search-bindings.find-prev=F3',
                  '-o','search-bindings.find-next=F2','--',$tool,'--pipe-source')
        $source=Start-SpawnProbe $items
        try {
            $owner=if($hosted){$server.Id}else{$source.Id}
            $window=Wait-SpawnWindow 'pipe-source-ready'
            if ([SpawnWindow]::Owner($window) -ne $owner) { throw 'wrong snapshot owner' }
            for ($i=0;$i -lt 4;$i++) {
                if ($i -eq 3) {
                    [SpawnWindow]::Key($window,$owner,0x75)
                    if ((Wait-SpawnWindow 'pipe-selected-ready') -ne $window) { throw 'selection window changed' }
                }
                [IO.File]::WriteAllText($marker,'')
                $line=$source.StandardError.ReadLineAsync()
                [SpawnWindow]::Key($window,$owner,(0x76+$i))
                if (!$line.Wait(5000)) { throw "pipe-$($actions[$i]) timeout" }
                $bytes=[IO.File]::ReadAllBytes($marker)
                $want=[Text.Encoding]::UTF8.GetBytes('src|'+$expected[$i])
                Write-Output "hosted=$hosted pipe-$($actions[$i]) bytes=$($bytes.Length) diagnostic=$($line.Result)"
                if ($line.Result -cne 'termole: pipe process exited (23)' -or
                    [Convert]::ToHexString($bytes) -cne [Convert]::ToHexString($want)) {
                    $mismatches+="hosted=$hosted pipe-$($actions[$i]) expected $([Convert]::ToHexString($want)) actual $([Convert]::ToHexString($bytes))"
                }
            }
            [SpawnWindow]::Close($window,$owner)
            if (!$source.WaitForExit(10000) -or $source.ExitCode -ne 58) { throw 'lost pipe source status 58' }
        } finally {
            if (!$source.HasExited) { $source.Kill(); $source.WaitForExit() }
            $source.Dispose()
        }
    }
    if ($mismatches.Count) { throw ($mismatches -join [Environment]::NewLine) }
    Test-HostedFrameReload
} finally {
    if($server){
        if(!$server.HasExited){$server.Kill($true);$server.WaitForExit()}
        $server.Dispose()
    }
    [IO.Directory]::Delete($lab,$true)
}
