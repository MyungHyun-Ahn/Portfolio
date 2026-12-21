using System.Globalization;
using System.Text;
using TestManager.Core.Model;
using TestManager.Core.Sources;

namespace TestManager.Core.Storage;

// 실행 폴더의 프로파일러 결과(CProfiler 측정 자리 전체).
//   profile.csv          모든 스레드 합계, 분 단위(t_s = 그 분의 시작, 실행 시작 기준 초)
//   profile_threads.csv  스레드별 합계, 집계 구간(측정 구간) 전체
// 열: 위치 열 뒤에 count,total_us,p99_us,max_us와 히스토그램 14칸(le_10us ~ over_100000us)을 둔다.
public static class ProfileFiles
{
    public const string MinutesFileName = "profile.csv";
    public const string ThreadsFileName = "profile_threads.csv";

    private const string ValueHeader =
        "count,total_us,p99_us,max_us,le_10us,le_25us,le_50us,le_100us,le_250us,le_500us,le_1000us,le_2500us,le_5000us,"
        + "le_10000us,le_25000us,le_50000us,le_100000us,over_100000us";

    private static readonly UTF8Encoding s_utf8 = new(encoderShouldEmitUTF8Identifier: false);

    public static void Save(RunStore store, RunDocument run, ProfileTable profile)
    {
        string directory = store.GetRunDirectory(run.ScenarioId, run.RunId);
        Directory.CreateDirectory(directory);

        var minutes = new StringBuilder("t_s,section," + ValueHeader + "\r\n");
        foreach (ProfileRow row in profile.Rows.Where(row => row.ThreadId == ProfileRow.AllThreads)
                     .OrderBy(row => row.IntervalStartUtc).ThenBy(row => row.Section, StringComparer.Ordinal))
        {
            int seconds = (int)Math.Round((row.IntervalStartUtc - run.Window.StartUtc).TotalSeconds);
            minutes.Append(seconds.ToString(CultureInfo.InvariantCulture)).Append(',').Append(row.Section).Append(',');
            AppendValues(minutes, row.Count, row.TotalUs, row.P99Us, row.MaxUs, row.Buckets);
        }

        File.WriteAllText(Path.Combine(directory, MinutesFileName), minutes.ToString(), s_utf8);

        // 스레드별 값은 집계 구간만 합친다. 분 단위로 두면 6시간 실행에서 파일이 열 배로 커진다.
        DateTimeOffset from = run.Window.StartUtc.AddSeconds(run.Window.MeasureFromSeconds);
        DateTimeOffset to = run.Window.StartUtc.AddSeconds(run.Window.MeasureToSeconds);
        var threads = new StringBuilder("thread_id,section," + ValueHeader + "\r\n");
        foreach (IGrouping<(string Thread, string Section), ProfileRow> group in profile.Within(from, to).Rows
                     .Where(row => row.ThreadId != ProfileRow.AllThreads)
                     .GroupBy(row => (row.ThreadId, row.Section))
                     .OrderBy(group => group.Key.Section, StringComparer.Ordinal)
                     .ThenBy(group => group.Key.ThreadId, StringComparer.Ordinal))
        {
            if (ProfileTable.Aggregate(group) is not SectionStats stats)
            {
                continue;
            }

            threads.Append(group.Key.Thread).Append(',').Append(group.Key.Section).Append(',');
            AppendValues(threads, stats.Count, stats.MeanUs * stats.Count, stats.P99UpperUs, stats.MaxUs, stats.Buckets);
        }

        File.WriteAllText(Path.Combine(directory, ThreadsFileName), threads.ToString(), s_utf8);
    }

    // 분 단위 표. 행의 IntervalStartUtc는 실행 시작 + t_s다. 파일이 없으면 null.
    public static ProfileTable? LoadMinutes(RunStore store, RunDocument run)
    {
        string path = Path.Combine(store.GetRunDirectory(run.ScenarioId, run.RunId), MinutesFileName);
        if (!File.Exists(path))
        {
            return null;
        }

        return new ProfileTable(File.ReadLines(path, s_utf8).Skip(1).Where(line => line.Length != 0)
            .Select(line => line.Split(','))
            .Select(fields => ParseRow(fields, run.Window.StartUtc.AddSeconds(int.Parse(fields[0], CultureInfo.InvariantCulture)),
                ProfileRow.AllThreads))
            .ToList());
    }

    // 스레드별 표(집계 구간 합계). 파일이 없으면 null.
    public static ProfileTable? LoadThreads(RunStore store, RunDocument run)
    {
        string path = Path.Combine(store.GetRunDirectory(run.ScenarioId, run.RunId), ThreadsFileName);
        if (!File.Exists(path))
        {
            return null;
        }

        DateTimeOffset from = run.Window.StartUtc.AddSeconds(run.Window.MeasureFromSeconds);
        return new ProfileTable(File.ReadLines(path, s_utf8).Skip(1).Where(line => line.Length != 0)
            .Select(line => line.Split(','))
            .Select(fields => ParseRow(fields, from, fields[0]))
            .ToList());
    }

    private static ProfileRow ParseRow(string[] fields, DateTimeOffset intervalStartUtc, string threadId)
    {
        var buckets = new long[ProfileRow.BucketUpperUs.Length];
        for (int i = 0; i < buckets.Length; ++i)
        {
            buckets[i] = long.Parse(fields[6 + i], CultureInfo.InvariantCulture);
        }

        return new ProfileRow("", intervalStartUtc, threadId, fields[1], long.Parse(fields[2], CultureInfo.InvariantCulture),
            Parse(fields[3]), Parse(fields[4]), Parse(fields[5]), buckets);
    }

    private static void AppendValues(StringBuilder builder, long count, double totalUs, double p99Us, double maxUs, long[] buckets)
    {
        builder.Append(count.ToString(CultureInfo.InvariantCulture)).Append(',')
            .Append(Format(totalUs)).Append(',')
            .Append(double.IsFinite(p99Us) ? Format(p99Us) : "inf").Append(',')
            .Append(Format(maxUs));
        foreach (long bucket in buckets)
        {
            builder.Append(',').Append(bucket.ToString(CultureInfo.InvariantCulture));
        }

        builder.Append("\r\n");
    }

    private static string Format(double value) => value.ToString("0.#", CultureInfo.InvariantCulture);

    private static double Parse(string text) => text == "inf" ? double.PositiveInfinity : double.Parse(text, CultureInfo.InvariantCulture);
}
