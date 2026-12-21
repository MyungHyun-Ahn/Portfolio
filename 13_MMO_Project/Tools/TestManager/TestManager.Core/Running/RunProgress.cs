using System.Text.Json.Serialization;

namespace TestManager.Core.Running;

// 실행 진행 단계. Docs/Plan/Common/003 6.2절의 순서다.
[JsonConverter(typeof(JsonStringEnumConverter<RunStage>))]
public enum RunStage
{
    StopPreviousServer,
    StartServer,
    StartMonitor,
    StartCapture,
    RunDummy,
    Linger,
    CollectServer,
    StopMonitor,
    StopServer,
    AnalyzeCapture,
    Collect,
    Done,
    Failed,
    Canceled,
}

// 실행 하나의 진행 상태(TestResults/<시나리오>/<실행>/progress.json). 화면이 읽고, 다시 수집할 때 빌드 번호를 여기서 얻는다.
public sealed class RunProgress
{
    public string ScenarioId { get; set; } = "";
    public string RunId { get; set; } = "";
    public string Name { get; set; } = "";
    public bool UseNetworkMonitor { get; set; }
    // game-server WPR 트레이스와 세 노드 패킷 캡처(Run_Capture).
    public bool UseWpr { get; set; }
    public bool UsePacketCapture { get; set; }
    public RunStage Stage { get; set; }
    public string? Error { get; set; }
    public DateTimeOffset CreatedUtc { get; set; }
    public DateTimeOffset UpdatedUtc { get; set; }

    // Jenkins 빌드 번호(0이면 아직 실행하지 않음).
    public int ServerBuild { get; set; }
    public int MonitorStartBuild { get; set; }
    public int CaptureStartBuild { get; set; }
    public int CaptureAnalyzeBuild { get; set; }
    public int DummyBuild { get; set; }
    public int CollectBuild { get; set; }
    public int MonitorStopBuild { get; set; }

    // 더미 실행 계획과 실제 시각.
    public int RampSeconds { get; set; }
    public int DurationSeconds { get; set; }
    public DateTimeOffset? DummyStartUtc { get; set; }
    public DateTimeOffset? DummyEndUtc { get; set; }

    // 진행 중 표시용 접속 수(Prometheus net_sessions)와 더미 종료 뒤 남은 세션 수.
    public int? Sessions { get; set; }
    public int? RemainingSessions { get; set; }

    [JsonIgnore]
    public bool IsFinished => Stage is RunStage.Done or RunStage.Failed or RunStage.Canceled;
}
