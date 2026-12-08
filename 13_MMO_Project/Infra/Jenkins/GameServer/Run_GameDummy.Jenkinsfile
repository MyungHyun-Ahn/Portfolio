def notifySlack(String status, String color) {
    slackSend channel: '#jenkins-build-alert', color: color, failOnError: false,
        message: "*${status}*\nJob: ${env.JOB_NAME}\nBuild: #${env.BUILD_NUMBER}\nURL: ${env.BUILD_URL}"
}

def configured = params.containsKey('IP') && params.containsKey('DISCONNECT_MODE')
properties([disableConcurrentBuilds(), parameters([
    string(name: 'IP', defaultValue: '100.100.119.76', description: '서버 잡과 같은 리슨 IPv4(game-server의 Tailscale IPv4).', trim: true),
    string(name: 'PORT', defaultValue: '26011', description: '서버 잡과 같은 포트 (1~65535).', trim: true),
    string(name: 'CLIENT_COUNT', defaultValue: '10', description: '더미 봇 수 (1~99999).', trim: true),
    string(name: 'ACCOUNT_BASE', defaultValue: '1', description: '첫 봇 번호. 로그인 ID는 BOT_ + 5자리 번호 (1~99999, 마지막 번호도 99999 이하).', trim: true),
    string(name: 'RUN_DURATION_MS', defaultValue: '60000', description: '더미 프로세스 시작부터 새 접속을 멈추고 정리할 때까지의 시간 (ms). Jenkins 별도 상한 없음; DummyClient 범위: 1~4294967295.', trim: true),
    string(name: 'WORKER_COUNT', defaultValue: '1', description: '네트워크 IOCP 워커 수 (1~16).', trim: true),
    string(name: 'APP_WORKER_COUNT', defaultValue: '1', description: '앱 워커 수 (1~16).', trim: true),
    string(name: 'CONNECT_ATTEMPTS_PER_INTERVAL', defaultValue: '50', description: '100 ms마다 시도할 접속 수. 1000명 이상은 5 정도로 천천히 넣는다.', trim: true),
    string(name: 'OBSERVER_DRIFT_CHECK', defaultValue: '1', description: '관찰자 화면 오차 검사 (1=켜짐, 0=꺼짐). 밀집 부하 시험에서는 0.', trim: true),
    string(name: 'AREA_RADIUS_CM', defaultValue: '0', description: '0보다 크면 입장 위치 중심 반경(cm) 안에서만 이동해 봇을 한곳에 모은다. 밀집 시험용.', trim: true),
    string(name: 'DISCONNECT_COUNT_PER_INTERVAL', defaultValue: '0', description: '1초마다 끊고 재접속시킬 봇 수 (0이면 재접속 없음).', trim: true),
    choice(name: 'DISCONNECT_MODE', choices: ['Graceful', 'Abrupt', 'Mixed'], description: '재접속 시 끊는 방식.')
])])
if (!configured) {
    echo 'Parameters registered. No executable was started.'
    return
}
try {
    def durationText = params.RUN_DURATION_MS
    if (!(durationText ==~ /[0-9]+/) || !durationText.isLong()) {
        error('RUN_DURATION_MS must be an integer between 1 and 4294967295.')
    }
    long durationMs = durationText.toLong()
    if (durationMs < 1L || durationMs > 4294967295L) {
        error('RUN_DURATION_MS must be an integer between 1 and 4294967295.')
    }
    int timeoutSeconds = (int)((durationMs + 999L).intdiv(1000L) + 300L)
    node('windows-build-server-01') {
        timeout(time: timeoutSeconds, unit: 'SECONDS') {
            try {
                stage('Run Release DummyClient') {
                    powershell '''
$ErrorActionPreference = 'Stop'
function Read-Number($name, [long]$min, [long]$max) {
    $raw = [Environment]::GetEnvironmentVariable($name)
    $value = 0L
    if ($raw -cnotmatch '^[0-9]+$' -or -not [long]::TryParse($raw, [ref]$value) -or $value -lt $min -or $value -gt $max) {
        throw "$name must be an integer between $min and $max."
    }
    return $value
}
function Read-SpecificIPv4($name) {
    $raw = [Environment]::GetEnvironmentVariable($name)
    $ip = $null
    if (-not [Net.IPAddress]::TryParse($raw, [ref]$ip) -or $ip.AddressFamily -ne 'InterNetwork' -or
        $ip.ToString() -cne $raw -or $ip.Equals([Net.IPAddress]::Any)) {
        throw "$name must be a specific IPv4 address."
    }
    return $raw
}
function Set-ConfigValue([string]$text, [string]$name, [string]$value) {
    $pattern = '(?m)^([ \t]*-[ \t]*' + $name + '[ \t]*=[ \t]*)[^;\\r\\n]+(?=;)'
    if ([regex]::Matches($text, $pattern).Count -ne 1) { throw "Expected exactly one $name config entry." }
    return [regex]::Replace($text, $pattern, ('${1}' + $value))
}
$values = [ordered]@{
    IP = (Read-SpecificIPv4 IP)
    PORT = (Read-Number PORT 1 65535)
    CLIENT_COUNT = (Read-Number CLIENT_COUNT 1 99999)
}
$values.ACCOUNT_BASE = Read-Number ACCOUNT_BASE 1 (99999 - ($values.CLIENT_COUNT - 1))
$values.RUN_DURATION_MS = Read-Number RUN_DURATION_MS 1 ([uint32]::MaxValue)
$values.WORKER_COUNT = Read-Number WORKER_COUNT 1 16
$values.APP_WORKER_COUNT = Read-Number APP_WORKER_COUNT 1 16
$values.CONNECT_ATTEMPTS_PER_INTERVAL = Read-Number CONNECT_ATTEMPTS_PER_INTERVAL 1 ([uint32]::MaxValue)
$values.OBSERVER_DRIFT_CHECK = Read-Number OBSERVER_DRIFT_CHECK 0 1
$values.AREA_RADIUS_CM = Read-Number AREA_RADIUS_CM 0 ([uint32]::MaxValue)
$values.DISCONNECT_COUNT_PER_INTERVAL = Read-Number DISCONNECT_COUNT_PER_INTERVAL 0 ([uint32]::MaxValue)
if ($env:DISCONNECT_MODE -cnotin @('Graceful', 'Abrupt', 'Mixed')) { throw 'DISCONNECT_MODE must be Graceful, Abrupt or Mixed.' }
$values.DISCONNECT_MODE = $env:DISCONNECT_MODE
$serverIp = $values.IP
$port = $values.PORT
# 서버는 다른 노드(game-server)에서 돈다. 접속을 한 번 시도해 리슨 중인지 확인한다. 서버에는 곧바로 끊긴 접속 하나로 남는다.
$probe = New-Object System.Net.Sockets.TcpClient
try {
    $connected = $false
    try { $connected = $probe.ConnectAsync($serverIp, [int]$port).Wait(3000) -and $probe.Connected } catch { $connected = $false }
    if (-not $connected) { throw "GameServer is not reachable at ${serverIp}:$port. Run Run_GameServer with the same IP and port first." }
} finally {
    $probe.Dispose()
}
$source = 'C:/MyServer/Portfolio/13_MMO_Project/Build/Client/Release/DummyClient'
$run = Join-Path $env:WORKSPACE ('dummy-' + $env:BUILD_NUMBER)
New-Item -Path $run -ItemType Directory | Out-Null
Copy-Item -LiteralPath (Join-Path $source 'DummyClient.exe'), (Join-Path $source 'DummyClientConfig.conf') -Destination $run
Copy-Item -LiteralPath (Join-Path $source 'Data') -Destination $run -Recurse
$configPath = Join-Path $run 'DummyClientConfig.conf'
$config = [IO.File]::ReadAllText($configPath, [Text.Encoding]::Unicode)
foreach ($name in $values.Keys) { $config = Set-ConfigValue $config $name $values[$name] }
[IO.File]::WriteAllText($configPath, $config, [Text.Encoding]::Unicode)
Push-Location -LiteralPath $run
try {
    & (Join-Path $run 'DummyClient.exe')
    $code = $LASTEXITCODE
} finally {
    Pop-Location
}
exit $code
'''
                }
            } finally {
                archiveArtifacts artifacts: "dummy-${env.BUILD_NUMBER}/DummyReports/**/RunSummary.json", allowEmptyArchive: true
            }
        }
    }
} catch (org.jenkinsci.plugins.workflow.steps.FlowInterruptedException interrupted) {
    throw interrupted
} catch (Exception failure) {
    notifySlack('DUMMY RUN FAILED', 'danger')
    throw failure
}
notifySlack('DUMMY RUN SUCCESS', 'good')
