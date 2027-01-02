def notifySlack(String status, String color) {
    slackSend channel: '#jenkins-build-alert', color: color, failOnError: false,
        message: "*${status}*\nJob: ${env.JOB_NAME}\nBuild: #${env.BUILD_NUMBER}\nURL: ${env.BUILD_URL}"
}

def configured = params.containsKey('IP') && params.containsKey('METRICS_BIND_ADDRESS') && params.containsKey('SLOW_HANDLER_LOG_MS') &&
    params.containsKey('RELEASE') && params.containsKey('FIELD_MAX_USER_COUNT') && params.containsKey('MONSTERS_PER_MAP')
properties([disableConcurrentBuilds(), parameters([
    string(name: 'RELEASE', defaultValue: '', description: '실행할 배포 폴더 이름(C:/MMO/GameServer/<YYMMDD-HHMMSS>-GameServer). 비우면 가장 최근 것. Upload_GameServer가 만든다.', trim: true),
    string(name: 'IP', defaultValue: '100.100.119.76', description: '서버 리슨 IPv4. 더미(build-server)·에디터가 접속하는 game-server의 Tailscale IPv4(100.100.119.76). 127.0.0.1은 game-server 안에서만 접속된다. 0.0.0.0 불가.', trim: true),
    string(name: 'PORT', defaultValue: '26011', description: '서버 포트 (1~65535). 더미 잡과 같은 값.', trim: true),
    string(name: 'MAX_SESSION_COUNT', defaultValue: '5000', description: '최대 동시 세션 슬롯 수 (1~65535).', trim: true),
    string(name: 'ACCEPTEX_COUNT', defaultValue: '8', description: '미리 걸어둘 접속 수락 요청 수 (1~65535).', trim: true),
    string(name: 'IOCP_WORKER_COUNT', defaultValue: '2', description: '네트워크 IOCP 워커 수 (1~64).', trim: true),
    string(name: 'IOCP_CONCURRENCY', defaultValue: '2', description: 'IOCP 완료 처리 동시성 (1~IOCP_WORKER_COUNT).', trim: true),
    string(name: 'CONTENTS_WORKER_COUNT', defaultValue: '4', description: '콘텐츠 워커 수 (1~64).', trim: true),
    string(name: 'CONTENTS_FPS', defaultValue: '20', description: '콘텐츠 프레임의 초당 실행 목표 (1~1000).', trim: true),
    choice(name: 'CONSOLE_LOG_LEVEL', choices: ['Info', 'Error', 'Debug'], description: '콘솔(stdout.log) 로그 레벨. Debug는 부하 시험에서 로그 큐를 압박한다.'),
    choice(name: 'FILE_LOG_LEVEL', choices: ['Info', 'Error', 'Debug'], description: '파일(LogFile/run-*) 로그 레벨. Alloy가 이 파일을 Loki로 보낸다.'),
    string(name: 'LOG_POLL_INTERVAL_MS', defaultValue: '10', description: '로그 스레드 확인 주기 (1~1000 ms).', trim: true),
    string(name: 'LOG_QUEUE_CAPACITY', defaultValue: '1024', description: '로그 생산자 스레드당 큐 용량 (1~1048576건).', trim: true),
    string(name: 'SECTOR_VIEW_RADIUS', defaultValue: '1', description: '시야 섹터 반경 (0~4).', trim: true),
    string(name: 'PROFILE_INTERVAL_SEC', defaultValue: '300', description: '프로파일 CSV(LogFile/Profile) 출력 주기 (0~86400초, 0이면 종료 때만).', trim: true),
    string(name: 'SLOW_HANDLER_LOG_MS', defaultValue: '5', description: '패킷 처리가 이 시간(ms)을 넘으면 slow_packet_handler 로그 (0~1000, 0이면 꺼짐).', trim: true),
    string(name: 'METRICS_PORT', defaultValue: '0', description: 'Prometheus /metrics 포트 (0이면 꺼짐, 모니터링 수집 대상은 9465).', trim: true),
    string(name: 'METRICS_BIND_ADDRESS', defaultValue: '', description: '메트릭을 켤 때 game-server 노드가 소유한 IPv4 주소(100.100.119.76).', trim: true),
    string(name: 'FIELD_MAX_USER_COUNT', defaultValue: '0', description: 'Field 맵 정원 (0: 배포값, 1~65535: 실행 폴더 Map.sdat만 변경). 단일 맵 시험용.', trim: true),
    string(name: 'MONSTERS_PER_MAP', defaultValue: '0', description: '맵당 몬스터 수 (0: 배포값, 아니면 배포값의 배수: 실행 폴더 SpawnGroupMonster.sdat만 변경). 몬스터를 늘린 시험용.', trim: true)
])])
if (!configured) {
    echo 'Parameters registered. No executable was started.'
    return
}
try {
    timeout(time: 2, unit: 'MINUTES') {
        node('windows-game-server-01') {
            stage('Start Release GameServer') {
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
function Read-Level($name) {
    $raw = [Environment]::GetEnvironmentVariable($name)
    if ($raw -cnotin @('Debug', 'Info', 'Error')) { throw "$name must be Debug, Info or Error." }
    return $raw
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
# 실행 폴더의 .sdat 표를 읽고 쓴다. 배포 폴더는 바꾸지 않는다.
# 파일: 'GDAT'(4) 버전(3) 이름 길이(uint32) 이름 스키마 해시(32) 행 수(uint32) 행. 여기서 읽는 표는 모든 열이 4바이트다.
# $columns는 표의 서버 열을 순서대로 적은 것이다. 표의 서버 열을 바꾸면 부르는 곳도 맞춘다.
function Get-TablePath([string]$table) { return Join-Path $run ('Data/Server/' + $table + '.sdat') }
function Read-Table([string]$table, [string[]]$columns) {
    $bytes = [IO.File]::ReadAllBytes((Get-TablePath $table))
    $offset = 11 + [BitConverter]::ToInt32($bytes, 7) + 36
    $rowCount = [BitConverter]::ToInt32($bytes, $offset - 4)
    if ([Text.Encoding]::ASCII.GetString($bytes, 0, 4) -cne 'GDAT' -or $bytes.Length -ne $offset + $rowCount * $columns.Count * 4) {
        throw "Unexpected $table.sdat layout. Its server columns must be: $columns."
    }
    for ($index = 0; $index -lt $rowCount; ++$index) {
        $row = [ordered]@{}
        foreach ($column in $columns) {
            $row[$column] = [BitConverter]::ToInt32($bytes, $offset)
            $offset += 4
        }
        [pscustomobject]$row
    }
}
function Write-Table([string]$table, $rows) {
    $bytes = [IO.File]::ReadAllBytes((Get-TablePath $table))
    $offset = 11 + [BitConverter]::ToInt32($bytes, 7) + 36
    foreach ($row in $rows) {
        foreach ($cell in $row.PSObject.Properties) {
            [BitConverter]::GetBytes([int]$cell.Value).CopyTo($bytes, $offset)
            $offset += 4
        }
    }
    [IO.File]::WriteAllBytes((Get-TablePath $table), $bytes)
}
function Set-ConfigValue([string]$text, [string]$name, [string]$value) {
    $pattern = '(?m)^([ \t]*-[ \t]*' + $name + '[ \t]*=[ \t]*)[^;\\r\\n]+(?=;)'
    if ([regex]::Matches($text, $pattern).Count -ne 1) { throw "Expected exactly one $name config entry." }
    return [regex]::Replace($text, $pattern, ('${1}' + $value))
}
$values = [ordered]@{
    IP = (Read-SpecificIPv4 IP)
    PORT = (Read-Number PORT 1 65535)
    MAX_SESSION_COUNT = (Read-Number MAX_SESSION_COUNT 1 65535)
    ACCEPTEX_COUNT = (Read-Number ACCEPTEX_COUNT 1 65535)
    IOCP_WORKER_COUNT = (Read-Number IOCP_WORKER_COUNT 1 64)
}
$values.IOCP_CONCURRENCY = Read-Number IOCP_CONCURRENCY 1 $values.IOCP_WORKER_COUNT
$values.CONTENTS_WORKER_COUNT = Read-Number CONTENTS_WORKER_COUNT 1 64
$values.CONTENTS_FPS = Read-Number CONTENTS_FPS 1 1000
$values.CONSOLE_LOG_LEVEL = Read-Level CONSOLE_LOG_LEVEL
$values.FILE_LOG_LEVEL = Read-Level FILE_LOG_LEVEL
$values.LOG_POLL_INTERVAL_MS = Read-Number LOG_POLL_INTERVAL_MS 1 1000
$values.LOG_QUEUE_CAPACITY = Read-Number LOG_QUEUE_CAPACITY 1 1048576
$values.SECTOR_VIEW_RADIUS = Read-Number SECTOR_VIEW_RADIUS 0 4
$values.PROFILE_INTERVAL_SEC = Read-Number PROFILE_INTERVAL_SEC 0 86400
$values.SLOW_HANDLER_LOG_MS = Read-Number SLOW_HANDLER_LOG_MS 0 1000
$values.METRICS_PORT = Read-Number METRICS_PORT 0 65535
$fieldMaxUserCount = Read-Number FIELD_MAX_USER_COUNT 0 65535
$monstersPerMap = Read-Number MONSTERS_PER_MAP 0 65535
$listenIp = $values.IP
$port = $values.PORT
$metricsPort = $values.METRICS_PORT
$metricsAddress = $env:METRICS_BIND_ADDRESS
if ($metricsPort -ne 0) {
    $ip = $null
    if (-not [Net.IPAddress]::TryParse($metricsAddress, [ref]$ip) -or $ip.AddressFamily -ne 'InterNetwork' -or
        $ip.ToString() -cne $metricsAddress -or $ip.Equals([Net.IPAddress]::Any)) {
        throw 'METRICS_BIND_ADDRESS must be a specific IPv4 address when metrics are enabled.'
    }
    if ($metricsPort -eq $port -and $metricsAddress -eq $listenIp) { throw 'Game and metrics must not share the same listener address and port.' }
    $values.METRICS_BIND_ADDRESS = $metricsAddress
}
# 실행할 배포 폴더. 비어 있으면 이름(업로드 시각)이 가장 늦은 것이다.
$releaseRoot = 'C:/MMO/GameServer'
$releasePattern = '^[0-9]{6}-[0-9]{6}-GameServer$'
$release = $env:RELEASE
if ([string]::IsNullOrEmpty($release)) {
    $latest = Get-ChildItem -LiteralPath $releaseRoot -Directory -ErrorAction SilentlyContinue |
        Where-Object { $PSItem.Name -match $releasePattern } | Sort-Object Name | Select-Object -Last 1
    if (-not $latest) { throw "No release under $releaseRoot. Run Upload_GameServer first." }
    $release = $latest.Name
} elseif ($release -notmatch $releasePattern) {
    throw 'RELEASE must be a folder name like 260208-221530-GameServer.'
}
$source = Join-Path $releaseRoot $release
foreach ($name in @('GameServer.exe', 'GameServer.pdb', 'Config.conf', 'Data', 'version.txt')) {
    if (-not (Test-Path -LiteralPath (Join-Path $source $name))) { throw "$name is missing in $source." }
}
$run = Join-Path $env:WORKSPACE ('server-' + $env:BUILD_NUMBER)
if (Get-NetTCPConnection -State Listen -LocalPort $port -ErrorAction SilentlyContinue) { throw "Port $port already has a listener. No process was stopped." }
New-Item -Path $run -ItemType Directory | Out-Null
# pdb를 exe 옆에 두어 실행 폴더에 남는 덤프를 바로 읽을 수 있게 한다.
Copy-Item -LiteralPath (Join-Path $source 'GameServer.exe'), (Join-Path $source 'GameServer.pdb'), (Join-Path $source 'Config.conf'),
    (Join-Path $source 'version.txt') -Destination $run
Copy-Item -LiteralPath (Join-Path $source 'Data') -Destination $run -Recurse
if ($fieldMaxUserCount -ne 0) {
    $maps = @(Read-Table 'World/Map' MapId, MapType, MinXCm, MinYCm, MaxXCm, MaxYCm, SpawnXCm, SpawnYCm, MaxUserCount,
        IdleTimeoutSeconds, SectorSizeCm, RespawnMapId)
    $fieldMaps = @($maps | Where-Object { $PSItem.MapType -eq 2 })
    if ($fieldMaps.Count -eq 0) { throw 'Map.sdat has no Field map.' }
    foreach ($map in $fieldMaps) { $map.MaxUserCount = $fieldMaxUserCount }
    Write-Table 'World/Map' $maps
    Write-Output ('Field MaxUserCount=' + $fieldMaxUserCount + ' maps=' + $fieldMaps.Count + ' (run folder only)')
}
if ($monstersPerMap -ne 0) {
    # 배치된 스포너마다 소환하는 무리의 몬스터 수를 더해 배포된 맵당 몬스터 수를 구하고, 모든 무리를 같은 배수로 늘린다.
    $members = @(Read-Table 'Spawner/SpawnGroupMonster' SpawnGroupMonsterId, SpawnGroupId, MonsterId, Count)
    $spawners = @(Read-Table 'Spawner/Spawner' SpawnerId, RespawnSeconds, SpawnGroupId)
    $placements = @(Read-Table 'Placement/MapPlacement' PlacementId, MapId, PlacementType, XCm, YCm)
    $deployedByMap = @{}
    foreach ($placed in @(Read-Table 'Placement/MapSpawnerPlacement' PlacementId, SpawnerId, RadiusCm)) {
        $mapId = ($placements | Where-Object { $PSItem.PlacementId -eq $placed.PlacementId }).MapId
        $groupId = ($spawners | Where-Object { $PSItem.SpawnerId -eq $placed.SpawnerId }).SpawnGroupId
        $deployedByMap[$mapId] += ($members | Where-Object { $PSItem.SpawnGroupId -eq $groupId } | Measure-Object Count -Sum).Sum
    }
    $deployed = @($deployedByMap.Values | Sort-Object -Unique)
    if ($deployed.Count -ne 1 -or $monstersPerMap % $deployed[0] -ne 0) {
        throw ('MONSTERS_PER_MAP must be a multiple of the deployed count: ' + ($deployed -join ', '))
    }
    $scale = $monstersPerMap / $deployed[0]
    foreach ($member in $members) { $member.Count *= $scale }
    Write-Table 'Spawner/SpawnGroupMonster' $members
    Write-Output ('Monsters per map=' + $monstersPerMap + ' (deployed ' + $deployed[0] + ' x ' + $scale + ', run folder only)')
}
Write-Output ('Release: ' + $release)
Get-Content -LiteralPath (Join-Path $run 'version.txt') -Encoding UTF8 | Where-Object { $PSItem -match '^(commit|subject)=' } | Write-Output
$configPath = Join-Path $run 'Config.conf'
$config = [IO.File]::ReadAllText($configPath, [Text.Encoding]::Unicode)
foreach ($name in $values.Keys) { $config = Set-ConfigValue $config $name $values[$name] }
[IO.File]::WriteAllText($configPath, $config, [Text.Encoding]::Unicode)
$supervisor = Join-Path $run 'run-server.ps1'
@'
$ErrorActionPreference = 'Stop'
$server = New-Object System.Diagnostics.Process
$server.StartInfo.FileName = Join-Path $PSScriptRoot 'GameServer.exe'
$server.StartInfo.WorkingDirectory = $PSScriptRoot
$server.StartInfo.UseShellExecute = $false
$server.StartInfo.CreateNoWindow = $true
$server.StartInfo.RedirectStandardInput = $true
if (-not $server.Start()) { throw 'GameServer could not start.' }
try {
    Set-Content -LiteralPath (Join-Path $PSScriptRoot 'server.pid') -Value $server.Id
    $stopFile = Join-Path $PSScriptRoot 'stop.request'
    while (-not $server.HasExited -and -not (Test-Path -LiteralPath $stopFile)) { Start-Sleep -Milliseconds 250 }
} finally {
    if (-not $server.HasExited) {
        try { $server.StandardInput.WriteLine('/exit'); $server.StandardInput.Flush() } catch { Write-Warning $_ }
        if (-not $server.WaitForExit(5000)) { $server.Kill(); $server.WaitForExit() }
    }
    Write-Output ('GameServer exit code: ' + $server.ExitCode)
    $server.Dispose()
}
'@ | Set-Content -LiteralPath $supervisor -Encoding UTF8

# Start through local WMI so the supervisor does not inherit Jenkins' handles.
$ps = Join-Path $PSHOME 'powershell.exe'
$cmd = '"{0}" /d /s /c ""{1}" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File run-server.ps1 > stdout.log 2> stderr.log < NUL"' -f $env:ComSpec, $ps
$started = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{CommandLine=$cmd; CurrentDirectory=$run}
if ($started.ReturnValue -ne 0) { throw ('Win32_Process.Create returned ' + $started.ReturnValue) }
$pidFile = Join-Path $run 'server.pid'
$clock = [System.Diagnostics.Stopwatch]::StartNew()
try {
    do {
        if (-not (Get-Process -Id $started.ProcessId -ErrorAction SilentlyContinue)) { throw ('GameServer launcher exited; inspect ' + $run) }
        if (Test-Path -LiteralPath $pidFile) {
            $serverPid = 0
            if ([int]::TryParse((Get-Content -LiteralPath $pidFile -Raw), [ref]$serverPid) -and (Get-NetTCPConnection -State Listen -LocalAddress $listenIp -LocalPort $port -OwningProcess $serverPid -ErrorAction SilentlyContinue)) {
                if ($metricsPort -ne 0) {
                    if (-not (Get-NetTCPConnection -State Listen -LocalAddress $metricsAddress -LocalPort $metricsPort -OwningProcess $serverPid -ErrorAction SilentlyContinue)) {
                        throw ('GameServer metrics listener did not start on ' + $metricsAddress + ':' + $metricsPort)
                    }
                    Write-Output ('GameServer metrics: http://' + $metricsAddress + ':' + $metricsPort + '/metrics')
                }
                Write-Output ('GameServer listening on ' + $listenIp + ':' + $port + '; PID=' + $serverPid + '; stop with Stop_GameServer; logs: ' + $run)
                return
            }
        }
        Start-Sleep -Milliseconds 300
    } while ($clock.Elapsed.TotalSeconds -lt 20)
    throw ('GameServer did not listen within 20 seconds; inspect ' + $run)
} catch {
    New-Item -Path (Join-Path $run 'stop.request') -ItemType File -Force | Out-Null
    $stderr = Join-Path $run 'stderr.log'
    if (Test-Path -LiteralPath $stderr) { Get-Content -LiteralPath $stderr -Tail 10 | Write-Output }
    throw
}
'''
            }
        }
    }
} catch (org.jenkinsci.plugins.workflow.steps.FlowInterruptedException interrupted) {
    throw interrupted
} catch (Exception failure) {
    notifySlack('SERVER START FAILED', 'danger')
    throw failure
}
notifySlack('SERVER START SUCCESS', 'good')
