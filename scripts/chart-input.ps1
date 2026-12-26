param($label)
[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
$e=[char]27
$cols=[Console]::WindowWidth
$rows=[Console]::WindowHeight
$s="$e[?25l$e[2J$e[H"
foreach($n in 0..15){$s+="$e[48;5;$($n)m    "}
$s+="$e[0m$e[2;1HCascadia Mono 0123456789 AgMWil $e[1mBold 0123456789$e[0m"
$s+="$e[3;1H|$([char]0x4e2d)$([char]0x6587)|$([char]0x7b49)$([char]0x5bbd)|$([char]0x56fe)$([char]0x6807)|"
$s+="$e[4;1H|$([char]::ConvertFromUtf32(0x1f600))|$([char]::ConvertFromUtf32(0x1f680))|$([char]0x2764)$([char]0xfe0f)|"
$s+="$e[5;1H|$([char]0xe0b0)|$([char]0xf120)|$([char]0x2713)|$([char]0x2605)|"
$s+="$e[6;1H$e[38;2;229;192;123mOS      $e[0mWindows 11   $e[32m46%$e[0m"
$s+="$e[$rows;$($cols)H$e[48;2;1;221;33m $e[0m"
[Console]::Write($s)
[IO.File]::WriteAllText("$label.ansi",$s,[Text.UTF8Encoding]::new($false))
"$cols x $rows" | Set-Content "$label.grid"
Start-Sleep -Seconds 4
