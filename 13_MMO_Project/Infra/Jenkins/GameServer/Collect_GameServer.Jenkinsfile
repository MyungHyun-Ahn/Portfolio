def notifySlack(String status, String color) {
    slackSend channel: '#jenkins-build-alert', color: color, failOnError: false,
        message: "*${status}*\nJob: ${env.JOB_NAME}\nBuild: #${env.BUILD_NUMBER}\nURL: ${env.BUILD_URL}"
}

// 부하 시험이 끝난 뒤 게임 서버 실행 폴더(Run_GameServer의 server-<번호>)에서 결과 원본을 모아 아티팩트로 남긴다.
// TestManager(Docs/Plan/Common/003 6절)가 Run_GameServer 다음에 부르고, 아티팩트를 받아 run.json을 만든다.
//   collect/profile/Profile_*.csv  CProfiler 측정 자리 전체(분 단위 파일)
//   collect/log_summary.json       서버 로그의 Error·Warning 수와 event=별 수
//   collect/version.txt            실행한 배포본의 커밋 해시
def configured = params.containsKey('SERVER_BUILD')
properties([disableConcurrentBuilds(), parameters([
    string(name: 'SERVER_BUILD', defaultValue: '', description: '결과를 모을 Run_GameServer 빌드 번호 (server-<번호> 실행 폴더).', trim: true)
])])
if (!configured) {
    echo 'Parameters registered. Nothing was collected.'
    return
}
try {
    if (!(params.SERVER_BUILD ==~ /[0-9]{1,7}/)) {
        error('SERVER_BUILD must be a Run_GameServer build number.')
    }
    timeout(time: 10, unit: 'MINUTES') {
        node('windows-game-server-01') {
            stage('Collect GameServer Results') {
                powershell '''
$ErrorActionPreference = 'Stop'
$run = Join-Path (Join-Path (Split-Path -Parent $env:WORKSPACE) 'Run_GameServer') ('server-' + $env:SERVER_BUILD)
if (-not (Test-Path -LiteralPath $run)) { throw "No run folder: $run" }
$out = Join-Path $env:WORKSPACE 'collect'
if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Recurse -Force }
New-Item -Path (Join-Path $out 'profile') -ItemType Directory | Out-Null
Copy-Item -LiteralPath (Join-Path $run 'version.txt') -Destination $out

$logDir = Join-Path $run 'LogFile'
$profiles = @(Get-ChildItem -LiteralPath $logDir -Recurse -File -Filter 'Profile_*.csv' -ErrorAction SilentlyContinue | Sort-Object Name)
foreach ($file in $profiles) { Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $out 'profile') }

# 로그 한 줄: [시각][Error][GameServer][스레드][-][함수] ... event=<이름> ...
$logs = @(Get-ChildItem -LiteralPath $logDir -Recurse -File -Filter '*.log' -ErrorAction SilentlyContinue)
$errors = @($logs | Select-String -SimpleMatch '][Error][')
$warnings = @($logs | Select-String -SimpleMatch '][Warning][')
$events = [ordered]@{}
foreach ($line in ($errors + $warnings)) {
    if ($line.Line -match 'event=([a-z_]+)') {
        $name = $Matches[1]
        if ($events.Contains($name)) { $events[$name] += 1 } else { $events[$name] = 1 }
    }
}
$summary = [ordered]@{ serverBuild = [int]$env:SERVER_BUILD; error = $errors.Count; warning = $warnings.Count; events = $events }
[IO.File]::WriteAllText((Join-Path $out 'log_summary.json'), ($summary | ConvertTo-Json -Depth 3), (New-Object Text.UTF8Encoding $false))
Write-Output ('Collected server-' + $env:SERVER_BUILD + ': profile files=' + $profiles.Count)
Write-Output ('Log error=' + $errors.Count + ' warning=' + $warnings.Count)
'''
                archiveArtifacts artifacts: 'collect/**', fingerprint: false
            }
        }
    }
} catch (org.jenkinsci.plugins.workflow.steps.FlowInterruptedException interrupted) {
    throw interrupted
} catch (Exception failure) {
    notifySlack('SERVER COLLECT FAILED', 'danger')
    throw failure
}
