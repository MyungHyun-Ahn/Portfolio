using System.Text.Json.Serialization;

namespace TestManager.Core.Model;

// 실행 하나의 결과(TestResults/<시나리오>/<실행>/run.json). 화면·요약·비교가 모두 이 형식만 읽는다.
// 지표를 더할 때는 Scalars·Series에 키를 더하기만 한다(Docs/Plan/Common/003 3.2절).
public sealed class RunDocument
{
    public const int CurrentSchemaVersion = 1;

    public int SchemaVersion { get; set; } = CurrentSchemaVersion;
    public string RunId { get; set; } = "";
    // 화면에서 바꿀 수 있는 값은 이름, 수동 판정(Review), 메모(Note)다. 나머지는 실행 때 정해진다.
    public string Name { get; set; } = "";
    public string ScenarioId { get; set; } = "";
    public RunBuild Build { get; set; } = new();
    public RunJenkins Jenkins { get; set; } = new();
    public RunConditions Conditions { get; set; } = new();
    public RunWindow Window { get; set; } = new();
    // 코드 판정. 다시 수집할 때만 바뀐다.
    public RunVerdict Verdict { get; set; } = new();
    // 사람이 내린 판정(예: 밀린 프레임 2개를 허용해 통과). 있으면 화면과 요약은 이 값을 따르고 코드 판정도 함께 보여 준다.
    public RunReview? Review { get; set; }
    public SortedDictionary<string, MetricValue> Scalars { get; set; } = new(StringComparer.Ordinal);
    public List<SeriesRef> Series { get; set; } = [];
    public List<RunArtifact> Artifacts { get; set; } = [];
    // 사람이 남기는 메모.
    public string? Note { get; set; }

    [JsonIgnore]
    public VerdictResult FinalResult => Review?.Result ?? Verdict.Result;

    public void SetScalar(string key, double value, string unit, string source)
    {
        Scalars[key] = new MetricValue { Value = Math.Round(value, 4), Unit = unit, Source = source };
    }

    public double? GetScalar(string key) => Scalars.TryGetValue(key, out MetricValue? metric) ? metric.Value : null;
}

public sealed class RunBuild
{
    public BuildVersion Server { get; set; } = new();
    public BuildVersion Dummy { get; set; } = new();
}

// 배포본 version.txt(Upload_GameServer, Copy_GameDummy가 기록)의 값이다.
public sealed class BuildVersion
{
    public string Commit { get; set; } = "";
    public bool IsDirty { get; set; }
    public string Release { get; set; } = "";
    public string Subject { get; set; } = "";

    [JsonIgnore]
    public string ShortCommit => Commit.Length >= 7 ? Commit[..7] : Commit;
}

public sealed class RunJenkins
{
    public int Server { get; set; }
    public int Dummy { get; set; }
}

public sealed class RunConditions
{
    public string Mode { get; set; } = "";
    public int Players { get; set; }
    public SortedDictionary<string, int> NodePlayers { get; set; } = new(StringComparer.Ordinal);
    public int MonstersPerMap { get; set; }
    public int FieldCapacity { get; set; }
    public int ReconnectPerSecond { get; set; }
    public string ReconnectMode { get; set; } = "";
    public int HoldSeconds { get; set; }
    public string Behavior { get; set; } = "";
    public string TestMode { get; set; } = "";
    public string Network { get; set; } = "";
    public int ContentsFps { get; set; }
    public int IocpWorkers { get; set; }
    public int ContentsWorkers { get; set; }
}

// 시각은 모두 UTC다. 시계열 CSV의 0초는 StartUtc(더미 시작)다.
public sealed class RunWindow
{
    public DateTimeOffset StartUtc { get; set; }
    public DateTimeOffset EndUtc { get; set; }
    public int RampSeconds { get; set; }
    // 집계 구간: 접속 완료 1분 뒤부터 더미 실행 기한 5초 전까지(시작 기준 초).
    public int MeasureFromSeconds { get; set; }
    public int MeasureToSeconds { get; set; }
}

public sealed class RunVerdict
{
    public VerdictResult Result { get; set; }
    public List<string> Reasons { get; set; } = [];
}

// 수동 판정. 사유는 반드시 남긴다.
public sealed class RunReview
{
    public VerdictResult Result { get; set; }
    public string Reason { get; set; } = "";
    public DateTimeOffset ReviewedUtc { get; set; }
}

[JsonConverter(typeof(JsonStringEnumConverter<VerdictResult>))]
public enum VerdictResult
{
    Pass,
    Fail,
}

public sealed class MetricValue
{
    public double Value { get; set; }
    public string Unit { get; set; } = "";
    public string Source { get; set; } = "";
}

public sealed class SeriesRef
{
    public string Key { get; set; } = "";
    public string Unit { get; set; } = "";
    public string Source { get; set; } = "";
    public string File { get; set; } = "";
}

public sealed class RunArtifact
{
    public string Kind { get; set; } = "";
    public string Path { get; set; } = "";
}
