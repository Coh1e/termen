#requires -Version 7.2
# Run through termole_check with test builds and a trusted TOML file.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Old,
    [Parameter(Mandatory)][string]$Zig,
    [Parameter(Mandatory)][string]$Current,
    [Parameter(Mandatory)][string]$Config,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [string]$OldFont='Cascadia Mono',
    [int]$OldSize=21,
    [int]$OldColumns=81,
    [int]$OldRows=25
)
$ErrorActionPreference='Stop'
& "$PSScriptRoot/../tests/require_schedule.ps1"
Add-Type -AssemblyName System.Drawing
if (!('Local.ChartWin' -as [type])) {
    Add-Type -Name ChartWin -Namespace Local -MemberDefinition '
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowExW(IntPtr parent,IntPtr after,string cls,string title);
    [DllImport("user32.dll")] public static extern int GetWindowThreadProcessId(IntPtr h,out int id);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern bool EnumWindows(Visitor visit,IntPtr data);
    delegate bool Visitor(IntPtr h,IntPtr data);
    public static IntPtr ChartWindow(int pid) {
        // MainWindowHandle can select a visible input indicator on a private desktop.
        IntPtr best=IntPtr.Zero;
        long area=0;
        EnumWindows((h,data)=>{
            int owner;
            GetWindowThreadProcessId(h,out owner);
            if(owner!=pid || !IsWindowVisible(h)) return true;
            int[] r=new int[4];
            if(GetClientRect(h,r) && r[2]>=320 && r[3]>=240 && (long)r[2]*r[3]>area) {
                area=(long)r[2]*r[3];
                best=h;
            }
            return true;
        },IntPtr.Zero);
        return best;
    }
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,int f);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,[Out] int[] r);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr a);'
}

function Save-ChartFrame($Handle, $Path, $Flags) {
    $rect=[int[]]::new(4)
    if (![Local.ChartWin]::GetClientRect($Handle,$rect)) { throw 'No client area' }
    $bitmap=[Drawing.Bitmap]::new($rect[2],$rect[3])
    try {
        $graphics=[Drawing.Graphics]::FromImage($bitmap)
        try {
            $dc=$graphics.GetHdc()
            try {
                if (![Local.ChartWin]::PrintWindow($Handle,$dc,$Flags)) { throw 'PrintWindow failed' }
            } finally { $graphics.ReleaseHdc($dc) }
        } finally { $graphics.Dispose() }
        $bitmap.Save($Path,[Drawing.Imaging.ImageFormat]::Png)
        return $bitmap
    } catch { $bitmap.Dispose(); throw }
}

$dir=[IO.Directory]::CreateDirectory($OutputDirectory).FullName
$cfg=(Resolve-Path -LiteralPath $Config).Path
$variants=[ordered]@{old=$Old; zig=$Zig; current=$Current}
$report=foreach ($v in $variants.Keys) {
    $base=Join-Path $dir "chart-$v"
    $info=[Diagnostics.ProcessStartInfo]::new((Resolve-Path -LiteralPath $variants[$v]).Path)
    $info.UseShellExecute=$false
    $info.CreateNoWindow=$true
    $opts=if ($v -eq 'old') {
        '--gui','--no-config','--columns',$OldColumns,'--rows',$OldRows,'--font',$OldFont,'--font-size',$OldSize,'--theme','dark'
    } else { '-c',$cfg,'-W','80x24' }
    foreach ($arg in ($opts+@('-e',"$PSHOME\pwsh.exe",'-NoLogo','-NoProfile','-File',"$PSScriptRoot\chart-input.ps1",$base))) {
        $info.ArgumentList.Add([string]$arg)
    }
    $start=[DateTime]::UtcNow
    $p=[Diagnostics.Process]::Start($info)
    try {
        do {
            Start-Sleep -Milliseconds 100
            $p.Refresh()
            if ($p.HasExited) { throw "$v exited before capture" }
            if (([DateTime]::UtcNow-$start).TotalSeconds -gt 12) { throw "$v startup timeout" }
        } until ([Local.ChartWin]::ChartWindow($p.Id) -and [IO.File]::GetLastWriteTimeUtc("$base.grid") -ge $start)
        Start-Sleep -Milliseconds 900
        $h=[Local.ChartWin]::ChartWindow($p.Id)
        if (!$h -or $p.HasExited) { throw "$v lost its chart window" }
        $prev=[Local.ChartWin]::SetThreadDpiAwarenessContext(-4)
        try {
            # The DXGI parent can return an empty image even on success.
            # Ask the current terminal view to replay its client pixels.
            $target=$h
            $flags=3
            if ($v -eq 'current') {
                $target=[Local.ChartWin]::FindWindowExW($h,0,'TermoleViewWindow',$null)
                $owner=0
                [void][Local.ChartWin]::GetWindowThreadProcessId($target,[ref]$owner)
                if (!$target -or $owner -ne $p.Id) { throw 'No terminal view for this process' }
                $flags=1
            }
            $b=Save-ChartFrame $target "$base.png" $flags
        }
        finally { [void][Local.ChartWin]::SetThreadDpiAwarenessContext($prev) }
        try {
            $palette=if ($v -ne 'old') {
                # 80 columns, 24 rows and 8 DIP padding in the reference TOML.
                $pad=[math]::Round(8*[Local.ChartWin]::GetDpiForWindow($h)/96)
                $cw=($b.Width-2*$pad)/80
                $ch=($b.Height-2*$pad)/24
                foreach ($i in 0..15) {
                    '{0:x6}' -f ($b.GetPixel($pad+(4*$i+2)*$cw,$pad+$ch/2).ToArgb() -band 0xffffff)
                }
            }
            [pscustomobject]@{
                Version=$v
                Grid=(Get-Content "$base.grid" -Raw).Trim()
                Dpi=[Local.ChartWin]::GetDpiForWindow($h)
                Size="$($b.Width)x$($b.Height)"
                Input=(Get-FileHash "$base.ansi").Hash
                Binary=(Get-FileHash $info.FileName).Hash
                Config=if ($v -ne 'old') { (Get-FileHash $cfg).Hash }
                Palette=$palette -join ' '
            }
        } finally { $b.Dispose() }
        if (!$p.WaitForExit(9000) -or $p.ExitCode -ne 0) { throw "$v did not exit cleanly" }
    } finally { $p.Dispose() }
}
$report | ConvertTo-Json | Set-Content "$dir\report.json"
$report | Format-Table Version,Grid,Dpi,Size
if (($report.Grid -ne '80 x 24') -or ($report.Input | Sort-Object -Unique).Count -ne 1 -or
    ($report.Dpi | Sort-Object -Unique).Count -ne 1) { throw 'Grid, DPI or chart input differs' }
if ($report[1].Size -ne $report[2].Size -or $report[1].Palette -ne $report[2].Palette -or
    ($report[1].Palette.Split(' ') | Sort-Object -Unique).Count -lt 2) { throw 'Size or palette mismatch, inspect captures' }
