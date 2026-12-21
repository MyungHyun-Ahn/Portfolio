using TestManager.Core.Judging;
using TestManager.Core.Model;
using TestManager.Core.Sources;
using TestManager.Core.Storage;

namespace TestManager.Core.Collecting;

// 서버 로그에서 센 Error·Warning 수와 이벤트(event=...)별 횟수.
public sealed record ServerLogSummary(int Errors, int Warnings, IReadOnlyDictionary<string, int> Events);

// 실행 하나의 원본을 모은 것. 기존 결과 변환(Import)과 Jenkins 실행 뒤 수집이 같은 입력을 만든다.
public sealed class RunInputs
{
    public required RunDocument Run { get; init; }
    // 서버 TLS 프로파일러 CSV 전체(구간별 행).
    public required ProfileTable Profile { get; init; }
    public required ServerLogSummary Log { get; init; }
    public required RunSummaryReader Dummy { get; init; }
    // 더미 종료 뒤 확인한 남은 세션 수. 확인하지 않았으면 null.
    public int? RemainingSessions { get; init; }
    // 노드 이름(game, build, dummy) → 네트워크 모니터 CSV.
    public IReadOnlyDictionary<string, MonitorCsv> Monitors { get; init; } = new Dictionary<string, MonitorCsv>();
    public PrometheusClient? Prometheus { get; init; }
    // game-server WPR 분석(xperf 호출 스택). 받지 않았으면 null.
    public WprStackReport? Wpr { get; init; }
    // 노드 이름 → 패킷 캡처 요약.
    public IReadOnlyDictionary<string, PacketCaptureStats> Captures { get; init; } = new Dictionary<string, PacketCaptureStats>();
}

// 원본에서 run.json의 지표·시계열·판정을 만든다.
public static class RunCollector
{
    private const string ProfilerSource = "profiler";
    private const string PrometheusSource = "prometheus";
    private const string MonitorSource = "monitor";
    private const string LogSource = "log";
    private const string WprSource = "wpr";
    private const string CaptureSource = "capture";

    // WPR에서 지표로 뽑을 함수(이름에 들어 있는 글자). 나머지 함수는 wpr_functions.csv에만 남는다.
    private static readonly (string Key, string Pattern)[] s_wprFunctions =
    [
        ("iocp_worker", "ServerNetworkLib::CServer::WorkerThread"),
        ("contents_worker", "ContentsRuntimeLib::CContentsRuntime::runWorker"),
        ("map_update", "GameServer::Map::CMap::OnUpdate"),
        ("move_player_sector", "GameServer::Map::CMap::movePlayerSector"),
        ("send_to_view", "GameServer::Map::CMap::SendToPlayersInView"),
        ("send_to_players", "GameServer::CGameServer::SendPacketToPlayers"),
        ("send_packet", "Game::CServerPacketSender::sendPacket"),
        // xperf 보고서는 템플릿 인자를 줄여 쓴다. 송신 큐 노드 풀(SQueueNode<CSerializableBuffer*>, 256, 4, 1)이 이 이름으로 나온다.
        ("send_queue_node_alloc", "MHLib::memory::CTlsMemoryPool,256,4,1>::alloc"),
        ("post_send", "ServerNetworkLib::CSession::PostSend"),
    ];
    private const string Job = "{job=\"game_server\"}";

    public static async Task<RunDocument> CollectAsync(RunInputs inputs, RunStore store, CancellationToken cancellationToken = default)
    {
        RunDocument run = inputs.Run;
        run.Scalars.Clear();
        run.Series.Clear();
        Directory.CreateDirectory(store.GetRunDirectory(run.ScenarioId, run.RunId));

        AddProfile(run, store, inputs.Profile);
        AddLog(run, inputs.Log);
        if (inputs.RemainingSessions is int remaining)
        {
            run.SetScalar("server.sessions.remaining_after_stop", remaining, "count", "linger");
        }

        inputs.Dummy.AddScalars(run);
        inputs.Dummy.AddSeries(run, store);
        foreach ((string node, MonitorCsv monitor) in inputs.Monitors)
        {
            AddMonitor(run, store, node, monitor);
        }

        if (inputs.Wpr is not null)
        {
            AddWpr(run, store, inputs.Wpr);
        }

        foreach ((string node, PacketCaptureStats capture) in inputs.Captures)
        {
            AddCapture(run, node, capture);
        }

        if (inputs.Prometheus is not null)
        {
            await AddPrometheusAsync(run, store, inputs.Prometheus, cancellationToken);
        }

        run.Verdict = RunJudge.Judge(run);
        store.SaveRun(run);
        return run;
    }

