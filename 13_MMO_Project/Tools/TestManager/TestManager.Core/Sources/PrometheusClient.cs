using System.Globalization;
using System.Text.Json.Nodes;

namespace TestManager.Core.Sources;

// Prometheus HTTP API의 query·query_range를 부른다. 결과가 여러 시계열이면 첫 번째만 쓴다(식에서 sum으로 합쳐 보낸다).
public sealed class PrometheusClient
{
    private readonly HttpClient m_http;

    public PrometheusClient(HttpClient http)
    {
        m_http = http;
    }

    // 구간 [fromUtc, toUtc]의 집계(avg, max 등)를 15초 간격 하위 질의로 구한다. 값이 없으면 null.
    public async Task<double?> AggregateOverTimeAsync(string function, string expression, DateTimeOffset fromUtc, DateTimeOffset toUtc,
        CancellationToken cancellationToken = default)
    {
        long seconds = (long)(toUtc - fromUtc).TotalSeconds;
        string wrapped = $"{function}_over_time(({expression})[{seconds}s:15s])";
        string query = "api/v1/query?query=" + Uri.EscapeDataString(wrapped)
            + "&time=" + toUtc.ToUnixTimeSeconds().ToString(CultureInfo.InvariantCulture);
        JsonArray results = await GetResultsAsync(query, wrapped, cancellationToken);
        if (results.Count == 0)
        {
            return null;
        }

        double value = double.Parse(results[0]!["value"]![1]!.GetValue<string>(), CultureInfo.InvariantCulture);
        return double.IsFinite(value) ? value : null;
    }

    // 지금 값. 결과가 없으면 null.
    public async Task<double?> QueryAsync(string expression, CancellationToken cancellationToken = default)
    {
        JsonArray results = await GetResultsAsync("api/v1/query?query=" + Uri.EscapeDataString(expression), expression,
            cancellationToken);
        if (results.Count == 0)
        {
            return null;
        }

        double value = double.Parse(results[0]!["value"]![1]!.GetValue<string>(), CultureInfo.InvariantCulture);
        return double.IsFinite(value) ? value : null;
    }

    public async Task<IReadOnlyList<(DateTimeOffset TimeUtc, double Value)>> QueryRangeAsync(string expression,
        DateTimeOffset fromUtc, DateTimeOffset toUtc, TimeSpan step, CancellationToken cancellationToken = default)
    {
        string query = "api/v1/query_range?query=" + Uri.EscapeDataString(expression)
            + "&start=" + fromUtc.ToUnixTimeSeconds().ToString(CultureInfo.InvariantCulture)
            + "&end=" + toUtc.ToUnixTimeSeconds().ToString(CultureInfo.InvariantCulture)
            + "&step=" + ((int)step.TotalSeconds).ToString(CultureInfo.InvariantCulture);
        JsonArray results = await GetResultsAsync(query, expression, cancellationToken);
        if (results.Count == 0)
        {
            return [];
        }

        var points = new List<(DateTimeOffset, double)>();
        foreach (JsonNode? pair in results[0]?["values"]?.AsArray() ?? [])
        {
            double seconds = pair![0]!.GetValue<double>();
            double value = double.Parse(pair[1]!.GetValue<string>(), CultureInfo.InvariantCulture);
            if (double.IsFinite(value))
            {
                points.Add((DateTimeOffset.FromUnixTimeMilliseconds((long)(seconds * 1000)), value));
            }
        }

        return points;
    }

    private async Task<JsonArray> GetResultsAsync(string query, string expression, CancellationToken cancellationToken)
    {
        string body = await m_http.GetStringAsync(query, cancellationToken);
        JsonNode root = JsonNode.Parse(body) ?? throw new InvalidDataException("Empty Prometheus response.");
        if (root["status"]?.GetValue<string>() != "success")
        {
            throw new InvalidDataException($"Prometheus query failed: {expression}");
        }

        return root["data"]?["result"]?.AsArray() ?? [];
    }
}
