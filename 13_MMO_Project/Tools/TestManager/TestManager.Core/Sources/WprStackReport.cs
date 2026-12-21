using System.Globalization;
using System.Net;
using System.Text.RegularExpressions;

namespace TestManager.Core.Sources;

// 함수 하나의 CPU 표본 수. Inclusive는 하위 호출 포함, Self는 함수 몸체(인라인 포함)만이다.
public sealed record WprFunction(string Name, long InclusiveHits, long SelfHits);

// xperf "-a stack -butterfly" HTML 보고서에서 GameServer 프로세스의 표본 수와 함수별 표본 수를 읽는다.
//   Processes and Root Functions(TblP): 첫 행이 프로세스 전체 표본 수
//   Functions by UniInclusive Hits(TblSI): 함수별 포함·자기 표본(상위 함수만)
//   Functions by Exclusive Hits(TblSE): 함수별 자기 표본(자기 표본이 있는 함수 전부)
public sealed partial class WprStackReport
{
    private const string ModulePrefix = "GameServer.exe!";

    private WprStackReport(long processHits, IReadOnlyList<WprFunction> functions)
    {
        ProcessHits = processHits;
        Functions = functions;
    }

    public long ProcessHits { get; }

    // GameServer.exe 함수만, 모듈 이름을 뺀 이름으로. 포함 표본이 큰 순서다.
    public IReadOnlyList<WprFunction> Functions { get; }

    public static WprStackReport Parse(string html)
    {
        List<string[]> processes = Rows(Section(html, "TblP"));
        long processHits = processes.Count > 1 ? ParseHits(processes[1][2]) : 0;
        if (processHits == 0)
        {
            throw new InvalidDataException("WPR stack report has no GameServer samples.");
        }

        // 이름이 같은 행(인라인·잘린 변형)은 처음 나온 행을 쓴다.
        var functions = new Dictionary<string, (long Inclusive, long Self)>(StringComparer.Ordinal);
        foreach (string[] row in Rows(Section(html, "TblSI")).Skip(1).Where(row => row.Length >= 4 && IsGameServer(row[0])))
        {
            functions.TryAdd(row[0][ModulePrefix.Length..], (ParseHits(row[1]), ParseHits(row[3])));
        }

        foreach (string[] row in Rows(Section(html, "TblSE")).Skip(1).Where(row => row.Length >= 4 && IsGameServer(row[0])))
        {
            functions.TryAdd(row[0][ModulePrefix.Length..], (ParseHits(row[3]), ParseHits(row[1])));
        }

        return new WprStackReport(processHits, functions.Select(pair => new WprFunction(pair.Key, pair.Value.Inclusive, pair.Value.Self))
            .OrderByDescending(function => function.InclusiveHits).ToList());
    }

    // 이름에 pattern이 들어 있는 첫 함수(포함 표본이 큰 것부터).
    public WprFunction? Find(string pattern) =>
        Functions.FirstOrDefault(function => function.Name.Contains(pattern, StringComparison.Ordinal));

    public double Percent(long hits) => hits * 100.0 / ProcessHits;

    private static bool IsGameServer(string name) => name.StartsWith(ModulePrefix, StringComparison.Ordinal) && !name.EndsWith("(trimmed)",
        StringComparison.Ordinal);

    private static long ParseHits(string text) => long.Parse(text, NumberStyles.Integer, CultureInfo.InvariantCulture);

    private static string Section(string html, string id)
    {
        int start = html.IndexOf($"<a id='{id}'>", StringComparison.Ordinal);
        if (start < 0)
        {
            throw new InvalidDataException($"WPR stack report has no {id} table.");
        }

        int end = html.IndexOf("<a id='", start + 10, StringComparison.Ordinal);
        return end < 0 ? html[start..] : html[start..end];
    }

    private static List<string[]> Rows(string section)
    {
        return RowPattern().Matches(section)
            .Select(row => CellPattern().Matches(row.Groups[1].Value)
                .Select(cell => WebUtility.HtmlDecode(TagPattern().Replace(cell.Groups[1].Value, "")).Trim()).ToArray())
            .Where(cells => cells.Length != 0)
            .ToList();
    }

    [GeneratedRegex(@"<tr[^>]*>(.*?)</tr>", RegexOptions.Singleline)]
    private static partial Regex RowPattern();

    [GeneratedRegex(@"<t[dh][^>]*>(.*?)</t[dh]>", RegexOptions.Singleline)]
    private static partial Regex CellPattern();

    [GeneratedRegex(@"<[^>]+>")]
    private static partial Regex TagPattern();
}
