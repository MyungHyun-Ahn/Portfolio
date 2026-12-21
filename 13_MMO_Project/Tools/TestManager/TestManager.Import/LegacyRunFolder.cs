using System.Globalization;
using System.Text.RegularExpressions;
using TestManager.Core.Collecting;
using TestManager.Core.Sources;

namespace TestManager.Import;

// 2026-12 장기 부하 시험 스크립트가 남긴 폴더를 읽는다. 이 형식은 그 스크립트에만 있으므로 변환기 안에 둔다.
//   meta.txt         META tag=... server=<번호> dummy=<번호> start=<epoch> end=<epoch> ramp_ms=<ms>
//   driver.log       duration_ms=<ms>, linger t=<초>s ... sessions=<수>
//   collect.log      PRH <번호> <프로파일 머리줄> / PR <번호> <파일>,<행> / LOG <번호> error=<수> warning=<수> / LOG <번호> event <이름> <수>
//   runsummary.json  더미 노드별 RunSummary
//   diag/<노드>_mon.csv  세 PC 네트워크 모니터
public sealed partial class LegacyRunFolder
{
    private LegacyRunFolder(string directory)
    {
        Directory = directory;
    }

    public string Directory { get; }
    public int ServerBuild { get; private set; }
    public int DummyBuild { get; private set; }
    public DateTimeOffset StartUtc { get; private set; }
    public DateTimeOffset EndUtc { get; private set; }
    public int RampSeconds { get; private set; }
    public int DurationSeconds { get; private set; }
    public int? RemainingSessions { get; private set; }
    public required string ProfileHeader { get; init; }
    public required List<string> ProfileLines { get; init; }
    public required ServerLogSummary Log { get; init; }

    public static LegacyRunFolder Load(string directory)
    {
        Dictionary<string, string> meta = File.ReadAllText(Path.Combine(directory, "meta.txt")).Split((char[]?)null,
                StringSplitOptions.RemoveEmptyEntries)
            .Where(part => part.Contains('='))
            .Select(part => part.Split('=', 2))
            .ToDictionary(pair => pair[0], pair => pair[1]);
        string driver = File.ReadAllText(Path.Combine(directory, "driver.log"));
        string collect = File.ReadAllText(Path.Combine(directory, "collect.log"));

        string header = "";
        var profileLines = new List<string>();
        var events = new Dictionary<string, int>(StringComparer.Ordinal);
        int errors = 0;
        int warnings = 0;
        foreach (string line in collect.Replace("\r\n", "\n").Split('\n'))
        {
            if (line.StartsWith("PRH ", StringComparison.Ordinal))
            {
                header = line.Split(' ', 3)[2];
            }
            else if (line.StartsWith("PR ", StringComparison.Ordinal))
            {
                profileLines.Add(line.Split(' ', 3)[2]);
            }
            else if (LogCountPattern().Match(line) is { Success: true } counts)
            {
                errors = int.Parse(counts.Groups[1].Value, CultureInfo.InvariantCulture);
                warnings = int.Parse(counts.Groups[2].Value, CultureInfo.InvariantCulture);
            }
            else if (LogEventPattern().Match(line) is { Success: true } logEvent)
            {
                events[logEvent.Groups[1].Value] = int.Parse(logEvent.Groups[2].Value, CultureInfo.InvariantCulture);
            }
        }

        MatchCollection lingers = LingerPattern().Matches(driver);
        Match duration = DurationPattern().Match(driver);
        int start = int.Parse(meta["start"], CultureInfo.InvariantCulture);
        int end = int.Parse(meta["end"], CultureInfo.InvariantCulture);
        return new LegacyRunFolder(directory)
        {
            ServerBuild = int.Parse(meta["server"], CultureInfo.InvariantCulture),
            DummyBuild = int.Parse(meta["dummy"], CultureInfo.InvariantCulture),
            StartUtc = DateTimeOffset.FromUnixTimeSeconds(start),
            EndUtc = DateTimeOffset.FromUnixTimeSeconds(end),
            RampSeconds = int.Parse(meta["ramp_ms"], CultureInfo.InvariantCulture) / 1000,
            DurationSeconds = duration.Success ? int.Parse(duration.Groups[1].Value, CultureInfo.InvariantCulture) / 1000 : end - start,
            RemainingSessions = lingers.Count == 0 ? null : int.Parse(lingers[^1].Groups[1].Value, CultureInfo.InvariantCulture),
            ProfileHeader = header.Length != 0 ? header : throw new InvalidDataException($"{directory}: collect.log has no PRH line."),
            ProfileLines = profileLines,
            Log = new ServerLogSummary(errors, warnings, events),
        };
    }

    // 다시 받은 프로파일 파일(PFH <번호> <머리줄> / PF <번호> <파일>,<행>)에서 이 실행 서버 번호의 행을 읽는다.
    public (string Header, List<string> Lines) ReadProfileFile(string path)
    {
        string number = ServerBuild.ToString(CultureInfo.InvariantCulture);
        string header = "";
        var lines = new List<string>();
        foreach (string line in File.ReadLines(path))
        {
            string[] parts = line.TrimEnd('\r').Split(' ', 3);
            if (parts.Length == 3 && parts[1] == number)
            {
                if (parts[0] == "PFH")
                {
                    header = parts[2];
                }
                else if (parts[0] == "PF")
                {
                    lines.Add(parts[2]);
                }
            }
        }

        return header.Length != 0 && lines.Count != 0
            ? (header, lines)
            : throw new InvalidDataException($"{path}: no profile rows for server build {number}.");
    }

    // 프로파일 파일 이름의 시각은 서버 PC의 지역 시각이다. 첫 파일이 더미 시작 직전에 오도록 하는 오프셋을 고른다.
    public TimeSpan DetectProfileUtcOffset(IEnumerable<string> profileLines)
    {
        string first = profileLines.Select(line => line[..line.IndexOf(',')]).Order(StringComparer.Ordinal).First();
        foreach (int hours in new[] { 0, 9, -9 })
        {
            DateTimeOffset start = ProfileTable.GetIntervalStart(first, TimeSpan.FromHours(hours));
            if (start <= StartUtc.AddSeconds(120) && StartUtc - start < TimeSpan.FromHours(6))
            {
                return TimeSpan.FromHours(hours);
            }
        }

        throw new InvalidDataException($"{Directory}: cannot align profile file times to the run start.");
    }

    public IReadOnlyDictionary<string, MonitorCsv> LoadMonitors()
    {
        var monitors = new Dictionary<string, MonitorCsv>(StringComparer.Ordinal);
        string diag = Path.Combine(Directory, "diag");
        foreach (string node in new[] { "game", "build", "dummy" })
        {
            string path = Path.Combine(diag, node + "_mon.csv");
            if (File.Exists(path))
            {
                monitors[node] = MonitorCsv.Parse(File.ReadAllText(path), StartUtc);
            }
        }

        return monitors;
    }

    [GeneratedRegex(@"^LOG \d+ error=(\d+) warning=(\d+)")]
    private static partial Regex LogCountPattern();

    [GeneratedRegex(@"^LOG \d+ event (\S+) (\d+)")]
    private static partial Regex LogEventPattern();

    [GeneratedRegex(@"linger t=\d+s \S+ sessions=(\d+)")]
    private static partial Regex LingerPattern();

    [GeneratedRegex(@"duration_ms=(\d+)")]
    private static partial Regex DurationPattern();
}
