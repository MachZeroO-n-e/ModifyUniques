# Backs up the saves and the installed plugin, checks the copy, then puts the built plugin in VISE's plugins folder. Stops at the first problem.
$ErrorActionPreference = 'Stop'
if (Get-Process vodka-continued -EA SilentlyContinue) { throw 'The game is running: nothing done' }
$v = "$env:LOCALAPPDATA\vodka-continued"; $s = "$env:LOCALAPPDATA\vodka\data\7952987A\saves"; $new = "$PSScriptRoot\plugin\out\ModifyUniques.asi"
$dst = "$(Split-Path $PSScriptRoot)\ModifyUniques save backups\$(Get-Date -Format 'yyyy-MM-dd_HHmmss')_before-update"
if (Test-Path $dst) { throw 'backup folder exists' }
New-Item -ItemType Directory "$dst\plugin" -Force | Out-Null
Copy-Item $s "$dst\saves" -Recurse -Force
function Same($a, $b) { if ((Get-FileHash -LiteralPath $a).Hash -ne (Get-FileHash -LiteralPath $b).Hash) { throw "differs: $b" } }
$n = 0
foreach ($f in Get-ChildItem $s -Recurse -File -Force) { Same $f.FullName ("$dst\saves" + $f.FullName.Substring($s.Length)); $n++ }
if ($n -lt 10) { throw "only $n save files backed up" }
foreach ($f in Get-ChildItem "$v\plugins\*" -File -Include 'ModifyUniques.*') { Copy-Item $f.FullName "$dst\plugin"; Same $f.FullName "$dst\plugin\$($f.Name)"; $n++ }
"backup: $dst ($n files match)"
Copy-Item $new "$v\plugins\ModifyUniques.asi" -Force
Same $new "$v\plugins\ModifyUniques.asi"
'plugin installed'
