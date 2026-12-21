namespace TestManager.Core.Running;

// 시나리오 조건에 없는 고정 실행 값(appsettings.json TestManager:Run). 기존 부하 시험(261218)과 같은 값이 기본이다.
public sealed class RunSettings
{
    // 게임 서버 리슨·메트릭 주소(game-server의 Tailscale IPv4)와 포트.
    public string ServerIp { get; set; } = "100.100.119.76";
    public int ServerPort { get; set; } = 26011;
    public int MaxSessionCount { get; set; } = 20000;
    public int SectorViewRadius { get; set; } = 1;
    public int ProfileIntervalSeconds { get; set; } = 60;
    public int MetricsPort { get; set; } = 9465;

    // 더미 두 노드(build, dummy) 각각의 값.
    public int DummyNodeCount { get; set; } = 2;
    public int DummyWorkerCount { get; set; } = 4;
    public int DummyAppWorkerCount { get; set; } = 8;
    // 노드마다 100 ms에 시도할 접속 수. 접속 시간(ramp)은 노드 인원 / 이 값 × 100 ms다.
    public int ConnectAttemptsPerInterval { get; set; } = 2;
    // 단일 맵 시험의 봇 수신 대기열 상한(한 맵 수천 명의 통지를 받는다). 분산 맵은 배포값을 쓴다.
    public int SingleMapMaxQueuedPacketCount { get; set; } = 50000;

    // 더미 종료 뒤 서버를 끄기 전에 남은 세션을 지켜보는 시간.
    public int LingerSeconds { get; set; } = 120;

    // WPR·패킷 캡처 길이와 노드마다 남길 원본 실행 수.
    public int CaptureSeconds { get; set; } = 20;
    public int CaptureKeepRuns { get; set; } = 5;
    // 캡처 예약(Run_Capture Start)부터 더미 시작까지 걸리는 대략의 시간. 캡처 시점을 더미 시작 기준으로 맞추는 데 쓴다.
    public int CaptureLeadSeconds { get; set; } = 5;
}
