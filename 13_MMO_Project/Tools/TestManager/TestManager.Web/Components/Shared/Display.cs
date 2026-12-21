using System.Globalization;
using TestManager.Core.Model;

namespace TestManager.Web.Components.Shared;

// 화면 표시용 문자열. 시각은 한국 시간(UTC+9)으로 보여 준다.
public static class Display
{
    private static readonly TimeSpan s_kst = TimeSpan.FromHours(9);

    public static string Kst(DateTimeOffset utc) => utc.ToOffset(s_kst).ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture);

    public static string Number(double? value)
    {
        if (value is not double number)
        {
            return "-";
        }

        double magnitude = Math.Abs(number);
        string format = magnitude >= 1000 ? "#,0" : magnitude >= 100 ? "0.#" : magnitude >= 1 ? "0.##" : "0.###";
        return number.ToString(format, CultureInfo.InvariantCulture);
    }

    // 기준 대비 변화율(%). 값이 없거나 같거나 기준이 0이면 null.
    public static double? ChangePercent(double? baseline, double? value)
    {
        if (baseline is not double from || value is not double to || from == to || from == 0)
        {
            return null;
        }

        return (to - from) / Math.Abs(from) * 100;
    }

    public static string Percent(double value) => (value >= 0 ? "+" : "") + value.ToString("0.0", CultureInfo.InvariantCulture) + " %";

    public static string Duration(RunDocument run) => ((int)(run.Window.EndUtc - run.Window.StartUtc).TotalMinutes).ToString(
        CultureInfo.InvariantCulture) + "분";

    public static string Build(BuildVersion build) => build.ShortCommit + (build.IsDirty ? "*" : "");

    public static string Conditions(RunConditions conditions)
    {
        var parts = new List<string>
        {
            (conditions.Mode == "single" ? "단일 맵" : "분산 맵") + $" {conditions.Players:#,0}명",
            $"정원 {conditions.FieldCapacity:#,0}",
            $"몬스터 {conditions.MonstersPerMap}",
        };
        if (conditions.ReconnectPerSecond > 0)
        {
            parts.Add($"재접속 {conditions.ReconnectPerSecond}/s {conditions.ReconnectMode}");
        }

        parts.Add(conditions.HoldSeconds >= 3600 ? $"{conditions.HoldSeconds / 3600.0:0.#}시간" : $"{conditions.HoldSeconds / 60}분");
        parts.Add(conditions.Network);
        return string.Join(" · ", parts);
    }
}
