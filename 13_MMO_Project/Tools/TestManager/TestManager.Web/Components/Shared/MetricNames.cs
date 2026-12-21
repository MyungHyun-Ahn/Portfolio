namespace TestManager.Web.Components.Shared;

// 지표 키(영문)를 화면에 보일 한글 이름으로 바꾼다. 키는 그대로 저장하고 화면·복사 표에서만 한글을 쓴다.
// 모르는 키는 키 그대로 보인다. 지표를 더하면 여기에 이름을 더한다.
public static class MetricNames
{
    private static readonly Dictionary<string, string> s_names = new(StringComparer.Ordinal)
    {
        ["dummy.bots"] = "더미 봇 수",
        ["dummy.exit_nonzero"] = "비정상 종료한 더미 프로세스",
        ["dummy.failures"] = "더미 실패",
        ["dummy.hunt.hits"] = "사냥 명중",
        ["dummy.hunt.kills"] = "사냥 처치",
        ["dummy.hunt.kills_per_min"] = "분당 처치",
        ["dummy.move.abandoned"] = "이동 응답 포기",
        ["dummy.move.rejected"] = "이동 거절",
        ["dummy.move.requested"] = "이동 요청",
        ["dummy.move.resp_max_ms"] = "이동 응답 최대",
        ["dummy.move.resp_mean_ms"] = "이동 응답 평균",
        ["dummy.move.sync"] = "이동 보정 통지",
        ["dummy.move.unanswered"] = "이동 무응답",
        ["dummy.reconnect.abrupt"] = "재접속 (강제 끊기)",
        ["dummy.reconnect.failures"] = "재접속 실패",
        ["dummy.reconnect.graceful"] = "재접속 (정상 종료)",
        ["dummy.reconnect.ready"] = "재접속 완료",
        ["dummy.reconnect.started"] = "재접속 시작",
        ["dummy.reconnect.started_per_min"] = "분당 재접속 시작",
        ["dummy.skill.abandoned"] = "스킬 응답 포기",
        ["dummy.skill.requested"] = "스킬 요청",
        ["dummy.skill.resp_max_ms"] = "스킬 응답 최대",
        ["dummy.skill.resp_mean_ms"] = "스킬 응답 평균",
        ["dummy.skill.unanswered"] = "스킬 무응답",
        ["dummy.view.drift_exceeded"] = "화면 오차 초과",
        ["dummy.view.drift_max_cm"] = "화면 오차 최대",
        ["dummy.view.inconsistencies"] = "시야 불일치",
        ["dummy.view.visible_bot_max"] = "시야 안 봇 최대",
        ["dummy.view.visible_bot_mean"] = "시야 안 봇 평균",
        ["server.flush_send.max_ms"] = "모아 보내기(FlushSend) 최대",
        ["server.frame_delay.max_ms"] = "프레임 시작 지연 최대",
        ["server.frame_delay.mean_ms"] = "프레임 시작 지연 평균",
        ["server.frame_delay.over_50ms"] = "50 ms 넘게 밀린 프레임",
        ["server.log.error"] = "서버 로그 Error",
        ["server.log.warning"] = "서버 로그 Warning",
        ["server.map_update.max_ms"] = "맵 업데이트 최대",
        ["server.map_update.mean_ms"] = "맵 업데이트 평균",
        ["server.map_update.over_50ms"] = "맵 업데이트 50 ms 초과",
        ["server.monster_kills_per_h"] = "몬스터 처치 (시간당)",
        ["server.monsters_alive"] = "살아 있는 몬스터",
        ["server.nic_sent_mb_per_s"] = "NIC 송신",
        ["server.nic_received_mb_per_s"] = "NIC 수신",
        ["server.nic_mb_per_s"] = "NIC 송수신 합계",
        ["server.private_mb"] = "서버 메모리 (Private)",
        ["server.process_cpu_pct"] = "서버 프로세스 CPU",
        ["server.sent_packets_per_s"] = "송신 패킷 (초당)",
        ["server.sessions"] = "서버 세션",
        ["server.sessions.remaining_after_stop"] = "더미 종료 뒤 남은 세션",
        ["server.tcp_retrans_per_s"] = "서버 TCP 재전송 (초당)",
        ["server.worker_busy.max_pct"] = "워커 사용률 최대",
        ["wpr.samples"] = "WPR 서버 CPU 표본 수",
    };

