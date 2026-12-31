# Which weapon object belongs to which entry of the game's weapon list: starts a level with two
# weapons and prints the hash of the one in hand before and after switching.
param([string[]]$Pairs = @('1,2'))
$out = Join-Path (Split-Path $PSScriptRoot) 'out'
foreach ($pair in $Pairs) {
    $a, $b = $pair -split ','
    $r = & (Join-Path $PSScriptRoot 'run_test.ps1') -Level 1 -Play -Settings "weapon1=$a weapon2=$b objects=1" -At '0.4,3.6' `
        -Script '0.1:0.42 0.45 0 0; 2:0.42 0.45 0 81; 2.3:0.42 0.45 0 0' -MaxSeconds 60 | Select-String 'FAILED|did not|in use'
    if ($r) { "$pair $r"; continue }
    foreach ($n in 0, 1) {
        $lines = @(Get-Content "$out\objects_00$n.txt")
        $held = ($lines | Where-Object { $_ -match '^cPlayer ' } | Select-Object -First 1) -split ' '
        $gun = @($lines | Where-Object { $_ -match "^cWeapon 0*$($held[2 + 0x224 / 4]) " }) -split ' '
        "weapon $(($a, $b)[$n]): hash $($gun[4]) ammo $($held[2 + 0x28C / 4]) kind $($held[2 + 0x20C / 4])"
        Copy-Item "$out\frame_00$n.png" "$out\keep\w_$(($a, $b)[$n]).png"
        Copy-Item "$out\eye_00${n}_right.png" "$out\keep\e_$(($a, $b)[$n]).png"
    }
    $lines | Where-Object { $_ -match '^path' }
}
