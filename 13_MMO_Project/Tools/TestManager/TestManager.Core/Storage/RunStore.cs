using System.Globalization;
using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using TestManager.Core.Model;
using TestManager.Core.Running;

namespace TestManager.Core.Storage;

// TestResults 디렉터리의 읽기·쓰기를 맡는다.
// TestResults/explorer.json                 탐색기 폴더 구성
// TestResults/<scenarioId>/scenario.json
// TestResults/<scenarioId>/<runId>/run.json, summary.md, series/<key>.csv
// TestResults/<scenarioId>/<runId>/progress.json   TestManager로 실행한 경우의 진행 상태
public sealed class RunStore
{
    public const string ExplorerFileName = "explorer.json";
    public const string ScenarioFileName = "scenario.json";
    public const string RunFileName = "run.json";
    public const string ProgressFileName = "progress.json";
    public const string SeriesDirectoryName = "series";

    private static readonly JsonSerializerOptions s_jsonOptions = new()
    {
        WriteIndented = true,
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        // 한글 이름을 \uXXXX로 바꾸지 않고 그대로 남긴다.
        Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
    };

    private static readonly UTF8Encoding s_utf8 = new(encoderShouldEmitUTF8Identifier: false);

    public RunStore(string rootDirectory)
    {
        RootDirectory = Path.GetFullPath(rootDirectory);
    }

    public string RootDirectory { get; }

    public string GetScenarioDirectory(string scenarioId) => Path.Combine(RootDirectory, scenarioId);

    public string GetRunDirectory(string scenarioId, string runId) => Path.Combine(RootDirectory, scenarioId, runId);

    public void SaveScenario(ScenarioDocument scenario)
    {
        string directory = GetScenarioDirectory(scenario.ScenarioId);
        Directory.CreateDirectory(directory);
        WriteText(Path.Combine(directory, ScenarioFileName), JsonSerializer.Serialize(scenario, s_jsonOptions));
    }

    public void SaveRun(RunDocument run)
    {
        string directory = GetRunDirectory(run.ScenarioId, run.RunId);
        Directory.CreateDirectory(directory);
        WriteText(Path.Combine(directory, RunFileName), JsonSerializer.Serialize(run, s_jsonOptions));
    }

    public IReadOnlyList<ScenarioDocument> LoadScenarios()
    {
        if (!Directory.Exists(RootDirectory))
        {
            return [];
        }

        return Directory.EnumerateDirectories(RootDirectory)
            .Select(directory => Path.Combine(directory, ScenarioFileName))
            .Where(File.Exists)
            .Select(Load<ScenarioDocument>)
            .OrderBy(scenario => scenario.ScenarioId, StringComparer.Ordinal)
            .ToList();
    }

    // 시나리오의 실행 목록. 최신 실행이 앞에 온다.
    public IReadOnlyList<RunDocument> LoadRuns(string scenarioId)
    {
        string directory = GetScenarioDirectory(scenarioId);
        if (!Directory.Exists(directory))
        {
            return [];
        }

        return Directory.EnumerateDirectories(directory)
            .Select(runDirectory => Path.Combine(runDirectory, RunFileName))
            .Where(File.Exists)
            .Select(Load<RunDocument>)
            .OrderByDescending(run => run.Window.StartUtc)
            .ToList();
    }

    public RunDocument? LoadRun(string scenarioId, string runId)
    {
        string path = Path.Combine(GetRunDirectory(scenarioId, runId), RunFileName);
        return File.Exists(path) ? Load<RunDocument>(path) : null;
    }

    // run.json의 series 항목이 가리키는 CSV를 읽는다.
    public IReadOnlyList<SeriesPoint> LoadSeries(RunDocument run, SeriesRef series)
    {
        string path = Path.Combine(GetRunDirectory(run.ScenarioId, run.RunId), series.File);
        var points = new List<SeriesPoint>();
        foreach (string line in File.ReadLines(path, s_utf8).Skip(1))
        {
            int comma = line.IndexOf(',');
            if (comma > 0)
            {
                points.Add(new SeriesPoint(int.Parse(line[..comma], CultureInfo.InvariantCulture),
                    double.Parse(line[(comma + 1)..], CultureInfo.InvariantCulture)));
            }
        }

        return points;
    }