    // WPR 함수 지표(wpr.<함수>.incl_pct|self_pct)의 이름. 값은 GameServer 프로세스 CPU 표본 대비 %다.
    private static readonly Dictionary<string, string> s_wprFunctions = new(StringComparer.Ordinal)
    {
        ["iocp_worker"] = "IOCP 워커 스레드",
        ["contents_worker"] = "콘텐츠 워커 스레드",
        ["map_update"] = "맵 업데이트(CMap::OnUpdate)",
        ["move_player_sector"] = "섹터 이동 통지(movePlayerSector)",
        ["send_to_view"] = "시야 안 송신(SendToPlayersInView)",
        ["send_to_players"] = "여러 명 송신(SendPacketToPlayers)",
        ["send_packet"] = "송신 큐 넣기(sendPacket)",
        ["send_queue_node_alloc"] = "송신 큐 노드 할당",
        ["post_send"] = "WSASend 걸기(PostSend)",
    };

    // 패킷 캡처 지표(capture.<PC>.<방향>.<이름>)의 이름.
    private static readonly Dictionary<string, string> s_captureNames = new(StringComparer.Ordinal)
    {
        ["frames_per_s"] = "프레임 (초당)",
        ["mb_per_s"] = "IP 바이트",
        ["retrans_per_s"] = "재전송 (초당)",
        ["lost_segment_per_s"] = "유실 세그먼트 (초당)",
        ["dup_ack_per_s"] = "중복 ACK (초당)",
    };

    // 네트워크 모니터 지표(network.<PC>.<이름>)의 이름.
    private static readonly Dictionary<string, string> s_networkNames = new(StringComparer.Ordinal)
    {
        ["nic_rx_disc.total"] = "NIC 수신 드롭 합계",
        ["nic_tx_disc.total"] = "NIC 송신 드롭 합계",
        ["tcp_retrans_per_s"] = "TCP 재전송 (초당)",
        ["ts_recv_mb_per_s"] = "Tailscale 수신",
        ["ts_sent_mb_per_s"] = "Tailscale 송신",
        ["ts_tx_drop_per_s"] = "Tailscale 송신 드롭 (초당)",
    };

    private static readonly Dictionary<string, string> s_nodes = new(StringComparer.Ordinal)
    {
        ["game"] = "게임 서버 PC",
        ["build"] = "빌드 PC",
        ["dummy"] = "더미 PC",
    };

    // 패킷 핸들러 지표(server.packet.<패킷>.<이름>)의 이름과 패킷 설명.
    private static readonly Dictionary<string, string> s_packetStats = new(StringComparer.Ordinal)
    {
        ["count"] = "처리 횟수",
        ["mean_us"] = "평균 처리 시간",
        ["p99_us"] = "p99 처리 시간",
        ["max_us"] = "최대 처리 시간",
        ["over_5ms"] = "5 ms 초과",
    };

    private static readonly Dictionary<string, string> s_packets = new(StringComparer.Ordinal)
    {
        ["ReqLogin"] = "로그인",
        ["ReqMoveStart"] = "이동 시작",
        ["ReqSkill"] = "스킬",
        ["ReqWorldMove"] = "맵 이동",
        ["ReqWorldMoveCompletion"] = "맵 이동 완료",
    };

    // 시계열에서 만든 스칼라의 뒤붙이(server.sessions.avg 등).
    private static readonly (string Suffix, string Name)[] s_suffixes =
    [
        (".first_hour_avg", "처음 1시간 평균"),
        (".last_hour_avg", "마지막 1시간 평균"),
        (".avg", "평균"),
        (".max", "최대"),
    ];

