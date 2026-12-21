def notifySlack(String status, String color) {
    slackSend channel: '#jenkins-build-alert', color: color, failOnError: false,
        message: "*${status}*\nJob: ${env.JOB_NAME}\nBuild: #${env.BUILD_NUMBER}\nURL: ${env.BUILD_URL}"
}

// 두 더미 노드에서 같은 명령으로 동시에 실행한다. CLIENT_COUNT는 전체 인원이고 반씩 나눈다(홀수면 첫 노드가 하나 더).
// 계정은 ACCOUNT_BASE부터 첫 노드, 이어서 둘째 노드 순으로 겹치지 않게 나눈다. 실행 파일은 Copy_GameDummy가 복사해 둔 폴더에서 가져온다.
def dummyNodes = ['windows-build-server-01', 'windows-dummy-server-01']
def configured = params.containsKey('IP') && params.containsKey('DISCONNECT_MODE') && params.containsKey('RELEASE') && params.containsKey('BEHAVIOR')
    && params.containsKey('TEST_MODE') && params.containsKey('MAX_QUEUED_PACKET_COUNT')
properties([disableConcurrentBuilds(), parameters([
    string(name: 'RELEASE', defaultValue: '', description: '실행할 더미 폴더 이름(C:/MMO/GameDummy/<YYMMDD-HHMMSS>-GameDummy). 비우면 가장 최근 것. Copy_GameDummy가 두 노드에 만든다.', trim: true),
    string(name: 'IP', defaultValue: '100.100.119.76', description: '서버 잡과 같은 리슨 IPv4(game-server의 Tailscale IPv4).', trim: true),
    string(name: 'PORT', defaultValue: '26011', description: '서버 잡과 같은 포트 (1~65535).', trim: true),
    string(name: 'CLIENT_COUNT', defaultValue: '10', description: '전체 더미 봇 수 (2~99999). 두 노드가 반씩 나눈다.', trim: true),
    string(name: 'ACCOUNT_BASE', defaultValue: '1', description: '첫 봇 번호. 첫 노드가 여기서부터, 둘째 노드가 이어서 받는다. 로그인 ID는 BOT_ + 5자리 번호 (마지막 번호도 99999 이하).', trim: true),
    string(name: 'RUN_DURATION_MS', defaultValue: '60000', description: '더미 프로세스 시작부터 새 접속을 멈추고 정리할 때까지의 시간 (ms). Jenkins 별도 상한 없음; DummyClient 범위: 1~4294967295.', trim: true),
    string(name: 'WORKER_COUNT', defaultValue: '1', description: '네트워크 IOCP 워커 수 (1~16).', trim: true),
    string(name: 'APP_WORKER_COUNT', defaultValue: '1', description: '앱 워커 수 (1~16).', trim: true),
    string(name: 'CONNECT_ATTEMPTS_PER_INTERVAL', defaultValue: '50', description: '노드마다 100 ms마다 시도할 접속 수(두 노드 합은 2배). 1000명 이상은 1~2 정도로 천천히 넣는다.', trim: true),
    string(name: 'OBSERVER_DRIFT_CHECK', defaultValue: '1', description: '관찰자 화면 오차 검사 (1=켜짐, 0=꺼짐). 밀집 부하 시험에서는 0.', trim: true),
    string(name: 'AREA_RADIUS_CM', defaultValue: '0', description: '0보다 크면 입장 위치 중심 반경(cm) 안에서만 이동해 봇을 한곳에 모은다. 밀집 시험용.', trim: true),
    string(name: 'DISCONNECT_COUNT_PER_INTERVAL', defaultValue: '0', description: '노드마다 1초마다 끊고 재접속시킬 봇 수 (0이면 재접속 없음, 두 노드 합은 2배).', trim: true),
    choice(name: 'DISCONNECT_MODE', choices: ['Graceful', 'Abrupt', 'Mixed'], description: '재접속 시 끊는 방식.'),
    choice(name: 'TEST_MODE', choices: ['Consistency', 'Load'], description: 'Consistency: 품질 실패(관찰자 화면 오차 초과)도 실패로 끝낸다. Load: 품질 실패는 세기만 하고 같은 부하를 끝까지 유지한다(부하 시험). 정합성 실패는 둘 다 실패.'),
    string(name: 'MAX_QUEUED_PACKET_COUNT', defaultValue: '0', description: '봇마다 수신 대기열 상한 (0: 배포값, 1~1000000). 단일 맵 시험은 50000.', trim: true),
    choice(name: 'BEHAVIOR', choices: ['Move', 'Hunt'], description: 'Move: 무작위 클릭 이동. Hunt: 필드(FIELD_MAP_ID)의 시야 안 몬스터에게 걸어가 SKILL_IDS 스킬로 사냥. 하나만 켠다.')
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
    def countText = params.CLIENT_COUNT
    def baseText = params.ACCOUNT_BASE
    if (!(countText ==~ /[0-9]{1,5}/) || !(baseText ==~ /[0-9]{1,5}/)) {
        error('CLIENT_COUNT and ACCOUNT_BASE must be integers between 1 and 99999.')
    }
    int clientCount = countText.toInteger()
    int accountBase = baseText.toInteger()
    if (clientCount < dummyNodes.size() || accountBase < 1 || accountBase + clientCount - 1 > 99999) {
        error('CLIENT_COUNT must be at least 2 and ACCOUNT_BASE + CLIENT_COUNT - 1 must not exceed 99999.')
    }
    def release = params.RELEASE
    if (!(release ==~ /([0-9]{6}-[0-9]{6}-GameDummy)?/)) {
        error('RELEASE must be empty or a folder name like 260208-221530-GameDummy.')
    }
    if (release == '') {
        node(dummyNodes[0]) {
            def latest = powershell(returnStdout: true, script: '''
$latest = Get-ChildItem -LiteralPath 'C:/MMO/GameDummy' -Directory -ErrorAction SilentlyContinue |
    Where-Object { $PSItem.Name -match '^[0-9]{6}-[0-9]{6}-GameDummy$' } | Sort-Object Name | Select-Object -Last 1
if (-not $latest) { throw 'No release under C:/MMO/GameDummy. Run Copy_GameDummy first.' }
Write-Output $latest.Name
''').trim()
            release = latest.substring(latest.lastIndexOf('\n') + 1).trim()
        }
    }
    echo "Release: ${release}"
    def runs = [:]
    int nextAccount = accountBase
    for (int i = 0; i < dummyNodes.size(); ++i) {
        // 홀수 인원은 앞 노드가 하나 더 맡는다.
        int nodeCount = clientCount.intdiv(dummyNodes.size()) + (i < clientCount % dummyNodes.size() ? 1 : 0)
        def nodeName = dummyNodes[i]
        def nodeEnv = ["CLIENT_COUNT=${nodeCount}".toString(), "ACCOUNT_BASE=${nextAccount}".toString(), "DUMMY_RELEASE=${release}".toString()]
        echo "${nodeName}: CLIENT_COUNT=${nodeCount}, ACCOUNT_BASE=${nextAccount}"
        nextAccount += nodeCount
        runs[nodeName] = {
            node(nodeName) {
                timeout(time: timeoutSeconds, unit: 'SECONDS') {
                    try {
                        withEnv(nodeEnv) {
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
# ENABLED처럼 여러 구역에 있는 키는 그 구역(다음 구역 이름 줄 전까지) 안에서만 바꾼다.
function Set-SectionValue([string]$text, [string]$section, [string]$name, [string]$value) {
    $header = [regex]::Match($text, '(?m)^' + $section + ':')
    if (-not $header.Success) { throw "Expected a $section section in the config." }
    $start = $header.Index + $header.Length
    $next = [regex]::Match($text.Substring($start), '(?m)^\\w+:')
    $end = $text.Length
    if ($next.Success) { $end = $start + $next.Index }
    return $text.Substring(0, $start) + (Set-ConfigValue $text.Substring($start, $end - $start) $name $value) + $text.Substring($end)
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
if ($env:TEST_MODE -cnotin @('Consistency', 'Load')) { throw 'TEST_MODE must be Consistency or Load.' }
$values.TEST_MODE = $env:TEST_MODE
$maxQueuedPacketCount = Read-Number MAX_QUEUED_PACKET_COUNT 0 1000000
if ($maxQueuedPacketCount -ne 0) { $values.MAX_QUEUED_PACKET_COUNT = $maxQueuedPacketCount }
if ($env:BEHAVIOR -cnotin @('Move', 'Hunt')) { throw 'BEHAVIOR must be Move or Hunt.' }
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
$source = Join-Path 'C:/MMO/GameDummy' $env:DUMMY_RELEASE
foreach ($name in @('DummyClient.exe', 'DummyClientConfig.conf', 'Data', 'version.txt')) {
    if (-not (Test-Path -LiteralPath (Join-Path $source $name))) { throw "$name is missing in $source. Run Copy_GameDummy first." }
}
# 노드 이름을 붙여 두 노드의 결과를 아티팩트에서 구분한다.
$run = Join-Path $env:WORKSPACE ('dummy-' + $env:BUILD_NUMBER + '-' + $env:NODE_NAME)
New-Item -Path $run -ItemType Directory | Out-Null
Copy-Item -LiteralPath (Join-Path $source 'DummyClient.exe'), (Join-Path $source 'DummyClientConfig.conf'), (Join-Path $source 'version.txt') -Destination $run
Copy-Item -LiteralPath (Join-Path $source 'Data') -Destination $run -Recurse
$configPath = Join-Path $run 'DummyClientConfig.conf'
$config = [IO.File]::ReadAllText($configPath, [Text.Encoding]::Unicode)
foreach ($name in $values.Keys) { $config = Set-ConfigValue $config $name $values[$name] }
# 행동은 둘 중 하나만 켠다(더미 설정이 둘 다 켜면 거절한다). 사냥은 배포 설정의 FIELD_MAP_ID(필드)와 SKILL_IDS를 쓴다.
$isHunt = $env:BEHAVIOR -ceq 'Hunt'
$config = Set-SectionValue $config 'Move' 'ENABLED' ([int](-not $isHunt))
$config = Set-SectionValue $config 'Hunt' 'ENABLED' ([int]$isHunt)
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
                        archiveArtifacts artifacts: "dummy-${env.BUILD_NUMBER}-${nodeName}/DummyReports/**/RunSummary.json,"
                            + "dummy-${env.BUILD_NUMBER}-${nodeName}/version.txt", allowEmptyArchive: true
                    }
                }
            }
        }
    }
    stage('Run Release DummyClient') {
        parallel runs
    }
} catch (org.jenkinsci.plugins.workflow.steps.FlowInterruptedException interrupted) {
    throw interrupted
} catch (Exception failure) {
    notifySlack('DUMMY RUN FAILED', 'danger')
    throw failure
}
notifySlack('DUMMY RUN SUCCESS', 'good')
