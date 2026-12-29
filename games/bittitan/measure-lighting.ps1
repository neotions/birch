# Windows GPU engine running time, averaged over a fixed offscreen batch.
# No desktop swapchain, user preferences, network session or CPU frame timer.
param([switch]$Profiles, [switch]$Maximum)
$ErrorActionPreference = 'Stop'
$root = Resolve-Path (Join-Path $PSScriptRoot '../..')
$start = [System.Diagnostics.ProcessStartInfo]::new()
$start.WorkingDirectory = $root.Path
$start.FileName = Join-Path $root 'build/windows-release/Release/bittitan.exe'
$start.Arguments = '--lighting-views build/windows-release/ultra-evidence/views'
$start.UseShellExecute = $false
$start.CreateNoWindow = $true
$start.RedirectStandardInput = $true
$start.RedirectStandardOutput = $true
$start.EnvironmentVariables['BITTITAN_LIGHTING_BATCH'] = '1'
if ($Maximum) {
    $Profiles = $true
    $start.Arguments = '--lighting-views build/windows-release/ultra-evidence/maximum'
    $start.EnvironmentVariables['BITTITAN_LIGHTING_PROFILES'] = 'maximum'
} elseif ($Profiles) {
    $start.Arguments = '--lighting-views build/windows-release/ultra-evidence/profiles'
    $start.EnvironmentVariables['BITTITAN_LIGHTING_PROFILES'] = '1'
} else {
    $start.EnvironmentVariables.Remove('BITTITAN_LIGHTING_PROFILES')
}
$game = [System.Diagnostics.Process]::Start($start)
try {
    while ($null -ne ($line = $game.StandardOutput.ReadLine())) {
        if ($line -notmatch '^(BEGIN|END) (.+)$') {
            Write-Output $line
            continue
        }
        $phase = $Matches[1]
        $view = $Matches[2]
        # Require a single 3D engine for this PID. Summing overlapping queues
        # or measuring the entire adapter would give misleading frame costs.
        $path = "\GPU Engine(pid_$($game.Id)_*engtype_3D)\Utilization Percentage"
        $samples = @((Get-Counter -Counter $path).CounterSamples)
        if ($samples.Count -ne 1 -or $samples[0].CounterType -ne 'Timer100Ns') {
            throw "Expected one 100 ns GPU timer for process $($game.Id)"
        }
        $ticks = $samples[0].RawValue
        if ($phase -eq 'BEGIN') {
            $before = $ticks
        } else {
            if ($ticks -le $before) { throw "GPU timer did not advance" }
            '{0} GPU 3D engine {1:F3} ms/frame (240 frames + one readback)' -f $view, (($ticks - $before) / 2400000.0)
            if ($Profiles) {
                # Read only while the renderer is blocked between batches. This
                # includes retained allocations and is not a peak measurement.
                $memoryPath = "\GPU Process Memory(pid_$($game.Id)_*)\Dedicated Usage"
                try {
                    $memory = @((Get-Counter -Counter $memoryPath -ErrorAction Stop).CounterSamples)
                    if ($memory.Count -eq 1 -and $memory[0].Status -le 1) {
                        '{0} process dedicated memory {1:F1} MiB' -f $view, ($memory[0].RawValue / 1MB)
                    } else {
                        "$view process dedicated memory unavailable"
                    }
                } catch {
                    "$view process dedicated memory unavailable"
                }
            }
        }
        $game.StandardInput.WriteLine()
    }
    $game.WaitForExit()
    if ($game.ExitCode -ne 0) { throw "Lighting capture failed ($($game.ExitCode))" }
} finally {
    $game.StandardInput.Close()
    $game.Dispose()
}
