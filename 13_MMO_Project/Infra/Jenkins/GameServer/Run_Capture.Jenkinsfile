def notifySlack(String status, String color) {
    slackSend channel: '#jenkins-build-alert', color: color, failOnError: false,
        message: "*${status}*\nJob: ${env.JOB_NAME}\nBuild: #${env.BUILD_NUMBER}\nURL: ${env.BUILD_URL}"
}

// 부하 시험 중 WPR(game-server CPU 호출 스택)과 Wireshark(세 노드, Tailscale 어댑터의 게임 TCP)를 받는다.
// TestManager(Docs/Plan/Common/003 7절)가 더미 실행 전에 ACTION=Start, 서버를 끈 뒤 같은 RUN_ID로 ACTION=Analyze를 부른다.
//   Start:   노드마다 "대기 → 수집" 프로세스를 Jenkins와 분리해 띄운다(더미 노드는 Run_GameDummy가 실행자를 잡는다).
//   Analyze: 수집이 끝나기를 기다려 노드에서 분석하고 요약만 아티팩트로 남긴다.
//            capture/<game|build|dummy>/ : <노드>.log, <노드>_dumpcap.txt, pcap_iostat.txt(tshark), wpr_stack.html(xperf)
// 원본(.etl, .pcapng)은 각 노드의 C:/TestRuns/<RUN_ID>/에 남기고 최근 KEEP_RUNS개 실행만 둔다.
def captureNodes = ['windows-game-server-01', 'windows-build-server-01', 'windows-dummy-server-01']
def captureNames = ['game', 'build', 'dummy']
def configured = params.containsKey('ACTION') && params.containsKey('RUN_ID') && params.containsKey('WPR') && params.containsKey('PCAP') &&
    params.containsKey('SERVER_BUILD')
