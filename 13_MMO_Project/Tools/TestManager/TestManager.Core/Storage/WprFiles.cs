using System.Globalization;
using System.Text;
using TestManager.Core.Model;
using TestManager.Core.Sources;

namespace TestManager.Core.Storage;

// WPR 함수별 비율을 실행 폴더의 wpr_functions.csv로 남긴다(화면의 WPR 탭). 비율은 GameServer 프로세스 표본 대비 %다.
//   function,incl_pct,self_pct
public static class WprFiles
{
    public const string FileName = "wpr_functions.csv";

    private static readonly UTF8Encoding s_utf8 = new(encoderShouldEmitUTF8Identifier: false);

    public static void Save(RunStore store, RunDocument run, WprStackReport report)
    {
        var builder = new StringBuilder("function,incl_pct,self_pct\r\n");
        foreach (WprFunction function in report.Functions)
        {
            // 함수 이름(템플릿 인자)에 쉼표가 있어 따옴표로 감싼다.
            builder.Append('"').Append(function.Name.Replace("\"", "\"\"", StringComparison.Ordinal)).Append("\",")
                .Append(report.Percent(function.InclusiveHits).ToString("0.###", CultureInfo.InvariantCulture)).Append(',')
                .Append(report.Percent(function.SelfHits).ToString("0.###", CultureInfo.InvariantCulture)).Append("\r\n");
        }

        File.WriteAllText(Path.Combine(store.GetRunDirectory(run.ScenarioId, run.RunId), FileName), builder.ToString(), s_utf8);
    }

    // 함수 이름 → (포함 %, 자기 %). WPR을 받지 않은 실행이면 null.
    public static IReadOnlyDictionary<string, (double Inclusive, double Self)>? Load(RunStore store, RunDocument run)
    {
        string path = Path.Combine(store.GetRunDirectory(run.ScenarioId, run.RunId), FileName);
        if (!File.Exists(path))
        {
            return null;
        }

        var functions = new Dictionary<string, (double, double)>(StringComparer.Ordinal);
        foreach (string line in File.ReadLines(path, s_utf8).Skip(1))
        {
            int nameEnd = line.LastIndexOf("\",", StringComparison.Ordinal);
            string[] values = line[(nameEnd + 2)..].Split(',');
            functions[line[1..nameEnd].Replace("\"\"", "\"", StringComparison.Ordinal)] =
                (double.Parse(values[0], CultureInfo.InvariantCulture), double.Parse(values[1], CultureInfo.InvariantCulture));
        }

        return functions;
    }
}
