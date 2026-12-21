using System.Globalization;
using TestManager.Core.Collecting;
using TestManager.Core.Model;
using TestManager.Core.Sources;
using TestManager.Core.Storage;
using TestManager.Import;

// 기존 부하 시험 결과를 TestResults 형식(run.json)으로 바꾼다.
// 사용법: TestManager.Import <manifest.json>
if (args.Length != 1)
{
    Console.Error.WriteLine("Usage: TestManager.Import <manifest.json>");
    return 1;
}

try
{
    ImportManifest manifest = ImportManifest.Load(args[0]);
    var store = new RunStore(manifest.ResultsRoot);
    BuildVersion server = VersionFile.Parse(File.ReadAllText(manifest.ServerVersionFile));
    BuildVersion dummy = VersionFile.Parse(File.ReadAllText(manifest.DummyVersionFile));
    using var http = new HttpClient { BaseAddress = new Uri(manifest.PrometheusUrl), Timeout = TimeSpan.FromSeconds(60) };
    var prometheus = new PrometheusClient(http);

    Dictionary<string, ImportScenario> scenarios = manifest.Scenarios.ToDictionary(scenario => scenario.ScenarioId);
    foreach (ImportScenario scenario in manifest.Scenarios)
    {
        store.SaveScenario(new ScenarioDocument
        {
            ScenarioId = scenario.ScenarioId,
            Name = scenario.Name,
            Conditions = scenario.Conditions,
        });
    }

    foreach (ImportRun item in manifest.Runs)
    {
        LegacyRunFolder legacy = LegacyRunFolder.Load(item.LegacyDirectory);
        TimeSpan offset = legacy.DetectProfileUtcOffset();
        IEnumerable<string> profileLines = legacy.ProfileLines;
        if (item.PacketProfileFile is not null)
        {
            // collect.log에는 패킷 핸들러 행이 없어 따로 받은 파일의 Req 행을 더한다.
            profileLines = profileLines.Where(line => !line.Split(',', 3)[2].StartsWith("Req", StringComparison.Ordinal))
                .Concat(legacy.ReadPacketProfileLines(item.PacketProfileFile));
        }

        var run = new RunDocument
        {
            RunId = legacy.StartUtc.ToString("yyyyMMdd-HHmm", CultureInfo.InvariantCulture) + "-" + item.Slug,
            Name = item.Name,
            ScenarioId = item.ScenarioId,
            Build = new RunBuild { Server = server, Dummy = dummy },
            Jenkins = new RunJenkins { Server = legacy.ServerBuild, Dummy = legacy.DummyBuild },
            Conditions = scenarios[item.ScenarioId].Conditions,
            Window = new RunWindow
            {
                StartUtc = legacy.StartUtc,
                EndUtc = legacy.EndUtc,
                RampSeconds = legacy.RampSeconds,
                MeasureFromSeconds = legacy.RampSeconds + 60,
                MeasureToSeconds = Math.Min(legacy.DurationSeconds, (int)(legacy.EndUtc - legacy.StartUtc).TotalSeconds) - 5,
            },
            Note = item.Note,
        };

        var inputs = new RunInputs
        {
            Run = run,
            Profile = ProfileTable.Parse(legacy.ProfileHeader, profileLines, offset),
            Log = legacy.Log,
            Dummy = RunSummaryReader.Parse(File.ReadAllText(Path.Combine(item.LegacyDirectory, "runsummary.json"))),
            RemainingSessions = legacy.RemainingSessions,
            Monitors = legacy.LoadMonitors(),
            Prometheus = prometheus,
        };

        await RunCollector.CollectAsync(inputs, store);
        Console.WriteLine($"{run.ScenarioId}/{run.RunId} {run.Verdict.Result} scalars={run.Scalars.Count} series={run.Series.Count}"
            + (run.Verdict.Reasons.Count == 0 ? "" : " | " + string.Join("; ", run.Verdict.Reasons)));
    }

    return 0;
}
catch (Exception exception)
{
    Console.Error.WriteLine(exception.Message);
    return 1;
}
