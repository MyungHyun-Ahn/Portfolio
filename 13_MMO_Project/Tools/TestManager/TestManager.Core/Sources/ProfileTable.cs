using System.Globalization;
using System.Text.RegularExpressions;

namespace TestManager.Core.Sources;

// 서버 TLS 프로파일러가 60초마다 남기는 CSV(LogFile/Profile_YYYYMMDD_HHMMSS_NNNN.csv)의 행이다.
// 열: thread_id,section,count,total_us,mean_us,p50_us,p95_us,p99_us,max_us, 히스토그램 14칸(le_10us ~ over_100000us).
public sealed record ProfileRow(
    string FileName,
    DateTimeOffset IntervalStartUtc,
    string ThreadId,
    string Section,
    long Count,
    double TotalUs,
    double P99Us,
    double MaxUs,
    long[] Buckets)
{
    public const string AllThreads = "all";

    // 히스토그램 칸의 상한(us). 마지막 칸은 100 ms 초과다.
    public static readonly double[] BucketUpperUs =
        [10, 25, 50, 100, 250, 500, 1000, 2500, 5000, 10000, 25000, 50000, 100000, double.PositiveInfinity];

    // thresholdUs를 넘은 횟수. thresholdUs는 칸 경계여야 한다(예: 5000, 50000).
    public long CountOver(double thresholdUs)
    {
        int first = Array.IndexOf(BucketUpperUs, thresholdUs) + 1;
        if (first == 0)
        {
            throw new ArgumentException($"{thresholdUs} us is not a histogram boundary.", nameof(thresholdUs));
        }

        long sum = 0;
        for (int i = first; i < Buckets.Length; ++i)
        {
            sum += Buckets[i];
        }

        return sum;
    }
}

// 같은 구간 묶음의 합계. 평균은 횟수 가중, p99는 히스토그램 칸 상한이다. Buckets는 히스토그램 14칸의 합이다.
public sealed record SectionStats(long Count, double MeanUs, double MaxUs, double P99UpperUs, long Over5Ms, long Over50Ms,
    long[] Buckets);

public sealed partial class ProfileTable
{
    private static readonly int BucketCount = ProfileRow.BucketUpperUs.Length;

    public ProfileTable(IReadOnlyList<ProfileRow> rows)
    {
        Rows = rows;
    }

    public IReadOnlyList<ProfileRow> Rows { get; }

    // header: CSV 머리줄. lines: "파일이름,CSV 행" 형식의 줄(파일 이름 뒤에 원래 행을 붙인 것).
    // 파일 이름의 시각은 서버 PC의 지역 시각이므로 utcOffset으로 UTC로 바꾼다.
    public static ProfileTable Parse(string header, IEnumerable<string> lines, TimeSpan utcOffset)
    {
        string[] columns = header.Split(',');
        int Column(string name)
        {
            int index = Array.IndexOf(columns, name);
            return index >= 0 ? index : throw new InvalidDataException($"Profile header has no {name} column.");
        }

        int thread = Column("thread_id");
        int section = Column("section");
        int count = Column("count");
        int total = Column("total_us");
        int p99 = Column("p99_us");
        int max = Column("max_us");
        int firstBucket = Column("le_10us");

        var rows = new List<ProfileRow>();
        foreach (string line in lines)
        {
            int comma = line.IndexOf(',');
            string fileName = line[..comma];
            string[] fields = line[(comma + 1)..].Split(',');
            if (fields.Length < firstBucket + BucketCount)
            {
                continue;
            }

            var buckets = new long[BucketCount];
            for (int i = 0; i < BucketCount; ++i)
            {
                buckets[i] = long.Parse(fields[firstBucket + i], CultureInfo.InvariantCulture);
            }

            rows.Add(new ProfileRow(fileName, GetIntervalStart(fileName, utcOffset), fields[thread], fields[section],
                long.Parse(fields[count], CultureInfo.InvariantCulture), ParseDouble(fields[total]), ParseDouble(fields[p99]),
                ParseDouble(fields[max]), buckets));
        }

        return new ProfileTable(rows);
    }

