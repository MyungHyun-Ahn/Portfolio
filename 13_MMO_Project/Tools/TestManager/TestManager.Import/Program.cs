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
        // 시험 때 collect.log에는 일부 측정 자리만 받았다. 다시 받은 전체 파일이 있으면 그것을 쓴다.
        (string profileHeader, List<string> profileLines) = item.ProfileFile is not null
            ? legacy.ReadProfileFile(item.ProfileFile)
            : (legacy.ProfileHeader, legacy.ProfileLines);
        TimeSpan offset = ProfileTable.DetectUtcOffset(profileLines, legacy.StartUtc);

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

        // 다시 변환해도 화면에서 고친 값(이름, 수동 판정, 메모)은 유지한다.
        if (store.LoadRun(run.ScenarioId, run.RunId) is RunDocument existing)
        {
            run.Name = existing.Name;
            run.Review = existing.Review;
            run.Note = existing.Note;
        }

        var inputs = new RunInputs
        {
            Run = run,
            Profile = ProfileTable.Parse(profileHeader, profileLines, offset),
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
