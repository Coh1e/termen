#requires -Version 7.2
# Compare captures made with compare-chart.ps1. A previous Zig capture is
# usable only with the same binary, TOML, input bytes and physical geometry.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Directory,
    [string]$ReferenceDirectory=$Directory
)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$report=Get-Content -LiteralPath (Join-Path $Directory 'report.json') -Raw | ConvertFrom-Json
$baseline=Get-Content -LiteralPath (Join-Path $ReferenceDirectory 'report.json') -Raw | ConvertFrom-Json
$zig=$baseline | Where-Object Version -eq 'zig'
$current=$report | Where-Object Version -eq 'current'
if (!$zig -or !$current -or $zig.Binary -ne ($report | Where-Object Version -eq 'zig').Binary) {
    throw 'Missing capture or different Zig binary'
}
foreach ($key in 'Config','Grid','Input','Dpi','Size','Palette') {
    if (!$zig.$key -or $zig.$key -ne $current.$key) { throw "Mismatched $key" }
}
if ($zig.Grid -ne '80 x 24' -or ($zig.Palette.Split(' ') | Sort-Object -Unique).Count -lt 2) {
    throw 'Invalid grid or blank reference'
}
if ((Get-FileHash -LiteralPath (Join-Path $ReferenceDirectory 'chart-zig.ansi')).Hash -ne $zig.Input -or
    (Get-FileHash -LiteralPath (Join-Path $Directory 'chart-current.ansi')).Hash -ne $current.Input) {
    throw 'Chart input differs from its report'
}
$reference=[Drawing.Bitmap]::new((Resolve-Path -LiteralPath (Join-Path $ReferenceDirectory 'chart-zig.png')).Path)
try {
    $image=[Drawing.Bitmap]::new((Resolve-Path -LiteralPath (Join-Path $Directory 'chart-current.png')).Path)
    try {
        foreach ($frame in $reference,$image) {
            if ("$($frame.Width)x$($frame.Height)" -ne $zig.Size) { throw 'Incorrect capture dimensions' }
        }
        $pad=[int][math]::Round(8*$zig.Dpi/96)
        $w=($image.Width-2*$pad)/80
        $h=($image.Height-2*$pad)/24
        $palette=$zig.Palette.Split(' ')
        foreach ($frame in $reference,$image) {
            for ($i=0;$i -lt 16;$i++) {
                $sample=$frame.GetPixel($pad+(4*$i+2)*$w,$pad+$h/2).ToArgb() -band 0xffffff
                if (('{0:x6}' -f $sample) -ne $palette[$i]) { throw 'Captured palette differs from its report' }
            }
        }
        $bands='ANSI','Latin and bold','CJK','Emoji','Icons','Truecolor'
        for ($row=0;$row -lt $bands.Count;$row++) {
            $sum=0L
            $changed=0
            $max=0
            for ($y=$pad+$row*$h;$y -lt $pad+($row+1)*$h;$y++) {
                for ($x=$pad;$x -lt $pad+80*$w;$x++) {
                    $a=$reference.GetPixel($x,$y)
                    $b=$image.GetPixel($x,$y)
                    if ($a.ToArgb() -eq $b.ToArgb()) { continue }
                    $changed++
                    foreach ($channel in 'R','G','B') {
                        $delta=[math]::Abs([int]$a.$channel-$b.$channel)
                        $sum+=$delta
                        $max=[math]::Max($max,$delta)
                    }
                }
            }
            [pscustomobject]@{Band=$bands[$row]; Changed=$changed; AbsoluteError=$sum; MaxChannelError=$max}
        }
        foreach ($frame in $reference,$image) {
            if (($frame.GetPixel($image.Width-$pad-1,$image.Height-$pad-1).ToArgb() -band 0xffffff) -ne 0x01dd21) {
                throw 'The final cell is missing or clipped'
            }
        }
    } finally { $image.Dispose() }
} finally { $reference.Dispose() }
