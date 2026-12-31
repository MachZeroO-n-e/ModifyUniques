# Only makes a checked backup: saves, mod progress and this mod's files. Changes nothing else. Optional: a name for it.
param([string]$Name = 'manual')
$ErrorActionPreference = 'Stop'
if (Get-Process vodka-continued -EA SilentlyContinue) { throw 'The game is running: close it first. Nothing done.' }
$v = "$env:LOCALAPPDATA\vodka-continued"; $s = "$env:LOCALAPPDATA\vodka\data\7952987A\saves"
$dst = "$(Split-Path $PSScriptRoot)\ModifyUniques save backups\$(Get-Date -Format 'yyyy-MM-dd_HHmmss')_$Name"
if (Test-Path $dst) { throw 'backup folder exists' }
New-Item -ItemType Directory "$dst\mod-progress\ViceLiving", "$dst\plugin" -Force | Out-Null
Copy-Item $s "$dst\saves" -Recurse -Force
Copy-Item "$v\scripts\.data" "$dst\mod-progress\scripts.data" -Recurse -Force
Get-ChildItem "$v\plugins\ViceLiving" -File | Copy-Item -Destination "$dst\mod-progress\ViceLiving"
$mine = @(Get-ChildItem "$v\plugins\*" -File -Include 'ModifyUniques.*'); $mine | Copy-Item -Destination "$dst\plugin"
function Same($a, $b) { if ((Get-FileHash -LiteralPath $a).Hash -ne (Get-FileHash -LiteralPath $b).Hash) { throw "differs: $b" } }
$count = @{}
foreach ($p in @(@('saves', $s, "$dst\saves"), @('casino and script data', "$v\scripts\.data", "$dst\mod-progress\scripts.data"))) {
    $from = @(Get-ChildItem $p[1] -Recurse -File -Force)
    foreach ($f in $from) { Same $f.FullName ($p[2] + $f.FullName.Substring($p[1].Length)) }
    if ($from.Count -ne @(Get-ChildItem $p[2] -Recurse -File -Force).Count) { throw "file count differs: $($p[0])" }
    $count[$p[0]] = $from.Count
}
$vl = @(Get-ChildItem "$v\plugins\ViceLiving" -File); foreach ($f in $vl) { Same $f.FullName "$dst\mod-progress\ViceLiving\$($f.Name)" }
$count['Vice Living progress'] = $vl.Count
foreach ($f in $mine) { Same $f.FullName "$dst\plugin\$($f.Name)" }
$count['this mod'] = $mine.Count
if ($count['saves'] -lt 10) { throw "only $($count['saves']) save files" }
"backup: $dst"
$count.GetEnumerator() | Sort-Object Name | ForEach-Object { "  $($_.Name): $($_.Value) files, all match" }