    // 지표 그래프 목록의 폴더(키 앞 두 마디) 이름.
    private static readonly Dictionary<string, string> s_groups = new(StringComparer.Ordinal)
    {
        ["server"] = "서버",
        ["server.map_update"] = "서버 · 맵 업데이트",
        ["server.frame_delay"] = "서버 · 프레임 지연",
        ["server.worker_busy"] = "서버 · 워커",
        ["dummy"] = "더미",
        ["dummy.hunt"] = "더미 · 사냥",
        ["dummy.move"] = "더미 · 이동",
        ["dummy.skill"] = "더미 · 스킬",
        ["dummy.view"] = "더미 · 시야",
        ["dummy.reconnect"] = "더미 · 재접속",
    };

    public static string Label(string key)
    {
        if (s_names.TryGetValue(key, out string? name))
        {
            return name;
        }

        foreach ((string suffix, string suffixName) in s_suffixes)
        {
            if (key.EndsWith(suffix, StringComparison.Ordinal)
                && s_names.TryGetValue(key[..^suffix.Length], out string? baseName))
            {
                return baseName + " " + suffixName;
            }
        }

        string[] parts = key.Split('.');
        if (parts.Length >= 3 && parts[0] == "network")
        {
            string node = s_nodes.GetValueOrDefault(parts[1], parts[1]);
            string rest = string.Join('.', parts[2..]);
            if (s_networkNames.TryGetValue(rest, out string? networkName))
            {
                return $"{node} {networkName}";
            }

            foreach ((string suffix, string suffixName) in s_suffixes)
            {
                if (rest.EndsWith(suffix, StringComparison.Ordinal)
                    && s_networkNames.TryGetValue(rest[..^suffix.Length], out networkName))
                {
                    return $"{node} {networkName} {suffixName}";
                }
            }
        }

        if (parts.Length == 4 && parts[0] == "server" && parts[1] == "packet" && s_packetStats.TryGetValue(parts[3], out string? stat))
        {
            string packet = s_packets.TryGetValue(parts[2], out string? packetName) ? $"{parts[2]}({packetName})" : parts[2];
            return $"패킷 {packet} {stat}";
        }

        if (parts.Length == 3 && parts[0] == "wpr" && s_wprFunctions.TryGetValue(parts[1], out string? wprName))
        {
            return $"WPR {wprName} {(parts[2] == "incl_pct" ? "포함" : "자기")} 비율";
        }

        if (parts.Length >= 3 && parts[0] == "capture")
        {
            string node = s_nodes.GetValueOrDefault(parts[1], parts[1]);
            if (parts.Length == 3 && parts[2] == "dropped")
            {
                return $"캡처 {node} 캡처 드롭";
            }

            if (parts.Length == 4 && s_captureNames.TryGetValue(parts[3], out string? captureName))
            {
                return $"캡처 {node} {(parts[2] == "down" ? "서버→클라" : "클라→서버")} {captureName}";
            }
        }

        if (parts.Length == 3 && parts[0] == "server" && parts[1] == "log")
        {
            return $"서버 로그 {parts[2]}";
        }

        return key;
    }

    public static string Group(string group)
    {
        if (s_groups.TryGetValue(group, out string? name))
        {
            return name;
        }

        string[] parts = group.Split('.');
        return parts.Length == 2 && parts[0] == "network" ? "네트워크 · " + s_nodes.GetValueOrDefault(parts[1], parts[1]) : group;
    }

    // 필터 입력이 키나 한글 이름에 들어 있는지.
    public static bool Matches(string key, string filter) => filter.Length == 0
        || key.Contains(filter, StringComparison.OrdinalIgnoreCase) || Label(key).Contains(filter, StringComparison.OrdinalIgnoreCase);
}
