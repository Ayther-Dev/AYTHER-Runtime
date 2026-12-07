param(
    [Parameter(Mandatory)][string]$Checker,
    [Parameter(Mandatory)][string]$Runtime,
    [Parameter(Mandatory)][string]$Rom,
    [Parameter(Mandatory)][string]$Reference,
    [Parameter(Mandatory)][string]$Manifest,
    [Parameter(Mandatory)][string]$Pack,
    [Parameter(Mandatory)][string]$Trust,
    [Parameter(Mandatory)][string]$Take,
    [Parameter(Mandatory)][string]$OutputRoot
)
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class MinosWin32Window {
    public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int GetWindowText(IntPtr hWnd, StringBuilder lpString, int nMaxCount);

    [DllImport("user32.dll")]
    public static extern bool PostMessage(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);

    public static IntPtr FindWindowByProcessAndTitle(uint processId, string expectedTitle) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((hWnd, lParam) => {
            uint pid = 0;
            GetWindowThreadProcessId(hWnd, out pid);
            if (pid != processId) {
                return true;
            }
            StringBuilder sb = new StringBuilder(256);
            GetWindowText(hWnd, sb, sb.Capacity);
            if (sb.ToString() == expectedTitle) {
                found = hWnd;
                return false;
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }
}
'@
$expectedRuntime = [System.IO.Path]::GetFullPath($Runtime)
$launch = [System.Diagnostics.ProcessStartInfo]::new($Checker)
$launch.UseShellExecute = $false
$launch.CreateNoWindow = $true
$launch.RedirectStandardOutput = $true
$launch.RedirectStandardError = $true
foreach ($argument in @('check', '--runtime', $Runtime, '--rom', $Rom, '--reference', $Reference,
        '--play-manifest', $Manifest, '--pack', $Pack, '--trust-registry', $Trust,
        '--take', $Take, '--output', $OutputRoot, '--request-id', 'visible-cancellation',
        '--presentation', 'visible')) {
    $launch.ArgumentList.Add($argument)
}
$checkerProcess = [System.Diagnostics.Process]::Start($launch)
$stdout = $checkerProcess.StandardOutput.ReadToEndAsync()
$stderr = $checkerProcess.StandardError.ReadToEndAsync()
try {
    $deadline = [DateTime]::UtcNow.AddSeconds(15)
    $closed = $false
    while (-not $checkerProcess.HasExited -and [DateTime]::UtcNow -lt $deadline) {
        $children = Get-CimInstance Win32_Process -Filter "ParentProcessId = $($checkerProcess.Id)"
        foreach ($child in $children) {
            if (-not $child.ExecutablePath -or
                [System.IO.Path]::GetFullPath($child.ExecutablePath) -ne $expectedRuntime) { continue }
            $targetHwnd = [MinosWin32Window]::FindWindowByProcessAndTitle([uint32]$child.ProcessId, 'AYTHER Runtime - Minos')
            if ($targetHwnd -ne [IntPtr]::Zero) {
                # Give the initialized window one second of actual replay before requesting close.
                Start-Sleep -Milliseconds 1000
                $closed = [MinosWin32Window]::PostMessage($targetHwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
                break
            }
        }
        if ($closed) { break }
        Start-Sleep -Milliseconds 20
    }
    if (-not $closed) { throw 'Owned replay window was not found for cancellation' }
    if (-not $checkerProcess.WaitForExit(15000)) { throw 'Cancelled replay did not terminate' }
    $report = $stdout.GetAwaiter().GetResult() + $stderr.GetAwaiter().GetResult()
    if ($checkerProcess.ExitCode -ne 2 -or $report -notmatch 'diagnostic=replay_cancelled') {
        throw "Cancelled replay returned an incorrect outcome: $report"
    }
    $terminals = @(Get-ChildItem -LiteralPath (Join-Path $OutputRoot 'runs') -Recurse -Filter replay-result.toml)
    if ($terminals.Count -ne 1) { throw 'Cancellation terminal was not preserved' }
    $terminal = Get-Content -LiteralPath $terminals[0].FullName -Raw
    if ($terminal -notmatch 'cancelled = true' -or
        $terminal -notmatch 'inputs_consumed = ([0-9]+)') { throw 'Cancellation metadata is missing' }
    $consumed = [int]$Matches[1]
    if ($consumed -le 0 -or $consumed -ge 600) { throw 'Cancellation did not stop within the take' }
    $ledger = Get-Content -LiteralPath (Join-Path $OutputRoot 'request-ledger.toml') -Raw
    if ($ledger -notmatch "playback_result = 'cancelled'") { throw 'Cancellation was classified as natural end' }
    Write-Output "visible_cancellation_test: passed; consumed=$consumed; $report"
} finally {
    if (-not $checkerProcess.HasExited) { $checkerProcess.Kill($true); $checkerProcess.WaitForExit() }
    $checkerProcess.Dispose()
}
