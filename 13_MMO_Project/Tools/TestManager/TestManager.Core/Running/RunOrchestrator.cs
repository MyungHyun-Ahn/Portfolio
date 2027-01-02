using System.Globalization;
using TestManager.Core.Collecting;
using TestManager.Core.Jenkins;
using TestManager.Core.Model;
using TestManager.Core.Sources;
using TestManager.Core.Storage;

namespace TestManager.Core.Running;

// 시나리오 하나를 Jenkins로 실행하고 결과를 수집한다(Docs/Plan/Common/003 6.2절). 게임 서버가 한 대라 한 번에 한 실행만 돈다.
// 진행 상태는 실행 폴더의 progress.json에 쓴다. 화면은 Changed 이벤트를 받아 Current를 다시 그린다.
public sealed class RunOrchestrator
{
    private const string StopServerJob = "Stop_GameServer";
    private const string RunServerJob = "Run_GameServer";
    private const string SingleMode = "single";
    private const string SessionsQuery = "sum(net_sessions{job=\"game_server\"})";
    private static readonly TimeSpan s_lingerPoll = TimeSpan.FromSeconds(10);
    private static readonly Dictionary<string, string> s_noParameters = [];

    private readonly JenkinsClient m_jenkins;
    private readonly PrometheusClient m_prometheus;
    private readonly RunStore m_store;
    private readonly RunSettings m_settings;
    private readonly Lock m_lock = new();
    private RunProgress? m_current;
    private CancellationTokenSource? m_cancel;

    public RunOrchestrator(JenkinsClient jenkins, PrometheusClient prometheus, RunStore store, RunSettings settings)
    {
        m_jenkins = jenkins;
        m_prometheus = prometheus;
        m_store = store;
        m_settings = settings;
        MarkInterrupted();
    }

    public event Action? Changed;

    // 진행 중이거나 마지막으로 끝난 실행. 시작한 적이 없으면 null.
    public RunProgress? Current => m_current;

    public JenkinsClient Jenkins => m_jenkins;

    public RunSettings Settings => m_settings;

    // 접속 시간: 노드마다 인원 / (100 ms당 접속 수) × 100 ms를 초로 올림.
    public int GetRampSeconds(RunConditions conditions)
    {
        int nodePlayers = (conditions.Players + m_settings.DummyNodeCount - 1) / m_settings.DummyNodeCount;
        return (nodePlayers * 100 / m_settings.ConnectAttemptsPerInterval + 999) / 1000;
    }

    // 더미 실행 시간. 집계 구간(접속 완료 1분 뒤 ~ 종료 5초 전)이 유지 시간과 같아지게 앞뒤를 더한다.
    public int GetDurationSeconds(RunConditions conditions) => GetRampSeconds(conditions) + 60 + conditions.HoldSeconds + 5;

    // 실행을 시작한다. 진행 중인 실행이 있으면 예외.
    public RunProgress Start(ScenarioDocument scenario, string name, bool useNetworkMonitor, bool useWpr, bool usePacketCapture)
    {
        lock (m_lock)
        {
            if (m_current is { IsFinished: false })
            {
                throw new InvalidOperationException($"다른 실행이 진행 중이다: {m_current.ScenarioId}/{m_current.RunId}");
            }

            DateTimeOffset now = DateTimeOffset.UtcNow;
            var progress = new RunProgress
            {
                ScenarioId = scenario.ScenarioId,
                RunId = now.ToString("yyyyMMdd-HHmm", CultureInfo.InvariantCulture),
                Name = name,
                UseNetworkMonitor = useNetworkMonitor,
                UseWpr = useWpr,
                UsePacketCapture = usePacketCapture,
                Stage = RunStage.StopPreviousServer,
                CreatedUtc = now,
                RampSeconds = GetRampSeconds(scenario.Conditions),
                DurationSeconds = GetDurationSeconds(scenario.Conditions),
            };
            Save(progress);
            m_current = progress;
            m_cancel = new CancellationTokenSource();
            CancellationToken token = m_cancel.Token;
            _ = Task.Run(() => RunAsync(scenario, progress, token));
            return progress;
        }
    }

