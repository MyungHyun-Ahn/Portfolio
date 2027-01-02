using System.Net;
using System.Net.Http.Json;
using System.Text;
using System.Text.Json;
using TestManager.Core.Model;

namespace TestManager.Core.Regression;

// 개발 PC의 실행 도구(Tests/Runner)가 알려 주는 상태다. 필드는 run.py의 state와 같다.
// 명령으로 돌린 것도 같은 상태에 남으므로 화면에 똑같이 나온다.
public sealed record RegressionState(bool IsRunning, RegressionRun? Last);

// Mode: why(대상 선정), changed(고른 것만), all(전부), named(골라서 실행)
// Phase: choose, build, run, done, error, stopped
// Untested는 바뀌었지만 어떤 시험도 실행하지 않는 함수다.
// Unreached는 고친 줄 가운데 어떤 시험도 지나가지 않은 것, Unmeasured는 지나갔는지 재지 못한 것이다(파일 → 줄 번호).
// Later는 오래 걸려 커밋하기 전에만 돌리는 시험, Excluded는 목록에서 뺀 시험 가운데 이번 변경의 영향을 받는 것이다.
public sealed record RegressionRun(string RunId, string Mode, string Configuration, string Phase, DateTimeOffset StartedUtc, DateTimeOffset? FinishedUtc,
    string? Error, IReadOnlyList<string> Files, IReadOnlyList<RegressionEntry> Tests, int Total, IReadOnlyList<string> Untested,
    IReadOnlyDictionary<string, string> Unreached, IReadOnlyDictionary<string, string> Unmeasured, IReadOnlyList<string> Later,
    IReadOnlyList<string> Excluded);

// 실행 하나에서 시험 하나의 자리. Test는 시험의 ID다. Name은 여러 번 돌릴 때 그 뒤에 #번호가 붙는다.
// Status: waiting, running, passed, failed, stopped
public sealed record RegressionEntry(string Name, string Test, IReadOnlyList<string> Reasons, string Status, double? Seconds, string? Failure);

// 회귀 시험 전부. 폴더, 이름, 목록에서 뺐는지는 Tests/tests.json에 있고, Version은 그 파일의 내용이 바뀌면 달라진다.
public sealed record RegressionCatalog(string Version, List<ExplorerFolder> Folders, List<RegressionTest> Tests);

// IsExcluded면 목록에서 뺀 시험이라 직접 골라야만 돈다. IsSlow면 고칠 때마다 돌리지 않고 커밋하기 전에만 돌린다.
public sealed class RegressionTest
{
    public string Id { get; set; } = "";
    public string Name { get; set; } = "";
    public string? Folder { get; set; }
    public string About { get; set; } = "";
    public string File { get; set; } = "";
    public int? Line { get; set; }
    public bool IsExcluded { get; set; }
    public bool IsSlow { get; set; }
    public RegressionResult? Last { get; set; }
}

// 개발 PC에 남은 마지막 결과. Status: passed, failed
public sealed record RegressionResult(string Status, double Seconds, string? Failure, string Configuration, DateTimeOffset FinishedUtc);

// 개발 PC에서 도는 serve.py에 대상 선정과 실행을 요청한다. 시험을 고르고 판정하는 것은 모두 그쪽이 한다.
public sealed class RegressionClient
{
    private sealed record LogText(string Text);
    private sealed record ErrorText(string Error);
    private sealed record SavedCatalog(string Version);

    private readonly HttpClient m_http;

    public RegressionClient(HttpClient http)
    {
        m_http = http;
        // serve.py는 이 머리글이 없는 요청을 거절한다. 다른 웹 페이지가 브라우저를 통해 부르지 못하게 하기 위해서다.
        m_http.DefaultRequestHeaders.Add("X-TestManager", "1");
    }

    // 개발 PC의 도구가 꺼져 있으면 null.
    public async Task<RegressionState?> GetStateAsync(CancellationToken cancellationToken)
    {
        try
        {
            return await m_http.GetFromJsonAsync<RegressionState>("state", cancellationToken);
        }
        catch (Exception exception) when (exception is HttpRequestException or TaskCanceledException)
        {
            return null;
        }
    }

