properties([disableConcurrentBuilds()])
// Run_GameDummy가 더미를 띄우는 두 노드에서 모두 정리한다.
timeout(time: 6, unit: 'MINUTES') {
    for (dummyNode in ['windows-build-server-01', 'windows-dummy-server-01']) {
        node(dummyNode) {
            stage("Clean up leftover Jenkins DummyClient on ${dummyNode}") {
                powershell '''
$ErrorActionPreference = 'Stop'
$root = Join-Path (Split-Path -Parent $env:WORKSPACE) 'Run_GameDummy'
$targets = @(Get-Process -Name DummyClient -ErrorAction SilentlyContinue | Where-Object {
    if ($_.Path) {
        $folder = Split-Path -Parent $_.Path
        (Split-Path -Parent $folder) -eq $root -and (Split-Path -Leaf $folder) -match '^dummy-[0-9]+(-.+)?$'
    }
})
if ($targets.Count -eq 0) { Write-Output 'No DummyClient in the Jenkins run folders.'; return }
foreach ($process in $targets) {
    try {
        if ($process.HasExited) { continue }
        $process.Kill()
        if (-not $process.WaitForExit(5000)) { throw ('DummyClient did not stop: ' + $process.Id) }
        Write-Output ('Stopped DummyClient PID ' + $process.Id)
    } finally {
        $process.Dispose()
    }
}
'''
            }
        }
    }
}