    public void Cancel()
    {
        m_cancel?.Cancel();
    }

    // 끝난 실행을 Jenkins 아티팩트에서 다시 수집한다(수집 단계에서 실패했거나 수집기를 고친 뒤).
    public async Task RecollectAsync(string scenarioId, string runId, CancellationToken cancellationToken)
    {
        RunProgress progress = m_store.LoadProgress(scenarioId, runId)
            ?? throw new FileNotFoundException($"No progress for {scenarioId}/{runId}");
        lock (m_lock)
        {
            if (m_current is { IsFinished: false })
            {
                throw new InvalidOperationException($"다른 실행이 진행 중이다: {m_current.ScenarioId}/{m_current.RunId}");
            }

            m_current = progress;
        }

        ScenarioDocument scenario = m_store.LoadScenarios().Single(item => item.ScenarioId == scenarioId);
        await CollectAsync(scenario, progress, cancellationToken);
        progress.Error = null;
        Step(progress, RunStage.Done);
    }

    private async Task RunAsync(ScenarioDocument scenario, RunProgress progress, CancellationToken cancellationToken)
    {
        try
        {
            await m_jenkins.RunAsync(StopServerJob, s_noParameters, cancellationToken);

            Step(progress, RunStage.StartServer);
            progress.ServerBuild = await m_jenkins.StartAsync(RunServerJob, ServerParameters(scenario.Conditions), cancellationToken);
            await WaitSuccessAsync(RunServerJob, progress.ServerBuild, progress, cancellationToken);

            if (progress.UseNetworkMonitor)
            {
                Step(progress, RunStage.StartMonitor);
                progress.MonitorStartBuild = await m_jenkins.StartAsync(JenkinsArtifacts.MonitorJob, MonitorParameters(progress, "Start"),
                    cancellationToken);
                await WaitSuccessAsync(JenkinsArtifacts.MonitorJob, progress.MonitorStartBuild, progress, cancellationToken);
            }

            if (UsesCapture(progress))
            {
                Step(progress, RunStage.StartCapture);
                progress.CaptureStartBuild = await m_jenkins.StartAsync(JenkinsArtifacts.CaptureJob, CaptureParameters(progress, "Start"),
                    cancellationToken);
                await WaitSuccessAsync(JenkinsArtifacts.CaptureJob, progress.CaptureStartBuild, progress, cancellationToken);
            }

            Step(progress, RunStage.RunDummy);
            progress.DummyStartUtc = DateTimeOffset.UtcNow;
            progress.DummyBuild = await m_jenkins.StartAsync(JenkinsArtifacts.DummyJob, DummyParameters(scenario.Conditions, progress),
                cancellationToken);
            Save(progress);
            // 더미 실패(품질 실패 등)는 결과로 남기고 판정에 맡긴다. 중단만 실패로 본다.
            JenkinsBuild dummy = await m_jenkins.WaitAsync(JenkinsArtifacts.DummyJob, progress.DummyBuild,
                () => UpdateSessionsAsync(progress, cancellationToken), cancellationToken);
            if (dummy.Result == "ABORTED")
            {
                throw new InvalidOperationException($"{JenkinsArtifacts.DummyJob} #{dummy.Number} was aborted.");
            }

            progress.DummyEndUtc = DateTimeOffset.UtcNow;

            Step(progress, RunStage.Linger);
            for (int seconds = 0; seconds < m_settings.LingerSeconds; seconds += (int)s_lingerPoll.TotalSeconds)
            {
                await Task.Delay(s_lingerPoll, cancellationToken);
                await UpdateSessionsAsync(progress, cancellationToken);
            }

            progress.RemainingSessions = progress.Sessions;

            Step(progress, RunStage.CollectServer);
            progress.CollectBuild = await m_jenkins.StartAsync(JenkinsArtifacts.CollectJob,
                new Dictionary<string, string> { ["SERVER_BUILD"] = Text(progress.ServerBuild) }, cancellationToken);
            await WaitSuccessAsync(JenkinsArtifacts.CollectJob, progress.CollectBuild, progress, cancellationToken);

            if (progress.UseNetworkMonitor)
            {
                Step(progress, RunStage.StopMonitor);
                await StopMonitorAsync(progress, cancellationToken);
            }

            Step(progress, RunStage.StopServer);
            await m_jenkins.RunAsync(StopServerJob, s_noParameters, cancellationToken);

            if (UsesCapture(progress))
            {
                // 서버를 끈 뒤에 분석한다(xperf가 game-server의 CPU를 쓴다).
                Step(progress, RunStage.AnalyzeCapture);
                progress.CaptureAnalyzeBuild = await m_jenkins.StartAsync(JenkinsArtifacts.CaptureJob,
                    CaptureParameters(progress, "Analyze"), cancellationToken);
                await WaitSuccessAsync(JenkinsArtifacts.CaptureJob, progress.CaptureAnalyzeBuild, progress, cancellationToken);
            }

            Step(progress, RunStage.Collect);
            await CollectAsync(scenario, progress, cancellationToken);
            Step(progress, RunStage.Done);
        }
        catch (Exception exception)
        {
            RunStage failedStage = progress.Stage;
            progress.Error = $"{failedStage}: {exception.Message}";
            await CleanUpAsync(progress, failedStage);
            Step(progress, cancellationToken.IsCancellationRequested ? RunStage.Canceled : RunStage.Failed);
        }
    }

