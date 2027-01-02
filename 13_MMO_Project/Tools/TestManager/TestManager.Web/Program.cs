using Microsoft.AspNetCore.DataProtection;
using TestManager.Core.Jenkins;
using TestManager.Core.Regression;
using TestManager.Core.Running;
using TestManager.Core.Sources;
using TestManager.Core.Storage;
using TestManager.Web.Components;
using TestManager.Web.Components.Shared;

// 테스트 결과 관리 도구(Docs/Plan/Common/003). TestResults 디렉터리를 읽어 실행 목록과 비교 화면을 보여 주고,
// 시나리오를 Jenkins로 실행해 결과를 수집한다. 회귀 테스트(004)는 개발 PC의 Tests/Runner에 실행을 요청한다.
WebApplicationBuilder builder = WebApplication.CreateBuilder(args);

// 컨테이너에서는 TESTMANAGER__RESULTSROOT=/data/TestResults(바인드 마운트)를 쓴다. 상대 경로는 콘텐츠 루트 기준이다.
string resultsRoot = Path.Combine(builder.Environment.ContentRootPath, builder.Configuration["TestManager:ResultsRoot"]
    ?? throw new InvalidOperationException("TestManager:ResultsRoot is not set."));
var store = new RunStore(resultsRoot);
builder.Services.AddSingleton(store);

// Jenkins 인증은 API 토큰이다. 컨테이너에서는 Infra/Monitoring/.env(git 제외)의 값을 compose가 환경 변수로 넘긴다.
IConfigurationSection jenkinsSection = builder.Configuration.GetSection("TestManager:Jenkins");
var jenkins = new JenkinsClient(
    new HttpClient { BaseAddress = new Uri(Required(jenkinsSection, "Url")), Timeout = TimeSpan.FromSeconds(60) },
    Required(jenkinsSection, "User"), Required(jenkinsSection, "Token"));
var prometheus = new PrometheusClient(new HttpClient
{
    BaseAddress = new Uri(Required(builder.Configuration.GetSection("TestManager"), "PrometheusUrl")),
    Timeout = TimeSpan.FromSeconds(60),
});
RunSettings runSettings = builder.Configuration.GetSection("TestManager:Run").Get<RunSettings>() ?? new RunSettings();
builder.Services.AddSingleton(new RunOrchestrator(jenkins, prometheus, store, runSettings));
builder.Services.AddSingleton(new RegressionClient(new HttpClient
{
    BaseAddress = new Uri(Required(builder.Configuration.GetSection("TestManager"), "RunnerUrl")),
    Timeout = TimeSpan.FromSeconds(10),
}));
builder.Services.AddScoped<LoadTestAddress>();
builder.Services.AddRazorComponents().AddInteractiveServerComponents();

// 컨테이너를 다시 만들어도 브라우저의 위조 방지 쿠키가 깨지지 않게 키를 볼륨에 둔다(로컬 실행은 기본 위치).
if (builder.Configuration["TestManager:KeysDirectory"] is string keysDirectory)
{
    builder.Services.AddDataProtection().PersistKeysToFileSystem(new DirectoryInfo(keysDirectory));
}

WebApplication app = builder.Build();
if (!app.Environment.IsDevelopment())
{
    app.UseExceptionHandler("/error", createScopeForErrors: true);
}

app.UseAntiforgery();
app.MapStaticAssets();
app.MapRazorComponents<App>().AddInteractiveServerRenderMode();
app.Run();

static string Required(IConfigurationSection section, string key)
{
    string? value = section[key];
    return string.IsNullOrEmpty(value) ? throw new InvalidOperationException($"{section.Path}:{key} is not set.") : value;
}
