using System.Net.Http.Headers;
using System.Text;
using System.Text.Json.Nodes;

namespace TestManager.Core.Jenkins;

// Jenkins 빌드 하나의 상태. Result는 끝나기 전에는 null이다(SUCCESS, FAILURE, ABORTED 등).
public sealed record JenkinsBuild(int Number, bool IsBuilding, string? Result, IReadOnlyList<string> Artifacts);

// Jenkins REST API로 GameServer 폴더의 잡을 실행하고 상태·아티팩트를 읽는다. 인증은 API 토큰(Basic)이다.
// 토큰 인증 요청은 CSRF crumb이 필요 없다.
public sealed class JenkinsClient
{
    private const string Folder = "job/GameServer/";
    private static readonly TimeSpan s_pollInterval = TimeSpan.FromSeconds(3);

    private readonly HttpClient m_http;

    // http의 BaseAddress는 Jenkins 주소(끝에 /)다.
    public JenkinsClient(HttpClient http, string user, string token)
    {
        m_http = http;
        m_http.DefaultRequestHeaders.Authorization = new AuthenticationHeaderValue("Basic",
            Convert.ToBase64String(Encoding.UTF8.GetBytes(user + ":" + token)));
    }

    // 화면의 링크용 빌드 주소.
    public string GetBuildUrl(string job, int number) => new Uri(m_http.BaseAddress!, $"{Folder}job/{job}/{number}/").ToString();

    // 인증된 사용자 ID. 연결 확인에 쓴다.
    public async Task<string> WhoAmIAsync(CancellationToken cancellationToken)
    {
        JsonNode root = await GetJsonAsync("whoAmI/api/json", cancellationToken);
        return root["name"]!.GetValue<string>();
    }

    // 잡을 대기열에 넣고 빌드 번호가 정해질 때까지 기다린다. 매개변수가 없는 잡(Stop_GameServer)은 build로 부른다.
    public async Task<int> StartAsync(string job, IReadOnlyDictionary<string, string> parameters, CancellationToken cancellationToken)
    {
        string endpoint = parameters.Count == 0 ? "build" : "buildWithParameters";
        using var content = new FormUrlEncodedContent(parameters);
        using HttpResponseMessage response = await m_http.PostAsync($"{Folder}job/{job}/{endpoint}", content, cancellationToken);
        response.EnsureSuccessStatusCode();
        Uri queueItem = response.Headers.Location ?? throw new InvalidDataException($"{job}: Jenkins returned no queue item.");
        string queuePath = queueItem.AbsolutePath.TrimStart('/') + "api/json";
        while (true)
        {
            JsonNode item = await GetJsonAsync(queuePath, cancellationToken);
            if (item["cancelled"]?.GetValue<bool>() == true)
            {
                throw new InvalidOperationException($"{job}: the queued build was cancelled.");
            }

            if (item["executable"]?["number"] is JsonNode number)
            {
                return number.GetValue<int>();
            }

            await Task.Delay(s_pollInterval, cancellationToken);
        }
    }

    public async Task<JenkinsBuild> GetBuildAsync(string job, int number, CancellationToken cancellationToken)
    {
        JsonNode root = await GetJsonAsync($"{Folder}job/{job}/{number}/api/json?tree=building,result,artifacts[relativePath]",
            cancellationToken);
        List<string> artifacts = root["artifacts"]!.AsArray().Select(artifact => artifact!["relativePath"]!.GetValue<string>()).ToList();
        return new JenkinsBuild(number, root["building"]!.GetValue<bool>(), root["result"]?.GetValue<string>(), artifacts);
    }

    // 빌드가 끝날 때까지 기다린다. onPoll은 기다리는 동안 주기적으로 불린다(진행 표시 갱신).
    public async Task<JenkinsBuild> WaitAsync(string job, int number, Func<Task>? onPoll, CancellationToken cancellationToken)
    {
        while (true)
        {
            JenkinsBuild build = await GetBuildAsync(job, number, cancellationToken);
            if (!build.IsBuilding && build.Result is not null)
            {
                return build;
            }

            if (onPoll is not null)
            {
                await onPoll();
            }

            await Task.Delay(s_pollInterval, cancellationToken);
        }
    }

    // 실행하고 끝날 때까지 기다린다. SUCCESS가 아니면 예외.
    public async Task<JenkinsBuild> RunAsync(string job, IReadOnlyDictionary<string, string> parameters,
        CancellationToken cancellationToken)
    {
        int number = await StartAsync(job, parameters, cancellationToken);
        JenkinsBuild build = await WaitAsync(job, number, null, cancellationToken);
        return build.Result == "SUCCESS" ? build : throw new InvalidOperationException($"{job} #{number} finished with {build.Result}.");
    }

    public async Task<string> DownloadArtifactAsync(string job, int number, string relativePath, CancellationToken cancellationToken)
    {
        string path = string.Join('/', relativePath.Split('/').Select(Uri.EscapeDataString));
        return await m_http.GetStringAsync($"{Folder}job/{job}/{number}/artifact/{path}", cancellationToken);
    }

    // 진행 중인 빌드를 멈춘다(Jenkins의 중단 버튼과 같다).
    public async Task AbortAsync(string job, int number, CancellationToken cancellationToken)
    {
        using HttpResponseMessage response = await m_http.PostAsync($"{Folder}job/{job}/{number}/stop", null, cancellationToken);
        response.EnsureSuccessStatusCode();
    }

    private async Task<JsonNode> GetJsonAsync(string path, CancellationToken cancellationToken)
    {
        string body = await m_http.GetStringAsync(path, cancellationToken);
        return JsonNode.Parse(body) ?? throw new InvalidDataException($"Empty Jenkins response: {path}");
    }
}
