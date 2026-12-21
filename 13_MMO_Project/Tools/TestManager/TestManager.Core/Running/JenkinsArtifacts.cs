using System.Text.Json.Nodes;
using TestManager.Core.Collecting;
using TestManager.Core.Jenkins;
using TestManager.Core.Model;
using TestManager.Core.Sources;

namespace TestManager.Core.Running;

// Jenkins 빌드 아티팩트에서 수집기 입력(RunInputs)을 만든다.
//   Collect_GameServer: collect/version.txt, collect/log_summary.json, collect/profile/Profile_*.csv
//   Run_GameDummy:      dummy-<번호>-<노드>/DummyReports/**/RunSummary.json, dummy-<번호>-<노드>/version.txt
//   Run_NetMonitor(Stop): netmon/<실행 ID>/<game|build|dummy>/mon.csv
//   Run_Capture(Analyze): capture/<game|build|dummy>/pcap_iostat.txt, <노드>_dumpcap.txt, capture/game/wpr_stack.html
public static class JenkinsArtifacts
{
    public const string CollectJob = "Collect_GameServer";
    public const string DummyJob = "Run_GameDummy";
    public const string MonitorJob = "Run_NetMonitor";
    public const string CaptureJob = "Run_Capture";

    private const string ProfilePrefix = "collect/profile/";

    // run의 Window는 미리 채워 둔다(프로파일 시각 맞춤과 모니터 CSV 날짜에 쓴다). Build는 여기서 채운다.
    public static async Task<RunInputs> LoadAsync(JenkinsClient jenkins, PrometheusClient prometheus, RunProgress progress,
        RunDocument run, CancellationToken cancellationToken)
    {
        JenkinsBuild collect = await jenkins.GetBuildAsync(CollectJob, progress.CollectBuild, cancellationToken);
        run.Build.Server = VersionFile.Parse(await jenkins.DownloadArtifactAsync(CollectJob, collect.Number, "collect/version.txt",
            cancellationToken));
        ServerLogSummary log = ParseLogSummary(await jenkins.DownloadArtifactAsync(CollectJob, collect.Number, "collect/log_summary.json",
            cancellationToken));

        string header = "";
        var profileLines = new List<string>();
        foreach (string path in collect.Artifacts.Where(path => path.StartsWith(ProfilePrefix, StringComparison.Ordinal)).Order(
            StringComparer.Ordinal))
        {
            string[] lines = (await jenkins.DownloadArtifactAsync(CollectJob, collect.Number, path, cancellationToken))
                .Replace("\r\n", "\n").Split('\n', StringSplitOptions.RemoveEmptyEntries);
            header = lines[0];
            string fileName = Path.GetFileNameWithoutExtension(path);
            profileLines.AddRange(lines.Skip(1).Select(line => fileName + "," + line));
        }

        if (profileLines.Count == 0)
        {
            throw new InvalidDataException($"{CollectJob} #{collect.Number} has no profile rows.");
        }

        JenkinsBuild dummy = await jenkins.GetBuildAsync(DummyJob, progress.DummyBuild, cancellationToken);
        var summaries = new JsonObject();
        foreach (string path in dummy.Artifacts.Where(path => path.EndsWith("/RunSummary.json", StringComparison.Ordinal)))
        {
            summaries[path[..path.IndexOf('/')]] = JsonNode.Parse(await jenkins.DownloadArtifactAsync(DummyJob, dummy.Number, path,
                cancellationToken));
        }

        string dummyVersion = dummy.Artifacts.FirstOrDefault(path => path.EndsWith("/version.txt", StringComparison.Ordinal))
            ?? throw new InvalidDataException($"{DummyJob} #{dummy.Number} has no version.txt artifact.");
        run.Build.Dummy = VersionFile.Parse(await jenkins.DownloadArtifactAsync(DummyJob, dummy.Number, dummyVersion, cancellationToken));

        var monitors = new Dictionary<string, MonitorCsv>(StringComparer.Ordinal);
        if (progress.MonitorStopBuild != 0)
        {
            JenkinsBuild monitor = await jenkins.GetBuildAsync(MonitorJob, progress.MonitorStopBuild, cancellationToken);
            foreach (string path in monitor.Artifacts.Where(path => path.EndsWith("/mon.csv", StringComparison.Ordinal)))
            {
                // netmon/<실행 ID>/<노드>/mon.csv
                string node = path.Split('/')[2];
                monitors[node] = MonitorCsv.Parse(await jenkins.DownloadArtifactAsync(MonitorJob, monitor.Number, path, cancellationToken),
                    run.Window.StartUtc);
            }
        }

        WprStackReport? wpr = null;
        var captures = new Dictionary<string, PacketCaptureStats>(StringComparer.Ordinal);
        if (progress.CaptureAnalyzeBuild != 0)
        {
            JenkinsBuild capture = await jenkins.GetBuildAsync(CaptureJob, progress.CaptureAnalyzeBuild, cancellationToken);
            if (capture.Artifacts.Contains("capture/game/wpr_stack.html"))
            {
                wpr = WprStackReport.Parse(await jenkins.DownloadArtifactAsync(CaptureJob, capture.Number, "capture/game/wpr_stack.html",
                    cancellationToken));
            }

            foreach (string path in capture.Artifacts.Where(path => path.EndsWith("/pcap_iostat.txt", StringComparison.Ordinal)))
            {
                // capture/<노드>/pcap_iostat.txt
                string node = path.Split('/')[1];
                string ioStat = await jenkins.DownloadArtifactAsync(CaptureJob, capture.Number, path, cancellationToken);
                string dumpcap = await jenkins.DownloadArtifactAsync(CaptureJob, capture.Number, $"capture/{node}/{node}_dumpcap.txt",
                    cancellationToken);
                captures[node] = PacketCaptureStats.Parse(ioStat, dumpcap);
            }
        }

        return new RunInputs
        {
            Run = run,
            Profile = ProfileTable.Parse(header, profileLines, ProfileTable.DetectUtcOffset(profileLines, run.Window.StartUtc)),
            Log = log,
            Dummy = RunSummaryReader.Parse(summaries.ToJsonString()),
            RemainingSessions = progress.RemainingSessions,
            Monitors = monitors,
            Prometheus = prometheus,
            Wpr = wpr,
            Captures = captures,
        };
    }

    // Collect_GameServer의 log_summary.json: { "error": 수, "warning": 수, "events": { 이름: 수 } }
    private static ServerLogSummary ParseLogSummary(string json)
    {
        JsonNode root = JsonNode.Parse(json) ?? throw new InvalidDataException("Empty log_summary.json.");
        Dictionary<string, int> events = root["events"]!.AsObject().ToDictionary(pair => pair.Key, pair => pair.Value!.GetValue<int>(),
            StringComparer.Ordinal);
        return new ServerLogSummary(root["error"]!.GetValue<int>(), root["warning"]!.GetValue<int>(), events);
    }
}
