param([Parameter(Mandatory)][string]$Exe,[Parameter(Mandatory)][string]$Probe)
$ErrorActionPreference='Stop'
& "$PSScriptRoot/require_schedule.ps1"
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class SpawnWindow {
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindow(string cls,string title);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr p,IntPtr prev,string cls,string title);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w,out uint pid);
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
    public static bool Sixel(IntPtr w,uint owner) {
        IntPtr view=FindWindowEx(w,IntPtr.Zero,"TermoleViewWindow",null);
        if (owner==0 || Owner(view)!=owner) return false;
        IntPtr dc=GetDC(view), target=CreateCompatibleDC(dc);
        IntPtr bitmap=CreateCompatibleBitmap(dc,128,64), old=SelectObject(target,bitmap);
        try {
            if (!PrintWindow(view,target,3)) return false;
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
$server=$null
try {
    $null=New-Item -ItemType Directory "$lab/src","$lab/tests"
    Copy-Item -LiteralPath $Probe -Destination $tool
    $server=Start-SpawnProbe @('--server','--print-pid=1')
    $ready=$server.StandardOutput.ReadToEndAsync()
    if(!$ready.Wait(3000) -or $ready.Result.Trim() -ne "$($server.Id)"){throw 'server unavailable'}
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
        if ($i -eq 100) { throw 'missing Sixel or wrong DEC 5 background' }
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
} finally {
    if($server){
        if(!$server.HasExited){$server.Kill($true);$server.WaitForExit()}
        $server.Dispose()
    }
    [IO.Directory]::Delete($lab,$true)
}
