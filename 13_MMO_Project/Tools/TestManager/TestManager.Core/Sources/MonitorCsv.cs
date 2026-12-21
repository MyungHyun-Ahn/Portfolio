using System.Globalization;

namespace TestManager.Core.Sources;

// 세 PC 네트워크 모니터(mon.ps1)가 3초마다 남기는 CSV(<노드>_mon.csv)를 읽는다.
// 열: utc(HH:mm:ss),conn,retrans_s,...,ts_sent_MBs,ts_recv_MBs,rx_disc,tx_disc,ts_tx_disc,ts_rx_disc,...
// utc 열에는 날짜가 없으므로 실행 시작 시각을 기준으로 날짜를 붙이고, 자정을 넘기면 하루를 더한다.
public sealed class MonitorCsv
{
    private readonly string[] m_columns;
    private readonly List<(DateTimeOffset TimeUtc, string[] Fields)> m_rows;

    private MonitorCsv(string[] columns, List<(DateTimeOffset, string[])> rows)
    {
        m_columns = columns;
        m_rows = rows;
    }

    public static MonitorCsv Parse(string text, DateTimeOffset runStartUtc)
    {
        string[] lines = text.Replace("\r\n", "\n").Split('\n', StringSplitOptions.RemoveEmptyEntries);
        string[] columns = lines[0].Split(',');
        var rows = new List<(DateTimeOffset, string[])>();
        DateTimeOffset day = new(runStartUtc.UtcDateTime.Date, TimeSpan.Zero);
        TimeSpan previous = TimeSpan.Zero;
        foreach (string line in lines.Skip(1))
        {
            string[] fields = line.Split(',');
            if (!TimeSpan.TryParseExact(fields[0], @"hh\:mm\:ss", CultureInfo.InvariantCulture, out TimeSpan time))
            {
                continue;
            }

            if (rows.Count > 0 && time < previous)
            {
                day = day.AddDays(1);
            }

            previous = time;
            rows.Add((day + time, fields));
        }

        return new MonitorCsv(columns, rows);
    }

    public bool HasColumn(string column) => Array.IndexOf(m_columns, column) >= 0;

    public IReadOnlyList<(DateTimeOffset TimeUtc, double Value)> Column(string column)
    {
        int index = Array.IndexOf(m_columns, column);
        if (index < 0)
        {
            return [];
        }

        return m_rows.Where(row => row.Fields.Length > index && row.Fields[index].Length > 0)
            .Select(row => (row.TimeUtc, double.Parse(row.Fields[index], CultureInfo.InvariantCulture)))
            .ToList();
    }
}