    // 실패하거나 중단하면 더미를 멈추고 모니터와 서버를 끈다. 정리 중 실패는 오류 문구에 덧붙인다.
    private async Task CleanUpAsync(RunProgress progress, RunStage failedStage)
    {
        var cleanups = new List<(string Name, Func<Task> Action)>();
        if (failedStage == RunStage.RunDummy && progress.DummyBuild != 0)
        {
            cleanups.Add(("abort dummy",
                () => m_jenkins.AbortAsync(JenkinsArtifacts.DummyJob, progress.DummyBuild, CancellationToken.None)));
        }

        if (progress.MonitorStartBuild != 0 && progress.MonitorStopBuild == 0)
        {
            cleanups.Add(("stop monitor", () => StopMonitorAsync(progress, CancellationToken.None)));
        }

        if (progress.ServerBuild != 0 && failedStage <= RunStage.StopServer)
        {
            cleanups.Add(("stop server", () => m_jenkins.RunAsync(StopServerJob, s_noParameters, CancellationToken.None)));
        }

        foreach ((string name, Func<Task> action) in cleanups)
        {
            try
            {
                await action();
            }
            catch (Exception exception)
            {
                progress.Error += $" | {name} failed: {exception.Message}";
            }
        }
    }

    private async Task StopMonitorAsync(RunProgress progress, CancellationToken cancellationToken)
    {
        progress.MonitorStopBuild = await m_jenkins.StartAsync(JenkinsArtifacts.MonitorJob, MonitorParameters(progress, "Stop"),
            cancellationToken);
        await WaitSuccessAsync(JenkinsArtifacts.MonitorJob, progress.MonitorStopBuild, progress, cancellationToken);
    }

