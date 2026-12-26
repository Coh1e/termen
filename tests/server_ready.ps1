param([Parameter(Mandatory)][string]$Exe)
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path $Exe).Path
$root = [IO.Directory]::CreateTempSubdirectory('termole-ready-').FullName
$path = Join-Path $root '托管 ready.pid'

function Start-TermoleProbe([string[]]$Arguments) {
    $si = [Diagnostics.ProcessStartInfo]::new($Exe)
    $si.UseShellExecute = $false
    $si.CreateNoWindow = $true
    $si.WorkingDirectory = $root
    $si.RedirectStandardOutput = $true
    $si.RedirectStandardError = $true
    foreach ($arg in $Arguments) { $si.ArgumentList.Add($arg) }
    [Diagnostics.Process]::Start($si)
}
function Stop-TermoleProbe($Process) {
    if (!$Process.HasExited) { $Process.Kill(); $Process.WaitForExit() }
    $Process.Dispose()
}
function Assert-TermoleResult([string[]]$Arguments, [int]$Code, [string]$Output) {
    $p = Start-TermoleProbe $Arguments
    try {
        if (!$p.WaitForExit(3000) -or $p.ExitCode -ne $Code -or
            $p.StandardOutput.ReadToEnd().Trim() -cne $Output) {
            throw "Unexpected result for $Arguments"
        }
    } finally { Stop-TermoleProbe $p }
}
try {
    foreach ($mode in 0,1,2) {
        $params = switch ($mode) {
            0 { '-p','托管 ready.pid','-s' }
            1 { '--server','-S','--print-pid=1' }
            2 { '--server','--print-pid','2' }
        }
        $server = Start-TermoleProbe $params
        $owner = $server.Id
        try {
            if ($mode -eq 0) {
                $line = ''
                for ($i=0; $i -lt 200 -and !$line; $i++) {
                    if ($server.HasExited) { throw $server.StandardError.ReadToEnd() }
                    try {
                        $file = [IO.File]::Open($path,'Open','Read','ReadWrite, Delete')
                        try { $line = [IO.StreamReader]::new($file).ReadToEnd() }
                        finally { $file.Dispose() }
                    } catch [IO.FileNotFoundException] { Start-Sleep -Milliseconds 10 }
                }
                Assert-TermoleResult @('--server','--print-pid',$path) 1 ''
            } else {
                $stream = if ($mode -eq 1) { $server.StandardOutput } else { $server.StandardError }
                $read = $stream.ReadToEndAsync()
                if (!$read.Wait(3000)) { throw 'PID stream did not close' }
                $line = $read.Result
            }
            if ($line -cne "$owner`n" -or $server.HasExited) { throw "Invalid PID record [$line]" }
            1..3 | ForEach-Object { Assert-TermoleResult @('cli','list','--server',"$owner") 0 '[]' }
        } finally { Stop-TermoleProbe $server }
        if (Test-Path -LiteralPath $path) { throw 'PID file survived exit' }
        Assert-TermoleResult @('cli','list','--server',"$owner") 1 ''
    }
    Assert-TermoleResult @('-p','1') 2 ''
    Assert-TermoleResult @('--server','--print-pid=') 2 ''
    Assert-TermoleResult @('-s','-s') 2 ''
    Assert-TermoleResult @('-s','-p','3') 1 ''
} finally {
    [IO.Directory]::Delete($root,$true)
}
