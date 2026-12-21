using System.Globalization;
using System.Text.RegularExpressions;

namespace TestManager.Core.Sources;

// 한 방향의 패킷 수치(캡처 구간 합계). Bytes는 IP 패킷 길이 합이다(Tailscale 어댑터라 WireGuard 바깥 헤더는 없다).
public sealed record PacketDirection(long Frames, long Bytes, long Retransmissions, long LostSegments, long DuplicateAcks);

// 노드 하나의 패킷 캡처 요약. Run_Capture가 남긴 tshark io,stat 출력과 dumpcap 출력에서 읽는다.
// Down은 서버 → 클라이언트(ip.src가 서버), Up은 클라이언트 → 서버다.
public sealed partial class PacketCaptureStats
{
    private PacketCaptureStats(double seconds, PacketDirection down, PacketDirection up, long received, long dropped)
    {
        Seconds = seconds;
        Down = down;
        Up = up;
        Received = received;
        Dropped = dropped;
    }

    public double Seconds { get; }
    public PacketDirection Down { get; }
    public PacketDirection Up { get; }
    // dumpcap이 받은 패킷 수와 놓친 패킷 수(캡처 쪽 드롭, 0이 아니면 수치가 모자랄 수 있다).
    public long Received { get; }
    public long Dropped { get; }

    // io,stat 열 순서는 Run_Capture.Jenkinsfile과 같다:
    //   1·2 방향별 전체, 3·4 재전송, 5·6 유실 세그먼트, 7·8 중복 ACK (각 Frames|Bytes)
    public static PacketCaptureStats Parse(string ioStat, string dumpcap)
    {
        string row = ioStat.Replace("\r\n", "\n").Split('\n').FirstOrDefault(line => line.Contains("<>", StringComparison.Ordinal))
            ?? throw new InvalidDataException("tshark io,stat output has no interval row.");
        string[] cells = row.Split('|', StringSplitOptions.TrimEntries | StringSplitOptions.RemoveEmptyEntries);
        if (cells.Length != 17)
        {
            throw new InvalidDataException($"Unexpected tshark io,stat row ({cells.Length} cells): {row}");
        }

        double seconds = double.Parse(cells[0][(cells[0].IndexOf("<>", StringComparison.Ordinal) + 2)..], CultureInfo.InvariantCulture);
        long[] values = cells.Skip(1).Select(cell => long.Parse(cell, CultureInfo.InvariantCulture)).ToArray();
        PacketDirection Direction(int index) => new(values[index * 2], values[index * 2 + 1], values[4 + index * 2], values[8 + index * 2],
            values[12 + index * 2]);

        Match counts = DumpcapPattern().Match(dumpcap);
        return new PacketCaptureStats(seconds, Direction(0), Direction(1),
            counts.Success ? long.Parse(counts.Groups[1].Value, CultureInfo.InvariantCulture) : 0,
            counts.Success ? long.Parse(counts.Groups[2].Value, CultureInfo.InvariantCulture) : 0);
    }

    // Packets received/dropped on interface 'Tailscale': 123/0 (pcap:0/dumpcap:0/flushed:0/ps_ifdrop:0) (100.0%)
    [GeneratedRegex(@"received/dropped on interface '[^']*': (\d+)/(\d+)")]
    private static partial Regex DumpcapPattern();
}
