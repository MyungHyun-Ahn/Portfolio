namespace TestManager.Web.Components.Shared;

// 실행 색. 고른 순서로 정하며 기준 실행이 첫 번째 색이다. 사이드바·표·그래프가 같은 색을 쓴다.
public static class Palette
{
    private static readonly string[] s_colors =
        ["#2563eb", "#dc2626", "#16a34a", "#d97706", "#7c3aed", "#0891b2", "#db2777", "#4b5563", "#65a30d", "#9333ea"];

    public static string Color(int index) => s_colors[index % s_colors.Length];
}