    // 프로파일 파일 이름의 시각은 서버 PC의 지역 시각이다. 첫 파일이 더미 시작 직전에 오도록 하는 오프셋을 고른다.
    // lines는 Parse와 같은 "파일이름,CSV 행" 형식이다.
    public static TimeSpan DetectUtcOffset(IEnumerable<string> lines, DateTimeOffset runStartUtc)
    {
        string first = lines.Select(line => line[..line.IndexOf(',')]).Order(StringComparer.Ordinal).First();
        foreach (int hours in new[] { 0, 9, -9 })
        {
            DateTimeOffset start = GetIntervalStart(first, TimeSpan.FromHours(hours));
            if (start <= runStartUtc.AddSeconds(120) && runStartUtc - start < TimeSpan.FromHours(6))
            {
                return TimeSpan.FromHours(hours);
            }
        }

        throw new InvalidDataException($"Cannot align profile file {first} to the run start {runStartUtc:O}.");
    }

    // 파일 하나가 맡는 60초 구간의 시작. Profile_20261219_211231_0003 → 21:12:31 + 3분(지역 시각) - utcOffset.
    public static DateTimeOffset GetIntervalStart(string fileName, TimeSpan utcOffset)
    {
        Match match = FileNamePattern().Match(fileName);
        if (!match.Success)
        {
            throw new InvalidDataException($"Unexpected profile file name: {fileName}");
        }

        DateTime local = DateTime.ParseExact(match.Groups[1].Value + match.Groups[2].Value, "yyyyMMddHHmmss",
            CultureInfo.InvariantCulture);
        int index = int.Parse(match.Groups[3].Value, CultureInfo.InvariantCulture);
        return new DateTimeOffset(local, utcOffset).AddMinutes(index).ToUniversalTime();
    }

    // 구간이 [fromUtc, toUtc] 안에 완전히 들어오는 행만 남긴다(경계는 5초 여유).
    public ProfileTable Within(DateTimeOffset fromUtc, DateTimeOffset toUtc)
    {
        TimeSpan slack = TimeSpan.FromSeconds(5);
        return new ProfileTable(Rows.Where(row => row.IntervalStartUtc >= fromUtc - slack
            && row.IntervalStartUtc.AddMinutes(1) <= toUtc + slack).ToList());
    }

    public IEnumerable<ProfileRow> Section(string section, string threadId = ProfileRow.AllThreads)
    {
        return Rows.Where(row => row.Section == section && row.ThreadId == threadId);
    }

    public IEnumerable<string> SectionNames() => Rows.Select(row => row.Section).Distinct().Order(StringComparer.Ordinal);

    public static SectionStats? Aggregate(IEnumerable<ProfileRow> rows)
    {
        List<ProfileRow> list = rows.ToList();
        long count = list.Sum(row => row.Count);
        if (count == 0)
        {
            return null;
        }

        var buckets = new long[BucketCount];
        foreach (ProfileRow row in list)
        {
            for (int i = 0; i < BucketCount; ++i)
            {
                buckets[i] += row.Buckets[i];
            }
        }

        double p99 = double.PositiveInfinity;
        long cumulative = 0;
        for (int i = 0; i < BucketCount; ++i)
        {
            cumulative += buckets[i];
            if (cumulative >= count * 0.99)
            {
                p99 = ProfileRow.BucketUpperUs[i];
                break;
            }
        }

        return new SectionStats(count, list.Sum(row => row.TotalUs) / count, list.Max(row => row.MaxUs), p99,
            list.Sum(row => row.CountOver(5000)), list.Sum(row => row.CountOver(50000)), buckets);
    }

    // 워커별 점유율(%): 스레드 행의 total_us를 60초로 나눈 값. 구간별로 가장 바쁜 워커의 값을 돌려준다.
    public IEnumerable<(DateTimeOffset IntervalStartUtc, double BusyPercent)> MaxWorkerBusyPerInterval(string section)
    {
        return Rows.Where(row => row.Section == section && row.ThreadId != ProfileRow.AllThreads)
            .GroupBy(row => row.IntervalStartUtc)
            .OrderBy(group => group.Key)
            .Select(group => (group.Key, group.Max(row => row.TotalUs) / 60e6 * 100));
    }

    private static double ParseDouble(string text) => double.Parse(text, CultureInfo.InvariantCulture);

    [GeneratedRegex(@"_(\d{8})_(\d{6})_(\d{4})$")]
    private static partial Regex FileNamePattern();
}
