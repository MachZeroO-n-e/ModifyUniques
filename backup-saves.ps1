# Only makes a checked backup: the saves and this mod's files. Changes nothing else. Optional: a name for it.
param([string]$Name = 'manual')
$ErrorActionPreference = 'Stop'
if (Get-Process vodka-continued -EA SilentlyContinue) { throw 'The game is running: close it first. Nothing done.' }
$v = "$env:LOCALAPPDATA\vodka-continued"; $s = "$env:LOCALAPPDATA\vodka\data\7952987A\saves"
$dst = "$(Split-Path $PSScriptRoot)\ModifyUniques save backups\$(Get-Date -Format 'yyyy-MM-dd_HHmmss')_$Name"
if (Test-Path $dst) { throw 'backup folder exists' }
New-Item -ItemType Directory "$dst\plugin" -Force | Out-Null
Copy-Item $s "$dst\saves" -Recurse -Force
$mine = @(Get-ChildItem "$v\plugins\*" -File -Include 'ModifyUniques.*'); $mine | Copy-Item -Destination "$dst\plugin"
function Same($a, $b) { if ((Get-FileHash -LiteralPath $a).Hash -ne (Get-FileHash -LiteralPath $b).Hash) { throw "differs: $b" } }
$count = @{}
$from = @(Get-ChildItem $s -Recurse -File -Force)
foreach ($f in $from) { Same $f.FullName ("$dst\saves" + $f.FullName.Substring($s.Length)) }
if ($from.Count -ne @(Get-ChildItem "$dst\saves" -Recurse -File -Force).Count) { throw 'file count differs: saves' }
$count['saves'] = $from.Count
foreach ($f in $mine) { Same $f.FullName "$dst\plugin\$($f.Name)" }
$count['this mod'] = $mine.Count
if ($count['saves'] -lt 10) { throw "only $($count['saves']) save files" }
"backup: $dst"
$count.GetEnumerator() | Sort-Object Name | ForEach-Object { "  $($_.Name): $($_.Value) files, all match" }
