using TestManager.Core.Storage;
using TestManager.Web.Components;

// 테스트 결과 관리 도구(Docs/Plan/Common/003). TestResults 디렉터리를 읽어 실행 목록과 비교 화면을 보여 준다.
WebApplicationBuilder builder = WebApplication.CreateBuilder(args);

// 컨테이너에서는 TESTMANAGER__RESULTSROOT=/data/TestResults(바인드 마운트)를 쓴다. 상대 경로는 콘텐츠 루트 기준이다.
string resultsRoot = Path.Combine(builder.Environment.ContentRootPath, builder.Configuration["TestManager:ResultsRoot"]
    ?? throw new InvalidOperationException("TestManager:ResultsRoot is not set."));
builder.Services.AddSingleton(new RunStore(resultsRoot));
builder.Services.AddRazorComponents().AddInteractiveServerComponents();

WebApplication app = builder.Build();
if (!app.Environment.IsDevelopment())
{
    app.UseExceptionHandler("/error", createScopeForErrors: true);
}

app.UseAntiforgery();
app.MapStaticAssets();
app.MapRazorComponents<App>().AddInteractiveServerRenderMode();
app.Run();
