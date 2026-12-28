param([Parameter(Mandatory)][string]$Exe,[Parameter(Mandatory)][string]$Probe)
$ErrorActionPreference='Stop'
& "$PSScriptRoot/require_schedule.ps1"
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class LinkProbe {
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindow(string cls,string title);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr p,IntPtr prev,string cls,string title);
    [DllImport("user32.dll")] public static extern IntPtr GetParent(IntPtr w);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w,out uint pid);
    [DllImport("user32.dll")] static extern IntPtr GetKeyboardLayout(uint thread);
    [DllImport("user32.dll")] static extern uint MapVirtualKeyExW(uint code,uint kind,IntPtr layout);
    [DllImport("user32.dll")] static extern short VkKeyScanExW(char letter,IntPtr layout);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr w,uint msg,uint wp,IntPtr lp);
    public static IntPtr View(uint pid,string title) {
        IntPtr p=FindWindow("TermoleCGui",title);
        uint owner;
        if (p==IntPtr.Zero || GetWindowThreadProcessId(p,out owner)==0 || owner!=pid) return IntPtr.Zero;
        return FindWindowEx(p,IntPtr.Zero,"TermoleViewWindow",null);
    }
    public static void Post(IntPtr w,uint pid,uint msg,uint wp,int lp) {
        uint owner;
        if (GetWindowThreadProcessId(w,out owner)==0 || owner!=pid || !PostMessageW(w,msg,wp,(IntPtr)lp))
            throw new Exception("window lost");
    }
    public static void Key(IntPtr w,uint pid,uint key) {
        uint owner;
        IntPtr layout=GetKeyboardLayout(GetWindowThreadProcessId(w,out owner));
        int bits=1|((int)(MapVirtualKeyExW(key,0,layout)&255)<<16);
        Post(w,pid,256,key,bits);
        Post(w,pid,257,key,bits|unchecked((int)0xc0000000));
    }
    public static string Punctuation(IntPtr w,out int key) {
        uint owner;
        IntPtr layout=GetKeyboardLayout(GetWindowThreadProcessId(w,out owner));
        foreach (char c in ".,;/-=[]") {
            key=VkKeyScanExW(c,layout);
            if (key>=0 && key<=255) return c.ToString();
        }
        throw new Exception("no unshifted punctuation");
    }
}
'@
$lab=[IO.Directory]::CreateTempSubdirectory('termole-links-').FullName
$tool=Join-Path $lab '命令 探针.exe'
$config=Join-Path $lab 'links.toml'
$file=Join-Path $lab 'url launch.txt'
$uri='https://example.invalid/中文?a=1&b=%20#xyz'
function Start-LinkProcess([string[]]$Arguments) {
    $si=[Diagnostics.ProcessStartInfo]::new($Exe)
    $si.WorkingDirectory=$lab
    $si.UseShellExecute=$false
    $si.Environment['XDG_CONFIG_HOME']=$lab
    $si.Environment['APPDATA']=$lab
    $si.RedirectStandardError=$true
    foreach ($arg in $Arguments) { $si.ArgumentList.Add($arg) }
    [Diagnostics.Process]::Start($si)
}
function Wait-LinkView($Title) {
    for ($n=0;$n -lt 250;++$n) {
        $view=[LinkProbe]::View($child.Id,$Title)
        if ($view -ne [IntPtr]::Zero) { return $view }
        if ($child.HasExited) { throw "early exit $($child.ExitCode)" }
        Start-Sleep -Milliseconds 20
    }
    throw "no title $Title"
}
function Send-LinkKey([int]$Key) {
    [LinkProbe]::Key($view,$child.Id,$Key)
    Start-Sleep -Milliseconds 100
}
$child=$null
try {
    Copy-Item -LiteralPath $Probe -Destination $tool
    if ((Get-FileHash $tool).Hash -ne (Get-FileHash $Probe).Hash) { throw 'fixture mismatch' }
    [IO.File]::WriteAllText($file,'')
    # Never grant a system browser request. Only the two explicit test sinks are used.
    [IO.File]::WriteAllText("$lab/deny.js",'exit(1);')
    $launch=@'
[tui]
url='deny.js'
[key-bindings]
regex-launch = ['[issue] F8 F9', '[hash] F10']
['regex:issue']
regex = 'id:([A-Z]+ [0-9]+)'
launch = '"PROBE" --regex-sink "TARGET" issue ${match}'
['regex:hash']
regex = 'rev:([0-9a-f]+)'
launch = '"PROBE" --regex-sink "TARGET" hash ${match}'
[url]
launch = '"PROBE" --url-sink "TARGET" ${url}'
'@
    $launch=$launch.Replace('PROBE',$tool).Replace('TARGET',$file)
    [IO.File]::WriteAllText($config,$launch)
    $child=Start-LinkProcess @('--hold','-c',$config,'-o','key-bindings.show-urls-launch=F6',
        '-o','key-bindings.show-urls-persistent=F7','--',$tool,'--url-source')
    $view=Wait-LinkView 'url-launch-ready'
    $symbol=0
    $letter=[LinkProbe]::Punctuation($view,[ref]$symbol)
    foreach ($i in 0..8) {
        if ($i -eq 1 -or $i -eq 3) {
            $bad=$i -eq 1
            $text=if ($bad) { "[url]`nlaunch='invalid.exe'" } else { "$launch`nlabel-letters='${letter}äé'" }
            [IO.File]::WriteAllText($config,$text)
            $reload=Start-LinkProcess @('reload',"$($child.Id)")
            try {
                if (!$reload.WaitForExit(5000) -or $reload.ExitCode -ne [int]$bad) { throw "case $i reload" }
            } finally { $reload.Dispose() }
            if ($bad) {
                $line=$child.StandardError.ReadLineAsync()
                if (!$line.Wait(3000) -or $line.Result -cne 'termole: reload failed (InvalidCommand)') { throw 'wrong command diagnostic' }
                [IO.File]::WriteAllText($config,$launch)
            }
        }
        if ($i -lt 2) { Send-LinkKey 117; Send-LinkKey 83 }
        elseif ($i -eq 2) {
            [LinkProbe]::Post($view,$child.Id,513,13,786452)
            [LinkProbe]::Post($view,$child.Id,514,0,786452)
            Start-Sleep -Milliseconds 150
        } else {
            if ($i -eq 3) { Send-LinkKey 118 }
            if ($i -eq 5) { Send-LinkKey 27 }
            if ($i -ge 5) { Send-LinkKey (@(119,120,121,119)[$i-5]) }
            Send-LinkKey $symbol
        }
        if (!$i) {
            [LinkProbe]::Post($view,$child.Id,513,1,1572888)
            [LinkProbe]::Post($view,$child.Id,514,0,1572888)
            [LinkProbe]::Post($view,$child.Id,258,81,1)
        }
        $expected=switch ($i) { 0 {''} 5 {''} 6 {'issue:AB 42'} 7 {'hash:dead'} 8 {'issue:AB 42'} default {$uri} }
        if ($expected) { Send-LinkKey $(if ($i%2) {39} else {9}) }
        Send-LinkKey $(if ($i -eq 5) {27} else {13})
        if (!$i) {
            [LinkProbe]::Post($view,$child.Id,258,33,1)
            if ((Wait-LinkView 'prompt-input-isolated') -ne $view) { throw 'window replaced' }
        }
        if ($expected) {
            $line=$child.StandardError.ReadLineAsync()
            if (!$line.Wait(5000) -or $line.Result -cne 'termole: pipe process exited (23)') {
                throw "case $i missing sink exit diagnostic"
            }
        }
        $actual=[IO.File]::ReadAllText($file)
        if ($actual -cne $expected) { throw "case $i expected '$expected' got '$actual'" }
        "case $i ok '$actual'"
        [IO.File]::WriteAllText($file,'')
    }
    [LinkProbe]::Post([LinkProbe]::GetParent($view),$child.Id,16,0,0)
    if (!$child.WaitForExit(5000) -or $child.ExitCode -ne 0) { throw "held source exit $($child.ExitCode)" }
} finally {
    if ($child) {
        if (!$child.HasExited) { $child.Kill($true); $child.WaitForExit() }
        $child.StandardError.ReadToEnd()
        $child.Dispose()
    }
    [IO.Directory]::Delete($lab,$true)
}