properties([disableConcurrentBuilds(), parameters([
    choice(name: 'ACTION', choices: ['Start', 'Analyze'], description: 'Start: 노드에서 대기 후 수집을 시작한다. Analyze: 수집 결과를 분석해 요약을 남긴다.'),
    string(name: 'RUN_ID', defaultValue: '', description: '실행 구분 이름(영문·숫자·.-_ 80자 이하). Start와 Analyze에 같은 값을 준다.', trim: true),
    string(name: 'WPR', defaultValue: '0', description: '1이면 game-server에서 WPR CPU 트레이스를 받는다.', trim: true),
    string(name: 'PCAP', defaultValue: '0', description: '1이면 세 노드에서 Tailscale 어댑터의 tcp 26011을 받는다(앞 80바이트).', trim: true),
    string(name: 'WPR_DELAY_SEC', defaultValue: '60', description: 'Start 뒤 WPR 시작까지 기다릴 초 (0~172800).', trim: true),
    string(name: 'PCAP_DELAY_SEC', defaultValue: '30', description: 'Start 뒤 캡처 시작까지 기다릴 초 (0~172800).', trim: true),
    string(name: 'DURATION_SEC', defaultValue: '20', description: '수집 시간 (5~120초).', trim: true),
    string(name: 'SERVER_BUILD', defaultValue: '0', description: 'Analyze: WPR 심볼(GameServer.pdb)을 읽을 Run_GameServer 빌드 번호.', trim: true),
    string(name: 'SERVER_IP', defaultValue: '100.100.119.76', description: 'Analyze: 패킷 방향을 가를 게임 서버 IPv4.', trim: true),
    string(name: 'KEEP_RUNS', defaultValue: '5', description: 'Analyze: 노드마다 남길 최근 실행 수 (1~50).', trim: true)
])])
if (!configured) {
    echo 'Parameters registered. Nothing was captured.'
    return
}
try {
    if (!(params.RUN_ID ==~ /[A-Za-z0-9._-]{1,80}/)) {
        error('RUN_ID must be 1~80 characters of letters, digits, dot, dash or underscore.')
    }
    if (!(params.WPR ==~ /[01]/) || !(params.PCAP ==~ /[01]/) || (params.WPR == '0' && params.PCAP == '0')) {
        error('WPR and PCAP must be 0 or 1, and at least one must be 1.')
    }
    for (name in ['WPR_DELAY_SEC', 'PCAP_DELAY_SEC', 'DURATION_SEC', 'SERVER_BUILD', 'KEEP_RUNS']) {
        if (!(params[name] ==~ /[0-9]{1,6}/)) {
            error("${name} must be a non-negative integer.")
        }
    }
    if (params.DURATION_SEC.toInteger() < 5 || params.DURATION_SEC.toInteger() > 120 || params.KEEP_RUNS.toInteger() < 1 ||
        params.KEEP_RUNS.toInteger() > 50) {
        error('DURATION_SEC must be 5~120 and KEEP_RUNS 1~50.')
    }
    if (params.ACTION == 'Analyze' && params.WPR == '1' && params.SERVER_BUILD == '0') {
        error('Analyze with WPR=1 needs SERVER_BUILD for the symbols.')
    }

    def runs = [:]
    for (int i = 0; i < captureNodes.size(); ++i) {
        def nodeName = captureNodes[i]
        def shortName = captureNames[i]
        // WPR은 game-server만 받는다. 다른 노드는 패킷 캡처를 켰을 때만 참여한다.
        def nodeWpr = (shortName == 'game' && params.WPR == '1') ? '1' : '0'
        if (nodeWpr == '0' && params.PCAP == '0') {
            continue
        }
        def nodeEnv = ["CAPTURE_NODE=${shortName}".toString(), "NODE_WPR=${nodeWpr}".toString()]
        runs[nodeName] = {
            node(nodeName) {
                withEnv(nodeEnv) {
                    if (params.ACTION == 'Start') {
                        timeout(time: 2, unit: 'MINUTES') {
                            powershell '''
$ErrorActionPreference = 'Stop'
$out = Join-Path 'C:/TestRuns' $env:RUN_ID
New-Item -Path $out -ItemType Directory -Force | Out-Null
if (Test-Path -LiteralPath (Join-Path $out ($env:CAPTURE_NODE + '.log'))) {
    throw "Capture already started for $env:RUN_ID on this node. Use a new RUN_ID."
}
$ifGuid = (Get-NetAdapter -Name 'Tailscale').InterfaceGuid
$script = Join-Path $out ($env:CAPTURE_NODE + '_capture.ps1')
@'
param([string]$Out, [string]$Node, [int]$Wpr, [int]$Pcap, [int]$WprDelay, [int]$PcapDelay, [int]$Duration, [string]$IfGuid)
$ErrorActionPreference = 'Continue'
$log = Join-Path $Out ($Node + '.log')
function Log([string]$text) { Add-Content -LiteralPath $log -Value ((Get-Date).ToUniversalTime().ToString('o') + ' ' + $text) }
Log 'started'
$t0 = Get-Date
$steps = @()
if ($Pcap -eq 1) { $steps += [pscustomobject]@{ Delay = $PcapDelay; Kind = 'pcap' } }
if ($Wpr -eq 1) { $steps += [pscustomobject]@{ Delay = $WprDelay; Kind = 'wpr' } }
foreach ($step in ($steps | Sort-Object Delay)) {
    $wait = $step.Delay - ((Get-Date) - $t0).TotalSeconds
    if ($wait -gt 0) { Start-Sleep -Milliseconds ([int]($wait * 1000)) }
    if ($step.Kind -eq 'pcap') {
        Log 'pcap begin'
        $arguments = @('-i', ('\\Device\\NPF_' + $IfGuid), '-f', '"tcp port 26011"', '-s', '80', '-a', ('duration:' + $Duration), '-q',
            '-w', ('"' + (Join-Path $Out ($Node + '.pcapng')) + '"'))
        $process = Start-Process -FilePath 'C:/Program Files/Wireshark/dumpcap.exe' -ArgumentList $arguments -NoNewWindow -Wait -PassThru `
            -RedirectStandardError (Join-Path $Out ($Node + '_dumpcap.txt'))
        Log ('pcap end exit=' + $process.ExitCode)
    } else {
        Log 'wpr begin'
        & wpr.exe -cancel 2>&1 | Out-Null
        & wpr.exe -start CPU -filemode 2>&1 | Out-Null
        Log ('wpr recording exit=' + $LASTEXITCODE)
        Start-Sleep -Seconds $Duration
        & wpr.exe -stop (Join-Path $Out ($Node + '.etl')) 2>&1 | Out-Null
        Log ('wpr end exit=' + $LASTEXITCODE)
    }
}
Set-Content -LiteralPath (Join-Path $Out ($Node + '.done')) -Value ((Get-Date).ToUniversalTime().ToString('o'))
'@ | Set-Content -LiteralPath $script -Encoding UTF8

# Start through local WMI so the capture does not inherit Jenkins' handles and outlives this build.
$ps = Join-Path $PSHOME 'powershell.exe'
$cmd = ('"{0}" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File "{1}" -Out "{2}" -Node {3} -Wpr {4} -Pcap {5} ' +
    '-WprDelay {6} -PcapDelay {7} -Duration {8} -IfGuid "{9}"') -f $ps, $script, $out, $env:CAPTURE_NODE, $env:NODE_WPR, $env:PCAP,
    $env:WPR_DELAY_SEC, $env:PCAP_DELAY_SEC, $env:DURATION_SEC, $ifGuid
$started = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{CommandLine=$cmd; CurrentDirectory=$out}
if ($started.ReturnValue -ne 0) { throw ('Win32_Process.Create returned ' + $started.ReturnValue) }
$clock = [System.Diagnostics.Stopwatch]::StartNew()
while (-not (Test-Path -LiteralPath (Join-Path $out ($env:CAPTURE_NODE + '.log')))) {
    if (-not (Get-Process -Id $started.ProcessId -ErrorAction SilentlyContinue)) { throw ('Capture exited early; inspect ' + $out) }
    if ($clock.Elapsed.TotalSeconds -gt 30) { throw ('Capture did not start within 30 seconds; inspect ' + $out) }
    Start-Sleep -Milliseconds 500
}
Write-Output ($env:CAPTURE_NODE + ' capture scheduled: PID=' + $started.ProcessId + ' wpr=' + $env:NODE_WPR + ' pcap=' + $env:PCAP)
Write-Output ('out=' + $out)
'''
                        }
                    } else {
                        timeout(time: 40, unit: 'MINUTES') {
                            powershell '''
$ErrorActionPreference = 'Stop'
$out = Join-Path 'C:/TestRuns' $env:RUN_ID
$node = $env:CAPTURE_NODE
if (-not (Test-Path -LiteralPath (Join-Path $out ($node + '.log')))) { throw "No capture for $env:RUN_ID on this node." }
# 수집 프로세스가 끝나기를 기다린다(wpr -stop은 큰 트레이스에서 수십 초 걸린다).
$clock = [System.Diagnostics.Stopwatch]::StartNew()
while (-not (Test-Path -LiteralPath (Join-Path $out ($node + '.done')))) {
    if ($clock.Elapsed.TotalMinutes -gt 10) { throw ('Capture did not finish within 10 minutes; inspect ' + $out) }
    Start-Sleep -Seconds 2
}
$art = Join-Path $env:WORKSPACE ('capture/' + $node)
if (Test-Path -LiteralPath $art) { Remove-Item -LiteralPath $art -Recurse -Force }
New-Item -Path $art -ItemType Directory | Out-Null
Copy-Item -LiteralPath (Join-Path $out ($node + '.log')) -Destination $art
$pcap = Join-Path $out ($node + '.pcapng')
if (Test-Path -LiteralPath $pcap) {
    Copy-Item -LiteralPath (Join-Path $out ($node + '_dumpcap.txt')) -Destination $art
    # 방향별 프레임·IP 바이트, 재전송, 유실 세그먼트, 중복 ACK(서버 → 클라이언트 = ip.src가 서버).
    # 앞 80바이트만 받아 SUM(tcp.len)은 0이 나오므로 바이트는 Bytes 열(IP 패킷 길이)을 쓴다.
    $s = $env:SERVER_IP
    $columns = @("ip.src==$s", "ip.dst==$s",
        "ip.src==$s && tcp.analysis.retransmission", "ip.dst==$s && tcp.analysis.retransmission",
        "ip.src==$s && tcp.analysis.lost_segment", "ip.dst==$s && tcp.analysis.lost_segment",
        "ip.src==$s && tcp.analysis.duplicate_ack", "ip.dst==$s && tcp.analysis.duplicate_ack")
    $stat = '"io,stat,0,' + ($columns -join ',') + '"'
    $tsharkErr = Join-Path $art 'tshark_err.txt'
    $tshark = 'C:/Program Files/Wireshark/tshark.exe'
    $process = Start-Process -FilePath $tshark -ArgumentList @('-r', ('"' + $pcap + '"'), '-q', '-z', $stat) `
        -NoNewWindow -Wait -PassThru -RedirectStandardOutput (Join-Path $art 'pcap_iostat.txt') -RedirectStandardError $tsharkErr
    if ($process.ExitCode -ne 0) { throw ('tshark exited ' + $process.ExitCode + ': ' + (Get-Content -Raw $tsharkErr)) }
    Write-Output ($node + ' pcap bytes=' + (Get-Item -LiteralPath $pcap).Length)
}
$etl = Join-Path $out ($node + '.etl')
if (Test-Path -LiteralPath $etl) {
    # 심볼은 그 실행의 서버 폴더(같은 빌드의 GameServer.pdb)만 본다. 외부 심볼 서버는 쓰지 않는다.
    $symbols = Join-Path (Join-Path (Split-Path -Parent $env:WORKSPACE) 'Run_GameServer') ('server-' + $env:SERVER_BUILD)
    if (-not (Test-Path -LiteralPath (Join-Path $symbols 'GameServer.pdb'))) { throw "No GameServer.pdb in $symbols" }
    $env:_NT_SYMBOL_PATH = $symbols
    $env:_NT_SYMCACHE_PATH = 'C:/TestRuns/symcache'
    $xperf = 'C:/Program Files (x86)/Windows Kits/10/Windows Performance Toolkit/xperf.exe'
    $stackHtml = Join-Path $art 'wpr_stack.html'
    $process = Start-Process -FilePath $xperf -ArgumentList @('-i', ('"' + $etl + '"'), '-symbols', '-o', ('"' + $stackHtml + '"'),
        '-a', 'stack', '-butterfly', '30', '-process', 'GameServer', '-event', 'Sample') -NoNewWindow -Wait -PassThru `
        -RedirectStandardOutput (Join-Path $art 'xperf_out.txt') -RedirectStandardError (Join-Path $art 'xperf_err.txt')
    if ($process.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $stackHtml)) {
        throw ('xperf exited ' + $process.ExitCode + ': ' + (Get-Content -Raw (Join-Path $art 'xperf_err.txt')))
    }
    Write-Output ($node + ' wpr etl bytes=' + (Get-Item -LiteralPath $etl).Length)
}
# 원본은 최근 KEEP_RUNS개 실행만 남긴다(트레이스는 실행마다 GB 단위).
$keep = [int]$env:KEEP_RUNS
$old = Get-ChildItem -LiteralPath 'C:/TestRuns' -Directory | Where-Object { $PSItem.Name -ne 'symcache' } |
    Sort-Object CreationTimeUtc -Descending | Select-Object -Skip $keep
foreach ($folder in $old) {
    Remove-Item -LiteralPath $folder.FullName -Recurse -Force
    Write-Output ('Pruned ' + $folder.Name)
}
'''
                            archiveArtifacts artifacts: "capture/${shortName}/*", excludes: '**/xperf_out.txt', fingerprint: false
                        }
                    }
                }
            }
        }
    }
    stage("${params.ACTION} Capture") {
        parallel runs
    }
} catch (org.jenkinsci.plugins.workflow.steps.FlowInterruptedException interrupted) {
    throw interrupted
} catch (Exception failure) {
    notifySlack('CAPTURE FAILED', 'danger')
    throw failure
}
