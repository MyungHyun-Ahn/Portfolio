namespace TestManager.Core.Model;

// 실행 조건 하나(TestResults/<시나리오>/scenario.json). 실행 버튼은 이 조건으로 Jenkins를 부른다.
public sealed class ScenarioDocument
{
    public int SchemaVersion { get; set; } = RunDocument.CurrentSchemaVersion;
    public string ScenarioId { get; set; } = "";
    public string Name { get; set; } = "";
    public RunConditions Conditions { get; set; } = new();
}
