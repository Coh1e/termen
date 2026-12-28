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
} finally {
    if($server){
        if(!$server.HasExited){$server.Kill($true);$server.WaitForExit()}
        $server.Dispose()
    }
    [IO.Directory]::Delete($lab,$true)
}
