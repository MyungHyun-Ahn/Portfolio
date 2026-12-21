namespace TestManager.Core.Comparing;

public enum MetricDirection
{
    // 크기만 비교한다(예: 송신 패킷 수, 처치 수). 늘어도 줄어도 좋고 나쁨을 정하지 않는다.
    Neutral,
    // 작을수록 좋다(지연, 실패, 드롭, 메모리 등).
    LowerIsBetter,
}

// 비교표에서 변화율의 색을 정한다. 판정이 아니라 보기용 표시다.
public static class MetricDirections
{
    private static readonly string[] s_lowerIsBetterTokens =
    [
        "_ms", "_us", "over_", "fail", "drop", "disc", "retrans", "error", "warning", "unanswered", "abandoned",
        "inconsist", "exceeded", "busy", "private_mb", "cpu_pct", "drift", "exit_nonzero", "remaining", "overflow",
    ];

    public static MetricDirection Get(string key)
    {
        return s_lowerIsBetterTokens.Any(token => key.Contains(token, StringComparison.Ordinal))
            ? MetricDirection.LowerIsBetter
            : MetricDirection.Neutral;
    }
}
