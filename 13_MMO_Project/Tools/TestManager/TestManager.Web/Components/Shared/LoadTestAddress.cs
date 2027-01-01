namespace TestManager.Web.Components.Shared;

// 부하 테스트 화면의 주소(고른 실행 포함). 다른 메뉴에 다녀와도 고른 실행이 남게 상단 메뉴의 링크가 쓴다.
// 브라우저 연결마다 하나씩 둔다.
public sealed class LoadTestAddress
{
    public string Url { get; set; } = "/";
}
