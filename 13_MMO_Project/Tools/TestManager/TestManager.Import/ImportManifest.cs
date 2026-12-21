using System.Text.Json;
using TestManager.Core.Model;

namespace TestManager.Import;

// 변환 목록 파일(JSON). 기존 부하 시험 폴더 하나가 실행 하나가 된다.
public sealed class ImportManifest
{
    // 결과를 쓸 TestResults 디렉터리.
    public string ResultsRoot { get; set; } = "";
    public string PrometheusUrl { get; set; } = "http://127.0.0.1:9090/";
    // 배포본 version.txt 사본(서버·더미). 기존 결과는 모두 같은 배포본으로 돌렸다.
    public string ServerVersionFile { get; set; } = "";
    public string DummyVersionFile { get; set; } = "";
    public List<ImportScenario> Scenarios { get; set; } = [];
    public List<ImportRun> Runs { get; set; } = [];

    public static ImportManifest Load(string path)
    {
        var options = new JsonSerializerOptions
        {
            PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
            ReadCommentHandling = JsonCommentHandling.Skip,
        };
        return JsonSerializer.Deserialize<ImportManifest>(File.ReadAllText(path), options)
            ?? throw new InvalidDataException($"Empty manifest: {path}");
    }
}

public sealed class ImportScenario
{
    public string ScenarioId { get; set; } = "";
    public string Name { get; set; } = "";
    public RunConditions Conditions { get; set; } = new();
}

public sealed class ImportRun
{
    // 기존 시험 폴더(meta.txt, driver.log, collect.log, runsummary.json, diag/).
    public string LegacyDirectory { get; set; } = "";
    public string ScenarioId { get; set; } = "";
    public string Slug { get; set; } = "";
    public string Name { get; set; } = "";
    // 게임 서버 PC에서 다시 받은 프로파일 CSV 전체(PFH·PF 줄). 있으면 collect.log의 일부 행 대신 이것을 쓴다.
    public string? ProfileFile { get; set; }
    public string? Note { get; set; }
}