    private static void AddProfile(RunDocument run, RunStore store, ProfileTable profile)
    {
        // 측정 자리 전체를 실행 폴더에 남긴다(화면의 프로파일러 탭). 아래 지표는 그중 판정과 비교에 쓰는 값이다.
        ProfileFiles.Save(store, run, profile);

        ProfileTable measured = profile.Within(MeasureFrom(run), MeasureTo(run));

        if (ProfileTable.Aggregate(measured.Section("Map.Update")) is SectionStats mapUpdate)
        {
            run.SetScalar("server.map_update.mean_ms", mapUpdate.MeanUs / 1000, "ms", ProfilerSource);
            run.SetScalar("server.map_update.max_ms", mapUpdate.MaxUs / 1000, "ms", ProfilerSource);
            run.SetScalar("server.map_update.over_50ms", mapUpdate.Over50Ms, "count", ProfilerSource);
        }

        if (ProfileTable.Aggregate(measured.Section("Contents.FrameDelay")) is SectionStats frameDelay)
        {
            run.SetScalar("server.frame_delay.mean_ms", frameDelay.MeanUs / 1000, "ms", ProfilerSource);
            run.SetScalar("server.frame_delay.max_ms", frameDelay.MaxUs / 1000, "ms", ProfilerSource);
            run.SetScalar("server.frame_delay.over_50ms", frameDelay.Over50Ms, "count", ProfilerSource);
        }

        if (ProfileTable.Aggregate(measured.Section("Map.FlushSend")) is SectionStats flushSend)
        {
            run.SetScalar("server.flush_send.max_ms", flushSend.MaxUs / 1000, "ms", ProfilerSource);
        }

        var busy = measured.MaxWorkerBusyPerInterval("Map.Update").ToList();
        if (busy.Count != 0)
        {
            run.SetScalar("server.worker_busy.max_pct", busy.Max(point => point.BusyPercent), "%", ProfilerSource);
        }

        // 패킷 핸들러는 실행 전체(접속 구간 포함)로 합친다. 261218 문서의 패킷 핸들러 표와 같은 기준이다.
        foreach (string section in profile.SectionNames().Where(name => name.StartsWith("Req", StringComparison.Ordinal)))
        {
            if (ProfileTable.Aggregate(profile.Section(section)) is not SectionStats packet)
            {
                continue;
            }

            string prefix = "server.packet." + section;
            run.SetScalar(prefix + ".count", packet.Count, "count", ProfilerSource);
            run.SetScalar(prefix + ".mean_us", packet.MeanUs, "us", ProfilerSource);
            run.SetScalar(prefix + ".p99_us", packet.P99UpperUs, "us", ProfilerSource);
            run.SetScalar(prefix + ".max_us", packet.MaxUs, "us", ProfilerSource);
            run.SetScalar(prefix + ".over_5ms", packet.Over5Ms, "count", ProfilerSource);
        }

        // 분 단위 시계열(구간 시작 기준). 실행 전체를 남긴다.
        SaveSeries(run, store, "server.map_update.mean_ms", "ms", ProfilerSource,
            profile.Section("Map.Update").Where(row => row.Count > 0)
                .Select(row => Point(run, row.IntervalStartUtc, row.TotalUs / row.Count / 1000)));
        SaveSeries(run, store, "server.map_update.max_ms", "ms", ProfilerSource,
            profile.Section("Map.Update").Select(row => Point(run, row.IntervalStartUtc, row.MaxUs / 1000)));
        SaveSeries(run, store, "server.frame_delay.max_ms", "ms", ProfilerSource,
            profile.Section("Contents.FrameDelay").Select(row => Point(run, row.IntervalStartUtc, row.MaxUs / 1000)));
        SaveSeries(run, store, "server.worker_busy.max_pct", "%", ProfilerSource,
            profile.MaxWorkerBusyPerInterval("Map.Update").Select(point => Point(run, point.IntervalStartUtc, point.BusyPercent)));
    }

    private static void AddLog(RunDocument run, ServerLogSummary log)
    {
        run.SetScalar("server.log.error", log.Errors, "count", LogSource);
        run.SetScalar("server.log.warning", log.Warnings, "count", LogSource);
        foreach ((string name, int count) in log.Events)
        {
            run.SetScalar("server.log." + name, count, "count", LogSource);
        }
    }