    private async Task CollectAsync(ScenarioDocument scenario, RunProgress progress, CancellationToken cancellationToken)
    {
        DateTimeOffset start = progress.DummyStartUtc ?? throw new InvalidOperationException("The dummy run has not started.");
        DateTimeOffset end = progress.DummyEndUtc ?? throw new InvalidOperationException("The dummy run has not finished.");
        RunDocument run = m_store.LoadRun(progress.ScenarioId, progress.RunId) ?? new RunDocument
        {
            RunId = progress.RunId,
            Name = progress.Name,
            ScenarioId = progress.ScenarioId,
        };
        run.Jenkins = new RunJenkins { Server = progress.ServerBuild, Dummy = progress.DummyBuild };
        run.Conditions = scenario.Conditions;
        run.Window = new RunWindow
        {
            StartUtc = start,
            EndUtc = end,
            RampSeconds = progress.RampSeconds,
            MeasureFromSeconds = progress.RampSeconds + 60,
            MeasureToSeconds = Math.Min(progress.DurationSeconds, (int)(end - start).TotalSeconds) - 5,
        };

        // 더미가 측정 구간 시작 전에 끝나면 모을 값이 없다. Prometheus 조회 오류 대신 사유를 남긴다.
        if (run.Window.MeasureToSeconds <= run.Window.MeasureFromSeconds)
        {
            throw new InvalidOperationException($"The dummy run ended at {(int)(end - start).TotalSeconds} s, "
                + $"before the measurement window started at {run.Window.MeasureFromSeconds} s.");
        }

        // 원본(.etl, .pcapng)은 각 노드에 남는다. 위치만 적어 둔다.
        run.Artifacts.Clear();
        string folder = "C:/TestRuns/" + NodeRunId(progress);
        if (progress.UseWpr)
        {
            run.Artifacts.Add(new RunArtifact { Kind = "wpr", Path = $"game-server {folder}/game.etl" });
        }

        if (progress.UsePacketCapture)
        {
            foreach ((string node, string host) in new[] { ("game", "game-server"), ("build", "build-server"), ("dummy", "dummy-server") })
            {
                run.Artifacts.Add(new RunArtifact { Kind = "pcap", Path = $"{host} {folder}/{node}.pcapng" });
            }
        }

        RunInputs inputs = await JenkinsArtifacts.LoadAsync(m_jenkins, m_prometheus, progress, run, cancellationToken);
        await RunCollector.CollectAsync(inputs, m_store, cancellationToken);
    }

    private async Task WaitSuccessAsync(string job, int number, RunProgress progress, CancellationToken cancellationToken)
    {
        Save(progress);
        JenkinsBuild build = await m_jenkins.WaitAsync(job, number, null, cancellationToken);
        if (build.Result != "SUCCESS")
        {
            throw new InvalidOperationException($"{job} #{number} finished with {build.Result}.");
        }
    }

    private async Task UpdateSessionsAsync(RunProgress progress, CancellationToken cancellationToken)
    {
        double? sessions = await m_prometheus.QueryAsync(SessionsQuery, cancellationToken);
        progress.Sessions = sessions is double value ? (int)value : null;
        Save(progress);
    }

    private void Step(RunProgress progress, RunStage stage)
    {
        progress.Stage = stage;
        Save(progress);
    }

    private void Save(RunProgress progress)
    {
        progress.UpdatedUtc = DateTimeOffset.UtcNow;
        m_store.SaveProgress(progress);
        Changed?.Invoke();
    }

    // 컨테이너가 실행 도중 다시 시작되면 그 실행은 이어 갈 수 없다. 실패로 표시해 두고 서버는 사람이 확인해 끈다.
    // 마지막 실행은 진행 표시줄에 다시 보여 준다.
    private void MarkInterrupted()
    {
        IReadOnlyList<RunProgress> all = m_store.LoadAllProgress();
        foreach (RunProgress progress in all.Where(progress => !progress.IsFinished))
        {
            progress.Error = $"{progress.Stage}: TestManager가 실행 중에 다시 시작됐다. 게임 서버가 켜져 있으면 Stop_GameServer로 끈다.";
            progress.Stage = RunStage.Failed;
            Save(progress);
        }

        m_current = all.MaxBy(progress => progress.CreatedUtc);
    }

    private Dictionary<string, string> ServerParameters(RunConditions conditions)
    {
        return new Dictionary<string, string>
        {
            ["IP"] = m_settings.ServerIp,
            ["PORT"] = Text(m_settings.ServerPort),
            ["MAX_SESSION_COUNT"] = Text(m_settings.MaxSessionCount),
            ["IOCP_WORKER_COUNT"] = Text(conditions.IocpWorkers),
            ["IOCP_CONCURRENCY"] = Text(conditions.IocpWorkers),
            ["CONTENTS_WORKER_COUNT"] = Text(conditions.ContentsWorkers),
            ["CONTENTS_FPS"] = Text(conditions.ContentsFps),
            ["SECTOR_VIEW_RADIUS"] = Text(m_settings.SectorViewRadius),
            ["PROFILE_INTERVAL_SEC"] = Text(m_settings.ProfileIntervalSeconds),
            ["METRICS_PORT"] = Text(m_settings.MetricsPort),
            ["METRICS_BIND_ADDRESS"] = m_settings.ServerIp,
            ["FIELD_MAX_USER_COUNT"] = Text(conditions.FieldCapacity),
            ["MONSTERS_PER_MAP"] = Text(conditions.MonstersPerMap),
        };
    }

