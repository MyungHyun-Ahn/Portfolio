using TestManager.Core.Model;

namespace TestManager.Core.Judging;

// 통과·실패 판정(Docs/DummyTest/261218 3절). 판정은 코드만 하고 AI 요약은 이 결과를 그대로 옮긴다.
// Load 모드에서 응답 지연, 화면 오차, TCP 재전송은 기록만 하고 판정에 쓰지 않는다.
public static class RunJudge
{
    public static RunVerdict Judge(RunDocument run)
    {
        var reasons = new List<string>();

        if (run.GetScalar("server.frame_delay.over_50ms") is not double lateFrames)
        {
            reasons.Add("no profiler data in the measurement window");
        }
        else if (lateFrames > 0)
        {
            reasons.Add($"FrameDelay over 50 ms: {lateFrames} frames (max {run.GetScalar("server.frame_delay.max_ms")} ms)");
        }

        if (run.GetScalar("dummy.exit_nonzero") > 0 || run.GetScalar("dummy.failures") > 0)
        {
            reasons.Add($"dummy failures: {run.GetScalar("dummy.failures")} (non-zero exit nodes {run.GetScalar("dummy.exit_nonzero")})");
        }

        if (run.GetScalar("dummy.view.inconsistencies") > 0)
        {
            reasons.Add($"view inconsistencies: {run.GetScalar("dummy.view.inconsistencies")}");
        }

        if (run.GetScalar("server.log.send_queue_overflow") > 0)
        {
            reasons.Add($"send_queue_overflow x{run.GetScalar("server.log.send_queue_overflow")}");
        }

        if (run.GetScalar("server.sessions.remaining_after_stop") > 0)
        {
            reasons.Add($"sessions left after the dummies stopped: {run.GetScalar("server.sessions.remaining_after_stop")}");
        }

        return new RunVerdict { Result = reasons.Count == 0 ? VerdictResult.Pass : VerdictResult.Fail, Reasons = reasons };
    }
}
