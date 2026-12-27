# Analyze one or more complete, rotating 80x24 T21 runs.
# Example: ./tests/compare_latency.ps1 -Directory (Get-Item build/history/rc34-anchor/out-*).FullName
param([Parameter(Mandatory)][string[]]$Directory)
$ErrorActionPreference = 'Stop'
$versions = 'old','zig','new'
$metrics = 'startup','key','bulk'
$seen = @{}
$binaries = @{}
$all = @{}
$failed = $false

function Get-P95([decimal[]]$Values) {
    [array]::Sort($Values)
    $Values[[int][Math]::Ceiling($Values.Count * 0.95) - 1]
}

function Compare-Latency($Name, $Samples) {
    foreach ($metric in $metrics) {
        $c, $zig, $current = foreach ($v in $versions) { Get-P95 $Samples["$v-$metric"] }
        $limit = [Math]::Min($c,$zig) * 1.2d
        if ($current -gt $limit) { $script:failed = $true }
        [pscustomobject]@{
            Run=$Name; Metric=$metric; N=$Samples["new-$metric"].Count
            OldC=$c; Zig=$zig; Current=$current; Limit=$limit; Pass=($current -le $limit)
        }
    }
}

foreach ($dir in $Directory) {
    $folder = Get-Item -LiteralPath $dir
    $root = $folder.FullName
    if ($folder.Name -notmatch '^out-(.+)$') { throw "Expected out-<run> in $root" }
    $run = $Matches[1]
    if ($seen.ContainsKey($run)) { throw "Duplicate run $root" }
    $seen[$run] = $true
    $stage = Join-Path $folder.Parent.FullName $run
    foreach ($file in 'old.exe','zig.exe','termole.exe','bench.exe','run.cmd') {
        $hash = (Get-FileHash -LiteralPath "$stage/$file" -Algorithm SHA256).Hash
        if ($binaries.ContainsKey($file) -and $binaries[$file] -ne $hash) {
            throw "Inconsistent $file in $stage"
        }
        $binaries[$file] = $hash
    }
    $result = "$root/bench.json"
    if (!(Test-Path -LiteralPath $result)) { $result = "$root/../bench.json" }
    if ((Get-Content -LiteralPath $result -Raw | ConvertFrom-Json).ExitCode -ne 0) {
        throw "Runner failed in $root"
    }
    $rounds = @(Get-Content -LiteralPath "$root/rounds.log")
    if ($rounds.Count -ne 63) { throw "Expected 63 rounds in $root" }
    $samples = @{}
    for ($i=0; $i -lt 63; $i++) {
        $round = [int][Math]::Floor($i/3)
        $v = $versions[($round+$i)%3]
        if ($rounds[$i] -cne "$v $round 0 80 24") { throw "Invalid round $i in $root" }
        $file = "$root/$v-$round.log"
        $log = Get-Content -LiteralPath $file -Raw
        $start = [regex]::Matches($log,'(?m)^startup_to_observed_frame_ms=(\d+\.\d+) ready=1\r?$')
        $keys = [regex]::Matches($log,'(?m)^frame_sample=(\d+) input_to_observed_frame_ms=(\d+\.\d+) observed=1\r?$')
        $bulk = [regex]::Matches($log,'(?m)^rows=10000 elapsed_ms=(\d+\.\d+) observed=1\r?$')
        if ($start.Count -ne 1 -or $keys.Count -ne 20 -or $bulk.Count -ne 2 -or
            $log -match 'observed=0|ready=0' -or $log -notmatch '(?m)^step=3 ') {
            throw "Incomplete observation in $file"
        }
        for ($k=0; $k -lt 20; $k++) {
            if ([int]$keys[$k].Groups[1].Value -ne $k) { throw "Invalid key sequence in $file" }
        }
        # Round zero is cold. Validate it but exclude it from warm distributions.
        if (!$round) { continue }
        $culture = [Globalization.CultureInfo]::InvariantCulture
        $samples["$v-startup"] += @([decimal]::Parse($start[0].Groups[1].Value,$culture))
        $samples["$v-key"] += @(foreach ($key in $keys) { [decimal]::Parse($key.Groups[2].Value,$culture) })
        $samples["$v-bulk"] += @(foreach ($batch in $bulk) { [decimal]::Parse($batch.Groups[1].Value,$culture) })
    }
    Compare-Latency $folder.Parent.Name $samples
    foreach ($key in $samples.Keys) { $all[$key] += $samples[$key] }
}
if ($seen.Count -gt 1) { Compare-Latency 'combined' $all }
if ($failed) { exit 1 }
exit 0
