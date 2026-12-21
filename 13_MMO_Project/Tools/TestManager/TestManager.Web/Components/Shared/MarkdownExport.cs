using System.Text;
using TestManager.Core.Model;

namespace TestManager.Web.Components.Shared;

// 지표 비교 화면의 내용을 문서에 붙일 마크다운으로 만든다. 첫 실행이 기준이고 나머지 열에 기준 대비 변화율을 붙인다.
public static class MarkdownExport
{
    public static string Build(IReadOnlyList<RunDocument> runs, IEnumerable<string> scalarKeys,
        IReadOnlyDictionary<string, string> scenarioNames)
    {
        var builder = new StringBuilder();
        string Header(int index) => (index == 0 ? "기준: " : $"{index + 1}: ") + Escape(runs[index].Name);

        builder.Append("| 항목 |");
        for (int i = 0; i < runs.Count; ++i)
        {
            builder.Append(' ').Append(Header(i)).Append(" |");
        }

        builder.Append('\n').Append("| --- |").Append(string.Concat(Enumerable.Repeat(" --- |", runs.Count))).Append('\n');
        AppendRow(builder, "실행 ID", runs, run => $"`{run.ScenarioId}/{run.RunId}`");
        AppendRow(builder, "시나리오", runs, run => Escape(scenarioNames.GetValueOrDefault(run.ScenarioId, run.ScenarioId)));
        AppendRow(builder, "조건", runs, run => Escape(Display.Conditions(run.Conditions)));
        AppendRow(builder, "시작 (KST)", runs, run => Display.Kst(run.Window.StartUtc));
        AppendRow(builder, "집계 구간", runs, run => $"{run.Window.MeasureFromSeconds}~{run.Window.MeasureToSeconds}초");
        AppendRow(builder, "서버 빌드", runs, run => $"`{Display.Build(run.Build.Server)}` {run.Build.Server.Release}");
        AppendRow(builder, "더미 빌드", runs, run => $"`{Display.Build(run.Build.Dummy)}` {run.Build.Dummy.Release}");
        AppendRow(builder, "Jenkins (서버/더미)", runs, run => $"#{run.Jenkins.Server} / #{run.Jenkins.Dummy}");
        AppendRow(builder, "판정", runs, VerdictText);

        builder.Append('\n').Append("| 지표 | 키 | 단위 |");
        for (int i = 0; i < runs.Count; ++i)
        {
            builder.Append(' ').Append(Header(i)).Append(" |");
        }

        builder.Append('\n').Append("| --- | --- | --- |").Append(string.Concat(Enumerable.Repeat(" ---: |", runs.Count))).Append('\n');
        foreach (string key in scalarKeys)
        {
            string unit = runs.Select(run => run.Scalars.GetValueOrDefault(key)?.Unit).FirstOrDefault(value => value is not null) ?? "";
            double? baseline = runs[0].GetScalar(key);
            builder.Append($"| {Escape(MetricNames.Label(key))} | `{key}` | {unit} |");
            for (int i = 0; i < runs.Count; ++i)
            {
                double? value = runs[i].GetScalar(key);
                builder.Append(' ').Append(Display.Number(value));
                if (i > 0 && Display.ChangePercent(baseline, value) is double change)
                {
                    builder.Append(" (").Append(Display.Percent(change)).Append(')');
                }

                builder.Append(" |");
            }

            builder.Append('\n');
        }

        return builder.ToString();
    }

    private static void AppendRow(StringBuilder builder, string label, IReadOnlyList<RunDocument> runs, Func<RunDocument, string> cell)
    {
        builder.Append("| ").Append(label).Append(" |");
        foreach (RunDocument run in runs)
        {
            builder.Append(' ').Append(cell(run)).Append(" |");
        }

        builder.Append('\n');
    }

    // 수동 판정이면 사유를, 코드 판정 실패면 이유를 붙인다.
    private static string VerdictText(RunDocument run)
    {
        string result = run.FinalResult == VerdictResult.Pass ? "통과" : "실패";
        if (run.Review is not null)
        {
            return $"{result} (수동: {Escape(run.Review.Reason)})";
        }

        return run.Verdict.Reasons.Count == 0 ? result : $"{result} ({Escape(string.Join("; ", run.Verdict.Reasons))})";
    }

    private static string Escape(string text) =>
        text.Replace("|", "\\|", StringComparison.Ordinal).Replace("\n", " ", StringComparison.Ordinal);
}