    // 시험 목록. 시험 코드가 깨져 있으면 읽지 못하고, 그 이유를 예외로 알린다.
    public async Task<RegressionCatalog> GetTestsAsync(CancellationToken cancellationToken)
    {
        using HttpResponseMessage response = await m_http.GetAsync("tests", cancellationToken);
        if (!response.IsSuccessStatusCode)
        {
            throw new InvalidOperationException((await response.Content.ReadFromJsonAsync<ErrorText>(cancellationToken))?.Error);
        }

        return await response.Content.ReadFromJsonAsync<RegressionCatalog>(cancellationToken)
            ?? throw new InvalidOperationException("Empty test list");
    }

    // 폴더, 이름, 뺀 시험을 저장하고 목록의 새 버전을 돌려준다. 읽은 뒤에 다른 탭이나 편집기에서 목록을 바꿨으면 저장하지 않고 null을 돌려준다.
    public async Task<string?> SaveTestsAsync(string version, ExplorerLayout layout, IEnumerable<RegressionTest> tests,
        CancellationToken cancellationToken)
    {
        var changed = new
        {
            Version = version,
            layout.Folders,
            Tests = tests.Select(test => new { test.Id, test.Name, Folder = layout.FolderOf(test.Id), test.IsExcluded }),
        };
        using StringContent body = ToJson(changed);
        using HttpResponseMessage response = await m_http.PostAsync("tests", body, cancellationToken);
        if (response.StatusCode == HttpStatusCode.PreconditionFailed)
        {
            return null;
        }

        response.EnsureSuccessStatusCode();
        return (await response.Content.ReadFromJsonAsync<SavedCatalog>(cancellationToken))?.Version;
    }

    // mode: why, changed, all. 이미 다른 실행이 돌고 있으면 아무것도 하지 않는다. 화면은 도는 것을 그대로 보여 준다.
    public Task StartAsync(string mode, CancellationToken cancellationToken) => SendAsync($"run?mode={mode}", null, cancellationToken);

    // 고른 시험만 돌린다. 목록을 읽은 뒤에 다른 곳에서 바꿨으면 돌리지 않고 false를 돌려준다. 그사이 뺀 시험이 섞여 있을 수 있다.
    public async Task<bool> StartTestsAsync(string version, IEnumerable<string> testIds, CancellationToken cancellationToken)
    {
        using StringContent body = ToJson(new { Version = version, Names = testIds });
        return await SendAsync("run?mode=named", body, cancellationToken) != HttpStatusCode.PreconditionFailed;
    }

    // 화면에 보이던 실행만 끝낸다. 그사이 끝나고 다른 실행이 시작됐으면 그것은 그대로 둔다.
    public Task StopAsync(string runId, CancellationToken cancellationToken) => SendAsync($"stop?run={runId}", null, cancellationToken);

    // serve.py는 길이를 미리 알려 주지 않는 본문(chunked)을 읽지 못한다. 문자열로 만들어 보내면 길이가 붙는다.
    private static StringContent ToJson(object value)
    {
        return new StringContent(JsonSerializer.Serialize(value, JsonSerializerOptions.Web), Encoding.UTF8, "application/json");
    }

    private async Task<HttpStatusCode?> SendAsync(string request, HttpContent? body, CancellationToken cancellationToken)
    {
        try
        {
            using HttpResponseMessage response = await m_http.PostAsync(request, body, cancellationToken);
            return response.StatusCode;
        }
        catch (Exception exception) when (exception is HttpRequestException or TaskCanceledException)
        {
            // 그사이 도구가 꺼졌다. 화면은 바로 뒤의 상태 조회로 알게 된다.
            return null;
        }
    }

    // 읽지 못하면 그 이유를 로그 자리에 보인다.
    public async Task<string> GetLogAsync(string name, CancellationToken cancellationToken)
    {
        try
        {
            using HttpResponseMessage response = await m_http.GetAsync($"log?test={Uri.EscapeDataString(name)}", cancellationToken);
            return response.StatusCode == HttpStatusCode.NotFound
                ? "로그가 없다."
                : (await response.Content.ReadFromJsonAsync<LogText>(cancellationToken))?.Text ?? "";
        }
        catch (Exception exception) when (exception is HttpRequestException or TaskCanceledException)
        {
            return "개발 PC의 실행 도구에 연결하지 못했다.";
        }
    }
}