    private Dictionary<string, string> DummyParameters(RunConditions conditions, RunProgress progress)
    {
        return new Dictionary<string, string>
        {
            ["IP"] = m_settings.ServerIp,
            ["PORT"] = Text(m_settings.ServerPort),
            ["CLIENT_COUNT"] = Text(conditions.Players),
            ["ACCOUNT_BASE"] = "1",
            ["RUN_DURATION_MS"] = Text(progress.DurationSeconds * 1000),
            ["WORKER_COUNT"] = Text(m_settings.DummyWorkerCount),
            ["APP_WORKER_COUNT"] = Text(m_settings.DummyAppWorkerCount),
            ["CONNECT_ATTEMPTS_PER_INTERVAL"] = Text(m_settings.ConnectAttemptsPerInterval),
            ["OBSERVER_DRIFT_CHECK"] = "1",
            ["AREA_RADIUS_CM"] = "0",
            // 조건의 재접속 수는 두 노드 합이고 잡 매개변수는 노드마다다.
            ["DISCONNECT_COUNT_PER_INTERVAL"] = Text(conditions.ReconnectPerSecond / m_settings.DummyNodeCount),
            ["DISCONNECT_MODE"] = conditions.ReconnectMode.Length != 0 ? conditions.ReconnectMode : "Graceful",
            ["TEST_MODE"] = conditions.TestMode,
            ["BEHAVIOR"] = conditions.Behavior,
            ["MAX_QUEUED_PACKET_COUNT"] = conditions.Mode == SingleMode ? Text(m_settings.SingleMapMaxQueuedPacketCount) : "0",
        };
    }

    private Dictionary<string, string> MonitorParameters(RunProgress progress, string action)
    {
        return new Dictionary<string, string>
        {
            ["ACTION"] = action,
            ["RUN_ID"] = NodeRunId(progress),
            // Stop이 오지 않아도 실행 시간 뒤에는 스스로 끝난다.
            ["LIMIT_SEC"] = Text(progress.DurationSeconds + m_settings.LingerSeconds + 600),
        };
    }

    // WPR은 집계 구간 2/3 지점, 패킷 캡처는 1/3 지점에서 시작한다(서로 겹치지 않게). 지연은 캡처 예약 시점 기준이다.
    private Dictionary<string, string> CaptureParameters(RunProgress progress, string action)
    {
        int from = progress.RampSeconds + 60;
        int span = progress.DurationSeconds - 5 - from;
        return new Dictionary<string, string>
        {
            ["ACTION"] = action,
            ["RUN_ID"] = NodeRunId(progress),
            ["WPR"] = progress.UseWpr ? "1" : "0",
            ["PCAP"] = progress.UsePacketCapture ? "1" : "0",
            ["WPR_DELAY_SEC"] = Text(from + span * 2 / 3 + m_settings.CaptureLeadSeconds),
            ["PCAP_DELAY_SEC"] = Text(from + span / 3 + m_settings.CaptureLeadSeconds),
            ["DURATION_SEC"] = Text(m_settings.CaptureSeconds),
            ["SERVER_BUILD"] = Text(progress.ServerBuild),
            ["SERVER_IP"] = m_settings.ServerIp,
            ["KEEP_RUNS"] = Text(m_settings.CaptureKeepRuns),
        };
    }

    private static bool UsesCapture(RunProgress progress) => progress.UseWpr || progress.UsePacketCapture;

    // 노드 쪽 폴더·모니터 구분 이름(<시나리오>.<실행>).
    private static string NodeRunId(RunProgress progress) => progress.ScenarioId + "." + progress.RunId;

    private static string Text(int value) => value.ToString(CultureInfo.InvariantCulture);
}
