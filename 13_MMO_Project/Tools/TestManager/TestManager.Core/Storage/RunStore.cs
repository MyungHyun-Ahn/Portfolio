using System.Globalization;
using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using TestManager.Core.Model;

namespace TestManager.Core.Storage;

// TestResults 디렉터리의 읽기·쓰기를 맡는다.
// TestResults/<scenarioId>/scenario.json
// TestResults/<scenarioId>/<runId>/run.json, summary.md, series/<key>.csv
public sealed class RunStore
{
    public const string ScenarioFileName = "scenario.json";
    public const string RunFileName = "run.json";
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

    public static RunDocument LoadRun(string runFilePath)
    {
        return JsonSerializer.Deserialize<RunDocument>(File.ReadAllText(runFilePath, s_utf8), s_jsonOptions)
            ?? throw new InvalidDataException($"Empty run document: {runFilePath}");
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
