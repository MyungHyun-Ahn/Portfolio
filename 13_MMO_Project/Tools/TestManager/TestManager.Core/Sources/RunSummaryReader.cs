using System.Text.Json;
using System.Text.Json.Nodes;
using TestManager.Core.Model;
using TestManager.Core.Storage;

namespace TestManager.Core.Sources;

// 더미 노드마다 남는 RunSummary.json을 읽어 노드를 합친 dummy.* 지표로 바꾼다.
// 입력은 노드 이름(dummy-<빌드>-<노드>)을 키로 하는 객체다. Jenkins 응답처럼 문자열로 한 번 더 감싼 JSON도 받는다.
public sealed class RunSummaryReader
{
    private const string Source = "runsummary";

    private readonly List<JsonObject> m_nodes;

    private RunSummaryReader(List<JsonObject> nodes)
    {
        m_nodes = nodes;
    }

    public int NodeCount => m_nodes.Count;

    public static RunSummaryReader Parse(string json)
    {
        JsonNode? root = JsonNode.Parse(json);
        if (root is JsonValue value && value.TryGetValue(out string? inner))
        {
            root = JsonNode.Parse(inner);
        }

        if (root is not JsonObject rootObject)
        {
            throw new InvalidDataException("RunSummary is not a JSON object.");
        }

        List<JsonObject> nodes = rootObject.Where(pair => pair.Key.StartsWith("dummy-", StringComparison.Ordinal))
            .Select(pair => pair.Value as JsonObject ?? throw new InvalidDataException($"{pair.Key} is not an object."))
            .ToList();
        if (nodes.Count == 0)
        {
            throw new InvalidDataException("RunSummary has no dummy node.");
        }

        return new RunSummaryReader(nodes);
    }

    public void AddScalars(RunDocument run)
    {
        Sum(run, "dummy.bots", "count", "settings.client_count");
        run.SetScalar("dummy.exit_nonzero", m_nodes.Count(node => Number(node, "exit_code") != 0), "count", Source);
        Sum(run, "dummy.failures", "count", "failure_count");
        run.SetScalar("dummy.view.inconsistencies",
            m_nodes.Sum(node => node["view"]?["inconsistencies"]?.AsObject().Sum(pair => pair.Value!.GetValue<double>()) ?? 0),
            "count", Source);

        Sum(run, "dummy.move.requested", "count", "move.requested");
        Sum(run, "dummy.move.rejected", "count", "move.rejected");
        Sum(run, "dummy.move.unanswered", "count", "move.unanswered");
        Sum(run, "dummy.move.abandoned", "count", "move.abandoned");
        Sum(run, "dummy.move.sync", "count", "move.sync_received");
        WeightedMean(run, "dummy.move.resp_mean_ms", "ms", "move.response_time_ms.mean", "move.response_time_ms.count", 1);
        Max(run, "dummy.move.resp_max_ms", "ms", "move.response_time_ms.max", 1);

        Sum(run, "dummy.skill.requested", "count", "hunt.skill_requested");
        Sum(run, "dummy.skill.unanswered", "count", "hunt.unanswered");
        Sum(run, "dummy.skill.abandoned", "count", "hunt.abandoned");
        WeightedMean(run, "dummy.skill.resp_mean_ms", "ms", "hunt.response_time_us.avg", "hunt.skill_approved", 0.001);
        Max(run, "dummy.skill.resp_max_ms", "ms", "hunt.response_time_us.max", 0.001);
        Sum(run, "dummy.hunt.kills", "count", "hunt.kills");
        Sum(run, "dummy.hunt.hits", "count", "hunt.hits");

        run.SetScalar("dummy.view.visible_bot_mean", m_nodes.Average(node => Number(node, "view.visible_mean.bot")), "players", Source);
        Max(run, "dummy.view.visible_bot_max", "players", "view.visible_max.bot", 1);
        Max(run, "dummy.view.drift_max_cm", "cm", "view.observer_drift_cm.max", 1);
        Sum(run, "dummy.view.drift_exceeded", "count", "view.observer_drift_cm.exceeded");

        if (m_nodes.Any(node => Number(node, "settings.reconnect.disconnect_count_per_interval") > 0))
        {
            Sum(run, "dummy.reconnect.started", "count", "reconnect.started");
            Sum(run, "dummy.reconnect.ready", "count", "reconnect.ready");
            Sum(run, "dummy.reconnect.failures", "count", "reconnect.failures");
            Sum(run, "dummy.reconnect.graceful", "count", "reconnect.graceful_disconnects");
            Sum(run, "dummy.reconnect.abrupt", "count", "reconnect.abrupt_disconnects");
        }
    }