    private static void AddMonitor(RunDocument run, RunStore store, string node, MonitorCsv monitor)
    {
        string prefix = "network." + node;
        // 드롭 열은 표본 사이(약 3초)의 증가량이라 초당 값으로 바꾼다.
        var drops = PerSecond(monitor.Column("ts_tx_disc"));
        var columns = new (string Key, string Unit, IReadOnlyList<(DateTimeOffset, double)> Points)[]
        {
            (prefix + ".ts_sent_mb_per_s", "MB/s", monitor.Column("ts_sent_MBs")),
            (prefix + ".ts_recv_mb_per_s", "MB/s", monitor.Column("ts_recv_MBs")),
            (prefix + ".ts_tx_drop_per_s", "count/s", drops),
            (prefix + ".tcp_retrans_per_s", "count/s", monitor.Column("retrans_s")),
        };

        foreach ((string key, string unit, var points) in columns)
        {
            if (points.Count == 0)
            {
                continue;
            }

            SaveSeries(run, store, key, unit, MonitorSource, points.Select(point => Point(run, point.Item1, point.Item2)));
            List<double> measured = InWindow(run, points);
            if (measured.Count != 0)
            {
                run.SetScalar(key + ".avg", measured.Average(), unit, MonitorSource);
                run.SetScalar(key + ".max", measured.Max(), unit, MonitorSource);
            }
        }

        foreach (string column in new[] { "rx_disc", "tx_disc" })
        {
            List<double> measured = InWindow(run, monitor.Column(column));
            if (measured.Count != 0)
            {
                run.SetScalar(prefix + ".nic_" + column + ".total", measured.Sum(), "count", MonitorSource);
            }
        }
    }

    private static void AddWpr(RunDocument run, RunStore store, WprStackReport report)
    {
        WprFiles.Save(store, run, report);
        run.SetScalar("wpr.samples", report.ProcessHits, "count", WprSource);
        foreach ((string key, string pattern) in s_wprFunctions)
        {
            if (report.Find(pattern) is WprFunction function)
            {
                run.SetScalar($"wpr.{key}.incl_pct", report.Percent(function.InclusiveHits), "%", WprSource);
                run.SetScalar($"wpr.{key}.self_pct", report.Percent(function.SelfHits), "%", WprSource);
            }
        }
    }

    // 캡처 구간의 초당 값과 캡처 드롭 수. 캡처된 패킷이 없으면(구간 0초) 드롭 수만 남긴다.
    private static void AddCapture(RunDocument run, string node, PacketCaptureStats capture)
    {
        string prefix = "capture." + node;
        run.SetScalar(prefix + ".dropped", capture.Dropped, "count", CaptureSource);
        if (capture.Seconds <= 0)
        {
            return;
        }

        foreach ((string direction, PacketDirection values) in new[] { ("down", capture.Down), ("up", capture.Up) })
        {
            string key = prefix + "." + direction;
            run.SetScalar(key + ".frames_per_s", values.Frames / capture.Seconds, "count/s", CaptureSource);
            run.SetScalar(key + ".mb_per_s", values.Bytes / capture.Seconds / 1e6, "MB/s", CaptureSource);
            run.SetScalar(key + ".retrans_per_s", values.Retransmissions / capture.Seconds, "count/s", CaptureSource);
            run.SetScalar(key + ".lost_segment_per_s", values.LostSegments / capture.Seconds, "count/s", CaptureSource);
            run.SetScalar(key + ".dup_ack_per_s", values.DuplicateAcks / capture.Seconds, "count/s", CaptureSource);
        }
    }