    public void SaveProgress(RunProgress progress)
    {
        string directory = GetRunDirectory(progress.ScenarioId, progress.RunId);
        Directory.CreateDirectory(directory);
        WriteText(Path.Combine(directory, ProgressFileName), JsonSerializer.Serialize(progress, s_jsonOptions));
    }

    public RunProgress? LoadProgress(string scenarioId, string runId)
    {
        string path = Path.Combine(GetRunDirectory(scenarioId, runId), ProgressFileName);
        return File.Exists(path) ? Load<RunProgress>(path) : null;
    }

    // 모든 시나리오의 progress.json(TestManager로 실행한 것만 있다).
    public IReadOnlyList<RunProgress> LoadAllProgress()
    {
        if (!Directory.Exists(RootDirectory))
        {
            return [];
        }

        return Directory.EnumerateFiles(RootDirectory, ProgressFileName, SearchOption.AllDirectories).Select(Load<RunProgress>).ToList();
    }

    // 화면에서 고칠 수 있는 값(이름, 수동 판정, 메모)을 바꿔 run.json에 쓴다.
    public void UpdateRun(string scenarioId, string runId, Action<RunDocument> change)
    {
        RunDocument run = LoadRun(scenarioId, runId) ?? throw new FileNotFoundException($"No run {scenarioId}/{runId}");
        change(run);
        SaveRun(run);
    }

    // 시나리오 이름을 바꾼다. 디렉터리 이름(시나리오 ID)은 그대로다.
    public void RenameScenario(string scenarioId, string name)
    {
        string path = Path.Combine(GetScenarioDirectory(scenarioId), ScenarioFileName);
        ScenarioDocument scenario = Load<ScenarioDocument>(path);
        scenario.Name = name;
        SaveScenario(scenario);
    }

    public ExplorerLayout LoadExplorer()
    {
        string path = Path.Combine(RootDirectory, ExplorerFileName);
        return File.Exists(path) ? Load<ExplorerLayout>(path) : new ExplorerLayout();
    }

    public void SaveExplorer(ExplorerLayout layout)
    {
        Directory.CreateDirectory(RootDirectory);
        WriteText(Path.Combine(RootDirectory, ExplorerFileName), JsonSerializer.Serialize(layout, s_jsonOptions));
    }

    private static T Load<T>(string path)
    {
        return JsonSerializer.Deserialize<T>(File.ReadAllText(path, s_utf8), s_jsonOptions)
            ?? throw new InvalidDataException($"Empty document: {path}");
    }

    // 시계열 하나를 series/<key>.csv로 쓰고, run.json에 넣을 상대 경로를 돌려준다.
    // 시각은 실행 시작 기준 초(t_s)다.
    public string SaveSeries(string scenarioId, string runId, string key, IReadOnlyList<SeriesPoint> points)
    {
        string relative = SeriesDirectoryName + "/" + key + ".csv";
        string path = Path.Combine(GetRunDirectory(scenarioId, runId), SeriesDirectoryName, key + ".csv");
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);

        var builder = new StringBuilder("t_s,value\n");
        foreach (SeriesPoint point in points)
        {
            builder.Append(point.TimeSeconds.ToString(CultureInfo.InvariantCulture)).Append(',')
                .Append(point.Value.ToString("0.####", CultureInfo.InvariantCulture)).Append('\n');
        }

        WriteText(path, builder.ToString());
        return relative;
    }

    private static void WriteText(string path, string text)
    {
        // 저장소의 새 파일 규칙(UTF-8 서명 없음, CRLF)을 따른다.
        string normalized = text.Replace("\r\n", "\n").TrimEnd('\n') + "\n";
        File.WriteAllText(path, normalized.Replace("\n", "\r\n"), s_utf8);
    }
}

public readonly record struct SeriesPoint(int TimeSeconds, double Value);