    // 60초 구간 통계(intervals)를 노드끼리 합쳐 분 단위 시계열로 만든다. 시각은 구간 끝(end_s)이다.
    public void AddSeries(RunDocument run, RunStore store)
    {
        List<JsonObject> intervals = m_nodes.SelectMany(node => node["intervals"]?.AsArray() ?? [])
            .OfType<JsonObject>()
            .Where(interval => interval["end_s"] is not null)
            .ToList();
        if (intervals.Count == 0)
        {
            return;
        }

        var groups = intervals.GroupBy(interval => (int)Number(interval, "end_s")).OrderBy(group => group.Key).ToList();
        SaveSeries(run, store, "dummy.move.resp_mean_ms", "ms",
            groups.Select(group => new SeriesPoint(group.Key, Weighted(group, "move_resp_mean_ms", "move_responded"))));
        SaveSeries(run, store, "dummy.skill.resp_mean_ms", "ms",
            groups.Select(group => new SeriesPoint(group.Key, Weighted(group, "skill_resp_mean_ms", "skill_responded"))));
        SaveSeries(run, store, "dummy.view.visible_bot_mean", "players",
            groups.Select(group => new SeriesPoint(group.Key, group.Average(interval => Number(interval, "visible_bot_mean")))));
        SaveSeries(run, store, "dummy.hunt.kills_per_min", "count/min",
            groups.Select(group => new SeriesPoint(group.Key, group.Sum(interval => Number(interval, "kills")))));
        if (run.GetScalar("dummy.reconnect.started") is not null)
        {
            SaveSeries(run, store, "dummy.reconnect.started_per_min", "count/min",
                groups.Select(group => new SeriesPoint(group.Key, group.Sum(interval => Number(interval, "reconnect_started")))));
        }
    }

    private static void SaveSeries(RunDocument run, RunStore store, string key, string unit, IEnumerable<SeriesPoint> points)
    {
        string file = store.SaveSeries(run.ScenarioId, run.RunId, key, points.ToList());
        run.Series.Add(new SeriesRef { Key = key, Unit = unit, Source = Source, File = file });
    }

    private static double Weighted(IEnumerable<JsonObject> group, string valueField, string weightField)
    {
        double weight = group.Sum(interval => Number(interval, weightField));
        return weight == 0 ? 0 : group.Sum(interval => Number(interval, valueField) * Number(interval, weightField)) / weight;
    }

    private void Sum(RunDocument run, string key, string unit, string path)
    {
        run.SetScalar(key, m_nodes.Sum(node => Number(node, path)), unit, Source);
    }

    private void Max(RunDocument run, string key, string unit, string path, double scale)
    {
        run.SetScalar(key, m_nodes.Max(node => Number(node, path)) * scale, unit, Source);
    }

    private void WeightedMean(RunDocument run, string key, string unit, string valuePath, string weightPath, double scale)
    {
        double weight = m_nodes.Sum(node => Number(node, weightPath));
        double value = weight == 0 ? 0 : m_nodes.Sum(node => Number(node, valuePath) * Number(node, weightPath)) / weight;
        run.SetScalar(key, value * scale, unit, Source);
    }

    // "a.b.c" 경로의 숫자. 없으면 0이다(예: 재접속을 켜지 않은 실행의 reconnect 값).
    private static double Number(JsonNode node, string path)
    {
        JsonNode? current = node;
        foreach (string part in path.Split('.'))
        {
            current = current?[part];
        }

        return current is JsonValue value && value.GetValueKind() == JsonValueKind.Number ? value.GetValue<double>() : 0;
    }
}
