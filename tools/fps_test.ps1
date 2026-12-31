# Frame rate runs that can be trusted on a shared PC: takes turns with other sessions (mutex) and logs who else
# uses the graphics card.   fps_test.ps1 -Level 1 -Hz 120 -Eye 2448
param([int]$Level = 1, [int]$Hz = 120, [int]$Eye = 2448, [string]$At = '1,9', [string]$More = '')
$turn = New-Object System.Threading.Mutex $false, 'Local\vr-gpu-timing'
try { $mine = $turn.WaitOne(300000) } catch [System.Threading.AbandonedMutexException] { $mine = $true }
if (-not $mine) { 'FAILED: another session kept the graphics card for 5 minutes'; exit 1 }
$root = Split-Path $PSScriptRoot
$watch = Start-Job {
    while ($true) {
        $gpu = (nvidia-smi --query-gpu=utilization.gpu,clocks.gr --format=csv,noheader) -join ''
        $use = @{}
        foreach ($s in (Get-Counter '\GPU Engine(*engtype_3D)\Utilization Percentage' -ErrorAction SilentlyContinue).CounterSamples) {
            if ($s.CookedValue -gt 0.5 -and $s.InstanceName -match 'pid_(\d+)') {
                $n = (Get-Process -Id $Matches[1] -ErrorAction SilentlyContinue).Name
                if ($n) { $use[$n] += $s.CookedValue }
            }
        }
        "$gpu | cpu $((Get-CimInstance Win32_Processor).LoadPercentage)% | " + (($use.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 4 | ForEach-Object { '{0} {1:n0}%' -f $_.Name, $_.Value }) -join ', ')
        Start-Sleep 3
    }
}
try {
    $r = & (Join-Path $PSScriptRoot 'run_test.ps1') -Level $Level -Play -At $At -Script '0.02:none' -MaxSeconds 85 -Settings "eye_size=$Eye sim_hz=$Hz objects=1 $More"
    "== level $Level, eye $Eye, $Hz Hz"
    $r | Select-String 'FAILED'
    Get-Content (Join-Path $root 'out\proxy.log') | Select-String 'fps' | Select-Object -Last 8 | ForEach-Object Line
    if ($At -match ',') { python (Join-Path $PSScriptRoot 'speed.py') }
    Receive-Job $watch | Select-Object -Last 5
} finally {
    Stop-Job $watch; Remove-Job $watch -Force
    $turn.ReleaseMutex()
}
