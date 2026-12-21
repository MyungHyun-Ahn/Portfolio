def notifySlack(String status, String color) {
    slackSend channel: '#jenkins-build-alert', color: color, failOnError: false,
        message: "*${status}*\nJob: ${env.JOB_NAME}\nBuild: #${env.BUILD_NUMBER}\nURL: ${env.BUILD_URL}"
}

// 부하 시험 동안 세 PC(game·build·dummy)의 네트워크 상태를 3초마다 기록한다(Tailscale 송수신·드롭, NIC 드롭, TCP 재전송, DPC).
// TestManager(Docs/Plan/Common/003 6절)가 더미 실행 전에 ACTION=Start, 서버 결과 수집 때 같은 RUN_ID로 ACTION=Stop을 부른다.
// Stop 빌드의 아티팩트: netmon/<RUN_ID>/<game|build|dummy>/mon.csv, ts_metrics_*.txt, netstat_end.txt
def monitorNodes = ['windows-game-server-01', 'windows-build-server-01', 'windows-dummy-server-01']
def monitorNames = ['game', 'build', 'dummy']
def configured = params.containsKey('ACTION') && params.containsKey('RUN_ID') && params.containsKey('LIMIT_SEC')
properties([disableConcurrentBuilds(), parameters([
    choice(name: 'ACTION', choices: ['Start', 'Stop'], description: 'Start: 세 PC에서 모니터를 띄운다. Stop: 멈추고 기록을 아티팩트로 남긴다.'),
    string(name: 'RUN_ID', defaultValue: '', description: '실행 구분 이름(영문·숫자·.-_ 80자 이하). Start와 Stop에 같은 값을 준다.', trim: true),
    string(name: 'LIMIT_SEC', defaultValue: '25200', description: 'Stop이 오지 않을 때 스스로 끝나는 시간 (60~172800초).', trim: true)
])])
if (!configured) {
    echo 'Parameters registered. No monitor was started.'
    return
}
try {
    if (!(params.RUN_ID ==~ /[A-Za-z0-9._-]{1,80}/)) {
        error('RUN_ID must be 1~80 characters of letters, digits, dot, dash or underscore.')
    }
    if (!(params.LIMIT_SEC ==~ /[0-9]{1,6}/) || params.LIMIT_SEC.toInteger() < 60 || params.LIMIT_SEC.toInteger() > 172800) {
        error('LIMIT_SEC must be an integer between 60 and 172800.')
    }
    def runs = [:]
    for (int i = 0; i < monitorNodes.size(); ++i) {
        def nodeName = monitorNodes[i]
        def shortName = monitorNames[i]
        def nodeEnv = ["MONITOR_NODE=${shortName}".toString()]
        runs[nodeName] = {
            node(nodeName) {
                withEnv(nodeEnv) {
                    if (params.ACTION == 'Start') {
                        timeout(time: 2, unit: 'MINUTES') {
                            powershell '''
$ErrorActionPreference = 'Stop'
$out = Join-Path $env:WORKSPACE ('netmon/' + $env:RUN_ID + '/' + $env:MONITOR_NODE)
if (Test-Path -LiteralPath $out) { throw "Monitor folder already exists: $out. Use a new RUN_ID." }
New-Item -Path $out -ItemType Directory | Out-Null
$script = Join-Path $out 'NetMonitor.ps1'
@'
param([string]$Out, [int]$Limit)
$ErrorActionPreference = 'Continue'
$log = Join-Path $Out 'mon.csv'
$ts = 'C:/Program Files/Tailscale/tailscale.exe'
$stopFile = Join-Path $Out 'stop.request'
function Tcp() {
    # netstat -s는 연결이 많으면 수십 초 걸려 성능 클래스를 쓴다.
    $c = Get-CimInstance Win32_PerfRawData_Tcpip_TCPv4
    return @([int64]$c.ConnectionsReset, [int64]$c.ConnectionsEstablished, [int64]$c.SegmentsReceivedPersec,
        [int64]$c.SegmentsSentPersec, [int64]$c.SegmentsRetransmittedPersec)
}
function Raw() {
    $nic = @(Get-CimInstance Win32_PerfRawData_Tcpip_NetworkInterface | Where-Object { $_.Name -notmatch 'Tailscale|Loopback|isatap' })
    # Tailscale(Wintun) 어댑터는 성능 클래스에 없어 어댑터 통계로 읽는다.
    $tsn = @(Get-NetAdapterStatistics -Name 'Tailscale*' -ErrorAction SilentlyContinue)
    $p = Get-Process tailscaled -ErrorAction SilentlyContinue | Select-Object -First 1
    $cpu = @(Get-CimInstance Win32_PerfRawData_PerfOS_Processor | Where-Object { $_.Name -ne '_Total' })
    return [pscustomobject]@{
        T = [DateTime]::UtcNow.Ticks
        Sent = ($nic | Measure-Object BytesSentPersec -Sum).Sum
        Recv = ($nic | Measure-Object BytesReceivedPersec -Sum).Sum
        RxDisc = ($nic | Measure-Object PacketsReceivedDiscarded -Sum).Sum
        TxDisc = ($nic | Measure-Object PacketsOutboundDiscarded -Sum).Sum
        TsSent = ($tsn | Measure-Object SentBytes -Sum).Sum
        TsRecv = ($tsn | Measure-Object ReceivedBytes -Sum).Sum
        TsTxDisc = ($tsn | Measure-Object OutboundDiscardedPackets -Sum).Sum
        TsRxDisc = ($tsn | Measure-Object ReceivedDiscardedPackets -Sum).Sum
        TsCpu = [int64]$p.TotalProcessorTime.Ticks
        Dpc = @($cpu | ForEach-Object { [int64]$_.PercentDPCTime })
        CpuT = @($cpu | ForEach-Object { [int64]$_.Timestamp_Sys100NS })
    }
}
& $ts debug metrics > (Join-Path $Out 'ts_metrics_start.txt') 2>&1
Set-Content -LiteralPath $log -Value 'utc,conn,retrans_s,seg_in_s,seg_out_s,resets,nic_sent_MBs,nic_recv_MBs,ts_sent_MBs,ts_recv_MBs,rx_disc,tx_disc,ts_tx_disc,ts_rx_disc,tailscaled_cpu_pct,dpc_max_pct'
$prevT = Tcp; $prevR = Raw; $t0 = Get-Date; $k = 0
while (((Get-Date) - $t0).TotalSeconds -lt $Limit -and -not (Test-Path -LiteralPath $stopFile)) {
    Start-Sleep -Seconds 3
    $t = Tcp; $r = Raw; $now = Get-Date
    $dt = [math]::Max(0.001, ($r.T - $prevR.T) / 1e7)
    $dpcMax = 0
    for ($i = 0; $i -lt $r.Dpc.Count; $i++) {
        $d = $r.CpuT[$i] - $prevR.CpuT[$i]
        if ($d -gt 0) { $v = 100.0 * ($r.Dpc[$i] - $prevR.Dpc[$i]) / $d; if ($v -gt $dpcMax) { $dpcMax = $v } }
    }
    # 드롭 열(rx_disc 등)은 표본 사이(약 3초)의 증가량, 나머지 _s·_MBs 열은 초당 값이다.
    $line = '{0},{1},{2:F0},{3:F0},{4:F0},{5},{6:F1},{7:F1},{8:F1},{9:F1},{10},{11},{12},{13},{14:F0},{15:F0}' -f `
        $now.ToUniversalTime().ToString('HH:mm:ss'), $t[1], (($t[4] - $prevT[4]) / $dt), (($t[2] - $prevT[2]) / $dt), (($t[3] - $prevT[3]) / $dt), $t[0],
        (($r.Sent - $prevR.Sent) / $dt / 1e6), (($r.Recv - $prevR.Recv) / $dt / 1e6), (($r.TsSent - $prevR.TsSent) / $dt / 1e6), (($r.TsRecv - $prevR.TsRecv) / $dt / 1e6),
        ($r.RxDisc - $prevR.RxDisc), ($r.TxDisc - $prevR.TxDisc), ($r.TsTxDisc - $prevR.TsTxDisc), ($r.TsRxDisc - $prevR.TsRxDisc),
        (100.0 * ($r.TsCpu - $prevR.TsCpu) / 1e7 / $dt), $dpcMax
    Add-Content -LiteralPath $log -Value $line
    $prevT = $t; $prevR = $r
    $k++
    # 긴 실행에서도 파일 수가 늘지 않게 5분(100표본)마다 Tailscale 내부 카운터를 남긴다.
    if ($k % 100 -eq 0) { & $ts debug metrics > (Join-Path $Out ('ts_metrics_{0:D4}.txt' -f $k)) 2>&1 }
}
& $ts debug metrics > (Join-Path $Out 'ts_metrics_end.txt') 2>&1
netstat -s > (Join-Path $Out 'netstat_end.txt') 2>&1
Set-Content -LiteralPath (Join-Path $Out 'done.txt') -Value ((Get-Date).ToUniversalTime().ToString('s'))
'@ | Set-Content -LiteralPath $script -Encoding UTF8

# Start through local WMI so the monitor does not inherit Jenkins' handles and outlives this build.
$ps = Join-Path $PSHOME 'powershell.exe'
$cmd = '"{0}" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File "{1}" -Out "{2}" -Limit {3}' -f $ps, $script, $out, $env:LIMIT_SEC
$started = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{CommandLine=$cmd; CurrentDirectory=$out}
if ($started.ReturnValue -ne 0) { throw ('Win32_Process.Create returned ' + $started.ReturnValue) }
$clock = [System.Diagnostics.Stopwatch]::StartNew()
while (-not (Test-Path -LiteralPath (Join-Path $out 'mon.csv'))) {
    if (-not (Get-Process -Id $started.ProcessId -ErrorAction SilentlyContinue)) { throw ('Monitor exited early; inspect ' + $out) }
    if ($clock.Elapsed.TotalSeconds -gt 30) { throw ('Monitor did not start within 30 seconds; inspect ' + $out) }
    Start-Sleep -Milliseconds 500
}
Write-Output ($env:MONITOR_NODE + ' monitor started: PID=' + $started.ProcessId + ' out=' + $out)
'''
                        }
                    } else {
                        timeout(time: 3, unit: 'MINUTES') {
                            powershell '''
$ErrorActionPreference = 'Stop'
$out = Join-Path $env:WORKSPACE ('netmon/' + $env:RUN_ID + '/' + $env:MONITOR_NODE)
if (-not (Test-Path -LiteralPath $out)) { throw "No monitor folder: $out" }
New-Item -Path (Join-Path $out 'stop.request') -ItemType File -Force | Out-Null
$clock = [System.Diagnostics.Stopwatch]::StartNew()
# 표본 하나(3초)와 마지막 카운터 기록(netstat -s는 수십 초 걸릴 수 있다)을 기다린다.
while (-not (Test-Path -LiteralPath (Join-Path $out 'done.txt')) -and $clock.Elapsed.TotalSeconds -lt 120) { Start-Sleep -Seconds 1 }
if (-not (Test-Path -LiteralPath (Join-Path $out 'done.txt'))) { Write-Warning 'Monitor did not finish within 120 seconds; archiving what exists.' }
$rows = @(Get-Content -LiteralPath (Join-Path $out 'mon.csv')).Count - 1
Write-Output ($env:MONITOR_NODE + ' monitor stopped: samples=' + $rows)
'''
                            archiveArtifacts artifacts: "netmon/${params.RUN_ID}/${shortName}/*", excludes: '**/*.ps1,**/stop.request',
                                fingerprint: false
                        }
                    }
                }
            }
        }
    }
    stage("${params.ACTION} Network Monitor") {
        parallel runs
    }
} catch (org.jenkinsci.plugins.workflow.steps.FlowInterruptedException interrupted) {
    throw interrupted
} catch (Exception failure) {
    notifySlack('NETWORK MONITOR FAILED', 'danger')
    throw failure
}