    private static async Task AddPrometheusAsync(RunDocument run, RunStore store, PrometheusClient prometheus,
        CancellationToken cancellationToken)
    {
        DateTimeOffset from = run.Window.StartUtc;
        DateTimeOffset to = run.Window.EndUtc;
        TimeSpan step = to - from <= TimeSpan.FromHours(2) ? TimeSpan.FromSeconds(15) : TimeSpan.FromSeconds(60);
        string monster = "{job=\"game_server\",type=\"monster\"}";

        var queries = new (string Key, string Unit, string Expression)[]
        {
            ("server.sessions", "count", $"sum(net_sessions{Job})"),
            ("server.sent_packets_per_s", "pkt/s", $"sum(net_sent_packets_per_second{Job})"),
            ("server.nic_sent_mb_per_s", "MB/s", $"sum(host_nic_sent_bytes_per_second{Job})/1e6"),
            ("server.nic_received_mb_per_s", "MB/s", $"sum(host_nic_received_bytes_per_second{Job})/1e6"),
            ("server.nic_mb_per_s", "MB/s", $"sum(host_nic_total_bytes_per_second{Job})/1e6"),
            ("server.tcp_retrans_per_s", "count/s", $"sum(host_tcpv4_retransmitted_segments_per_second{Job})"),
            ("server.private_mb", "MB", $"sum(process_private_bytes{Job})/1e6"),
            ("server.process_cpu_pct", "%", $"sum(process_cpu_usage_ratio{Job})*100"),
            ("server.monsters_alive", "count", $"sum(game_objects_created_total{monster}) - sum(game_objects_destroyed_total{monster})"),
            ("server.monster_kills_per_h", "count/h", $"sum(rate(game_objects_destroyed_total{monster}[1m]))*3600"),
        };

        foreach ((string key, string unit, string expression) in queries)
        {
            var points = await prometheus.QueryRangeAsync(expression, from, to, step, cancellationToken);
            if (points.Count == 0)
            {
                continue;
            }

            SaveSeries(run, store, key, unit, PrometheusSource, points.Select(point => Point(run, point.TimeUtc, point.Value)));
            // 스칼라는 집계 구간에서 15초 간격으로 다시 구한다(시계열의 간격과 무관하게 같은 값이 나오게).
            foreach (string function in new[] { "avg", "max" })
            {
                if (await prometheus.AggregateOverTimeAsync(function, expression, MeasureFrom(run), MeasureTo(run), cancellationToken)
                    is double value)
                {
                    run.SetScalar(key + "." + function, value, unit, PrometheusSource);
                }
            }

            List<double> measured = InWindow(run, points);
            if (measured.Count == 0)
            {
                continue;
            }

            // 장시간 실행은 처음과 마지막 1시간을 비교한다(메모리가 계속 늘지 않는지).
            if (MeasureTo(run) - MeasureFrom(run) >= TimeSpan.FromHours(2))
            {
                DateTimeOffset firstHourEnd = MeasureFrom(run).AddHours(1);
                DateTimeOffset lastHourStart = MeasureTo(run).AddHours(-1);
                run.SetScalar(key + ".first_hour_avg",
                    points.Where(point => point.TimeUtc >= MeasureFrom(run) && point.TimeUtc <= firstHourEnd).Average(point => point.Value),
                    unit, PrometheusSource);
                run.SetScalar(key + ".last_hour_avg",
                    points.Where(point => point.TimeUtc >= lastHourStart && point.TimeUtc <= MeasureTo(run)).Average(point => point.Value),
                    unit, PrometheusSource);
            }
        }
    }

    private static DateTimeOffset MeasureFrom(RunDocument run) => run.Window.StartUtc.AddSeconds(run.Window.MeasureFromSeconds);

    private static DateTimeOffset MeasureTo(RunDocument run) => run.Window.StartUtc.AddSeconds(run.Window.MeasureToSeconds);

    private static List<double> InWindow(RunDocument run, IEnumerable<(DateTimeOffset TimeUtc, double Value)> points)
    {
        DateTimeOffset from = MeasureFrom(run);
        DateTimeOffset to = MeasureTo(run);
        return points.Where(point => point.TimeUtc >= from && point.TimeUtc <= to).Select(point => point.Value).ToList();
    }

    private static List<(DateTimeOffset, double)> PerSecond(IReadOnlyList<(DateTimeOffset TimeUtc, double Value)> deltas)
    {
        var result = new List<(DateTimeOffset, double)>();
        for (int i = 1; i < deltas.Count; ++i)
        {
            double seconds = (deltas[i].TimeUtc - deltas[i - 1].TimeUtc).TotalSeconds;
            if (seconds > 0)
            {
                result.Add((deltas[i].TimeUtc, deltas[i].Value / seconds));
            }
        }

        return result;
    }

    private static SeriesPoint Point(RunDocument run, DateTimeOffset timeUtc, double value)
    {
        return new SeriesPoint((int)Math.Round((timeUtc - run.Window.StartUtc).TotalSeconds), value);
    }

    private static void SaveSeries(RunDocument run, RunStore store, string key, string unit, string source,
        IEnumerable<SeriesPoint> points)
    {
        List<SeriesPoint> list = points.OrderBy(point => point.TimeSeconds).ToList();
        if (list.Count == 0)
        {
            return;
        }

        string file = store.SaveSeries(run.ScenarioId, run.RunId, key, list);
        run.Series.Add(new SeriesRef { Key = key, Unit = unit, Source = source, File = file });
    }
}
