param([Parameter(Mandatory)][string]$Exe,[Parameter(Mandatory)][string]$Control)
$ErrorActionPreference='Stop'
& "$PSScriptRoot/require_schedule.ps1"
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class ControlWindows {
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindow(string cls,string title);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr w,IntPtr prev,string cls,string title);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w,out uint pid);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr w);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr w,uint msg,uint wp,IntPtr lp);
    public static bool Ready(uint pid,string title,bool close) {
        IntPtr w=FindWindow("TermoleCGui",title);
        uint actual;
        return w!=IntPtr.Zero && GetWindowThreadProcessId(w,out actual)!=0 && pid==actual &&
            IsWindowVisible(FindWindowEx(w,IntPtr.Zero,"TermoleViewWindow",null)) &&
            (!close || PostMessageW(w,16,0,IntPtr.Zero));
    }
}
'@
$Exe=(Resolve-Path $Exe).Path
$lab=[IO.Directory]::CreateTempSubdirectory('termole-controller-').FullName
$children=[Collections.Generic.List[Diagnostics.Process]]::new()
function Start-ControlProbe([string[]]$Arguments) {
    $si=[Diagnostics.ProcessStartInfo]::new($Exe)
    $si.UseShellExecute=$false
    $si.WorkingDirectory=$lab
    $si.Environment['XDG_CONFIG_HOME']=$lab
    $si.Environment['APPDATA']=$lab
    $si.RedirectStandardInput=$true
    $si.RedirectStandardOutput=$true
    $si.RedirectStandardError=$true
    foreach($arg in $Arguments){$si.ArgumentList.Add($arg)}
    $child=[Diagnostics.Process]::Start($si)
    $children.Add($child)
    $child
}
function Wait-ControlTitle([string]$Title) {
    for ($i=0;$i -lt 500;++$i) {
        if ([ControlWindows]::Ready($server.Id,$Title,$false)) { return }
        Start-Sleep -Milliseconds 20
    }
    throw "missing window $Title"
}
try {
    $null=New-Item -ItemType Directory "$lab/src","$lab/tests"
    Copy-Item -LiteralPath $Control -Destination "$lab/control.js"
    $server=Start-ControlProbe @('--server','--print-pid=1')
    $ready=$server.StandardOutput.ReadToEndAsync()
    if(!$ready.Wait(3000) -or $ready.Result.Trim() -ne "$($server.Id)"){throw 'server unavailable'}
    $client=@('--client',"$($server.Id)")
    $shell=Start-ControlProbe ($client+@('-D','src','-T','shell-control','-o','locked-title=yes',
        '-o','environment.TERMOLE_CHILD_MARK=from peer','--','cmd.exe','/d','/q'))
    $pipe=Start-ControlProbe ($client+@('-D','src','-T','pipe-control','-o','locked-title=yes',
        '--pipe','--','powershell.exe','-NoProfile','-NonInteractive','-Command','Start-Sleep -Seconds 60'))
    Wait-ControlTitle 'shell-control'
    Wait-ControlTitle 'pipe-control'
    $controller=Start-ControlProbe ($client+@('--script','control.js','--','cmd.exe','/d','/q'))
    Wait-ControlTitle 'controller-ok'
    if (!$shell.WaitForExit(10000) -or $shell.ExitCode -ne 43 -or
        !$pipe.WaitForExit(10000) -or $pipe.ExitCode -ne 130) { throw 'unexpected peer status' }
    if (![ControlWindows]::Ready($server.Id,'controller-ok',$true) -or !$controller.WaitForExit(5000) -or
        $controller.ExitCode -ne 130 -or $server.HasExited) { throw 'controller or server lifetime' }
    $errors=$controller.StandardError.ReadToEnd()
    if ($errors) { throw "controller diagnostic $errors" }
    Write-Output 'controller-ok shell=43 pipe=130 controller=130 server active'
} finally {
    foreach ($child in $children) {
        if (!$child.HasExited) { $child.Kill($true); $child.WaitForExit() }
        Write-Output "client $($child.Id) status $($child.ExitCode) $($child.StandardError.ReadToEnd())"
        $child.Dispose()
    }
    [IO.Directory]::Delete($lab,$true)
}
