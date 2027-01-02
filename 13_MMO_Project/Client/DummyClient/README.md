# DummyClient (게임 더미 클라이언트)

GameServer에 봇 여러 명을 접속시켜 로그인 → 월드 입장 → 이동 → 재접속을 반복하며, 기능 검증과 부하 관측 결과를 파일로 남기는 콘솔 프로그램이다. 시험 도구지만 게임에 기능과 패킷이 추가될 때마다 행동을 붙여 계속 키운다.

- 설계와 결정 기록: [017 더미 클라이언트 계획](../../Docs/Plan/Server/017_더미_클라이언트_계획.md)
- 요청·응답 처리는 UE 클라이언트와 같은 공용 `Game::GameClient`(`Client/GameClientLib`)를 상속해 쓴다(규칙 003). 더미 전용 정책만 이 프로젝트에 둔다.
- 채팅 서버용 더미(`Tests/Chatting/DummyClient`)와는 별개다. 코드를 공유하지 않는다.

## 빌드

- 솔루션: `Client/MMO_Dummy.sln` (x64 Debug·Release). `DummyClient`, `GameClientLib`, `ClientNetworkLib`, `NetworkCommonLib`, `GameCoreLib`, `MHLib`이 들어 있다.
- 출력: `Build/Client/<구성>/DummyClient/`
- 빌드 후 실행 파일 옆에 다음이 복사된다.
  - `DummyClientConfig.conf`
  - 클라이언트 게임 데이터 `Data/Client/` (`GameData/Generated/Data/Client`에서 복사)
- 경고 수준은 W4이고 경고를 오류로 처리한다. 포팅 코드(MHLib) 헤더 경고는 `pch.h`에서만 끈다.

## 실행

1. GameServer를 먼저 띄운다(`Build/Server/<구성>/GameServer/GameServer.exe`, 루프백 `127.0.0.1:26011`).
2. `Build/Client/<구성>/DummyClient/DummyClient.exe`를 실행한다. 인자는 없고, 실행 파일 옆의 `DummyClientConfig.conf`를 읽는다.
3. 끝나면 실행 파일 옆 `DummyReports/<run_id>/RunSummary.json`에 결과가 남는다. 로그 파일은 `LogFile/` 아래에 쌓인다.

설정을 바꿔 여러 번 돌릴 때는 실행 파일, 설정 파일, `Data/` 폴더를 다른 폴더로 복사해서 돌리면 프로젝트 설정을 건드리지 않아도 된다.

### 종료 코드

| 코드 | 의미 |
| --- | --- |
| 0 | 정상. 모든 봇이 처음 `Ready`에 도달했고 실패가 0건이다. |
| 1 | 검증 실패. 실패 사유와 샘플(최대 16개)은 결과 파일의 `failures`에 있다. |
| 2 | 설정 오류 또는 게임 데이터 로드 실패. 접속을 시작하지 않는다. |

### 동시 접속 한도

- 마을 맵 한 인스턴스의 정원은 1000명(`Map.csv` `MaxUserCount`)이다. 넘으면 새 인스턴스로 들어가 서로 보이지 않는다.
- GameServer 동시 접속은 `MAX_SESSION_COUNT`(5000)까지다.
- 봇을 한꺼번에 넣으면 스폰 지점 한 시야에 몰린다. 수백 명 이상은 `CONNECT_ATTEMPTS_PER_INTERVAL`을 낮춰 천천히 넣는다(한 시야 512명을 넘으면 송신·수신 대기열 상한으로 끊긴다).
- UE로 같은 맵에 직접 들어가 보려면 봇을 99명 이하로 둔다. 봇과 사람은 닉네임 접두사(`BOT_PREFIX`)로 구분한다.

## 설정 (`DummyClientConfig.conf`, UTF-16LE BOM)

키가 없으면 기본값을 쓴다. 범위를 벗어나거나 형식이 틀리면 종료 코드 2로 끝난다.

### `DummyClient:` 공통

| 키 | 기본값 | 의미 |
| --- | --- | --- |
| `IP`, `PORT` | 필수 | 서버 주소. 루프백(127.x.x.x)만 허용한다. |
| `CLIENT_COUNT` | `1` | 봇 수 |
| `BOT_PREFIX` | `BOT_` | 로그인 ID = 접두사 + 5자리 번호(예: `BOT_00001`). 영문·숫자·`_`, 합쳐서 20자 이하 |
| `ACCOUNT_BASE` | `1` | 첫 봇 번호. 마지막 번호가 99999를 넘으면 오류 |
| `APP_WORKER_COUNT` | `1` | 봇을 나눠 맡는 앱 워커 스레드 수(1~16) |
| `CONNECT_INTERVAL_MS`, `CONNECT_ATTEMPTS_PER_INTERVAL` | `100`, `50` | 접속 분산. 모든 워커가 주기마다 이 한도를 나눠 쓴다(재접속 포함). |
| `CONNECT_TIMEOUT_MS`, `LOGIN_TIMEOUT_MS`, `WORLD_ENTRY_TIMEOUT_MS` | `5000` | 단계별 기한 |
| `DRAIN_TIMEOUT_MS` | `5000` | 종료 정리(입장·미응답 정리)와 연결 종료 대기에 각각 적용. 정상 종료 재접속의 대기 한도로도 쓴다. |
| `TICK_INTERVAL_MS` | `1` | 앱 워커가 한 바퀴 돌고 쉬는 시간 |
| `MOVE_TICK_MS` | `50` | 본인·주변 이동을 진행하고 보이는 인원 표본을 뜨는 간격. 한 구간 안에서는 직선 등속 이동이라 서버 `CONTENTS_FPS`와 같을 필요는 없다. 본인은 꺾일 때마다 최대 이 간격만큼 늦어진다. |
| `RUN_DURATION_MS` | `60000` | 프로세스 시작부터 새 접속·요청을 멈추고 정리를 시작할 때까지의 시간 |
| `TEST_MODE` | `Consistency` | 시험 목적. `Consistency`는 품질 실패도 실패로 끝내고, `Load`는 품질 실패를 세기만 하고 끝까지 같은 부하를 유지한다. 정합성 실패는 두 모드 모두 실패로 끝낸다(아래 "실패 분류"). 그 밖의 값이면 `config_test_mode_invalid`. |
| `FIELD_MAP_ID` | `0` | 0이 아니면 첫 입장(마을)을 마친 뒤 이 맵으로 한 번 옮긴다(필드는 `2`). 마을에서는 행동을 시작하지 않고 바로 옮기며, 재접속하거나 마을에서 부활할 때마다 다시 마을을 거쳐 옮긴다. 0이면 마을에 머문다. 배포 설정은 `2`다. |
| `REVIVE_IN_PLACE` | `0` | 죽은 봇이 살아나는 방법. 0이면 부활 대기 시간(`GlobalKey` 7, 5초) 뒤 마을에서 살아나 다시 `FIELD_MAP_ID`로 간다. 죽을 때마다 맵 이동이 두 번 생긴다. 1이면 부활 아이템을 쓴 것으로 하고 그 자리에서 바로 살아난다. |

### `Move:` 이동 행동

| 키 | 기본값 | 의미 |
| --- | --- | --- |
| `ENABLED` | `1` | 0이면 이동하지 않고 서 있는다. |
| `MOVE_MIN_DISTANCE_CM`, `MOVE_MAX_DISTANCE_CM` | `300`, `1500` | 한 번 클릭할 목적지까지의 직선거리. 맵 밖이나 장애물이면 가장 가까운 땅으로 옮긴다. |
| `DECISION_INTERVAL_MS` | `500` | 이동 중 정지·방향 전환 판정 간격 |
| `REDIRECT_PROBABILITY_BPS` | `2000` | 판정마다 방향을 바꿀 확률(10000 = 100 %) |
| `STOP_PROBABILITY_BPS` | `1000` | 판정마다 그 자리에서 멈출 확률(`ReqMoveStop`). 멈춘 뒤에는 도착과 같이 쉰다. 방향 전환 확률과의 합은 10000 이하다. |
| `IDLE_MIN_MS`, `IDLE_MAX_MS` | `500`, `2000` | 도착 후 다음 클릭까지 쉬는 시간 |
| `AREA_RADIUS_CM` | `0` | 0보다 크면 입장 위치 중심 반경(cm) 안에서만 목적지를 고른다(면적 균등). 최소·최대 거리 대신 쓰며, 봇을 한곳에 모아 두는 밀집 시험용이다. |
| `SELF_SPEED_PERCENT` | `100` | 자기 이동 속도 비율(10~1000). 100이 아니면 서버와 일부러 어긋나게 걸어 보정(`NotiMoveSync`) 경로를 시험한다. 주변 객체 이동 속도도 같이 바뀐다. |

### `Hunt:` 사냥 행동

| 키 | 기본값 | 의미 |
| --- | --- | --- |
| `ENABLED` | `0` | 1이면 사냥한다. `Move:`와 함께 켤 수 없고(이동 요청이 엉킨다) `FIELD_MAP_ID`가 0이 아니어야 한다. |
| `TARGET_SEARCH_INTERVAL_MS` | `1000` | 대상이 없을 때(죽었거나 시야에 몬스터가 없을 때) 다시 찾는 간격 |
| `SKILL_IDS` | 없음 | 쓸 스킬 ID(쉼표 구분, 예: `1,2,3,4,5,6`). 켜면 필수다. 빈 칸·숫자 아닌 값·0·중복은 설정 오류, 스킬 표에 없는 ID는 `config_hunt_skill_unknown`이다. 스킬이 늘면 여기에만 더한다. |

1. 대상 찾기: 대상이 없으면 시야 안의 살아 있는 몬스터 하나를 무작위로 골라 그 좌표로 걸어간다(`RequestSelfMove`). 대상은 죽어야 바꾼다. 죽은 몬스터는 서버가 바로 맵에서 빼므로 시야에서 사라진 것도 죽은 것으로 본다. 시야에 몬스터가 없거나 이동을 보내지 못하면(앞 스킬의 이동 잠금) `TARGET_SEARCH_INTERVAL_MS` 뒤에 다시 찾는다.
2. 따라가기: 목적지(서 있으면 지금 자리)에서 대상까지가 `SKILL_IDS`에서 가장 짧은 사거리(지금 목록이면 베기 250 cm)보다 멀면, 대상의 지금 자리로 목적지를 다시 잡는다. 대상이 달아나거나 마주 와도 같다. 그 안에서 움직이는 동안에는 새로 요청하지 않아, 시간 간격을 두지 않고 거리만으로 요청을 줄인다. 횟수의 상한은 없다. 걷다가 스킬을 써서 서면 목적지가 없어지므로 바로 다시 따라갈 수 있고, 길이 꺾이면 구간마다 요청이 하나씩 더 나간다.
3. 스킬 사용: 대상이 가장 짧은 사거리 안에 있으면 걷는 중이어도 시도한다. 간격은 `SKILL_IDS`에서 가장 짧은 쿨타임(지금 목록이면 베기 800 ms)이다. 시도마다 무작위 위치부터 차례로 공용 `RequestSkill`을 불러 처음 보내진 스킬 하나를 쓴다. 대상 지정 스킬은 대상 ID를, 나머지는 대상 좌표를 조준점으로 넘긴다. 쿨타임·시전 중·사거리 밖·예측 대상 없음이면 공용 코드가 보내지 않는다. 이동 잠금이 있는 스킬이면 쓰는 순간 그 자리에 선다.
4. 박자 분산: 이미 닿는 대상을 여러 봇이 함께 골라도 같은 순간에 쓰지 않도록, 대상을 고른 뒤 0~간격 사이의 무작위 시각까지는 쓰지 않는다. 걸어가는 동안 그 시각이 지나므로, 멀리 있던 대상에게는 닿는 순간 바로 쓴다.

스킬 거절은 `skill_rejections`에 사유별로 세고 실패로 보지 않는다. 지연이 흔들리면 쿨타임·시전 중 검사에서 정상 요청도 거절될 수 있다. 응답이 없는 요청은 이동과 같이 정상 재접속·실행 끝 정리에서 기다리고, 끝내 오지 않으면 `skill_response_missing` 실패다. 스킬 요청·응답·타격은 `CSkillValidator`가, 이동 응답은 `CMoveValidator`가 이동 행동과 같이 검증한다.

### `View:` 시야 검증

| 키 | 기본값 | 의미 |
| --- | --- | --- |
| `ENABLED` | `1` | 봇마다 시야 검증기(`CViewValidator`)를 붙인다. 시야 통지 수신 수·보이는 객체 수를 집계하고, 보이는 목록과 모순되는 통지는 실패로 본다. |
| `OBSERVER_DRIFT_CHECK` | `1` | 관찰자 화면 오차 측정. 보이는 봇의 이동 시작·정지 통지를 받을 때, 그때까지 시뮬레이션하던 좌표와 통지 좌표의 거리를 잰다. 이동 시작에서는 시작 좌표까지 걸어갈 거리도 섞인다. 사람 캐릭터는 재지 않는다. |
| `OBSERVER_DRIFT_LIMIT_CM` | `300` | 화면 오차 한도. 넘으면 `observer_drift_exceeded` 실패(`TEST_MODE = Load`면 `view.observer_drift_cm.exceeded`만 센다). 루프백 기준선은 대부분 0, 최대 약 45 cm다. |

봇·사람 구분은 대상 닉네임이 `BOT_PREFIX`로 시작하는지로 한다(봇 캐릭터의 닉네임은 로그인 ID다).

### `Reconnect:` 재접속

| 키 | 기본값 | 의미 |
| --- | --- | --- |
| `DISCONNECT_INTERVAL_MS` | `1000` | 끊는 주기 |
| `DISCONNECT_COUNT_PER_INTERVAL` | `0` | 주기마다 끊을 봇 수. 0이면 재접속하지 않는다. |
| `DISCONNECT_MODE` | `Graceful` | `Graceful`: 새 이동을 멈추고 미응답이 0이 되면 닫기. `Abrupt`: 이동 중이어도 바로 닫기(남은 요청은 `abandoned`). `Mixed`: 번갈아 반씩 |

끊긴 봇은 종료 이벤트를 처리한 뒤 같은 로그인 ID로 다시 접속 → 로그인 → 월드 입장을 거쳐 `Ready`가 된다. 실행 기한이 지나면 새로 끊지 않고, 시작하지 않은 재접속도 하지 않는다.

### `ClientNetwork:` 네트워크

| 키 | 기본값 | 의미 |
| --- | --- | --- |
| `WORKER_COUNT` | `1` | 네트워크 IOCP 워커 스레드 |
| `RECV_BUFFER_BYTES` | `4096` | 수신 버퍼 |
| `MAX_QUEUED_PACKET_COUNT` | `4000` | 앱이 아직 꺼내지 않은 수신 패킷 수 상한. 넘으면 끊는다. GameServer `MAX_PENDING_SEND_COUNT`와 같게 둔다 |
| `PACKET_MODE` | `Net` | `Lan`(평문) 또는 `Net`(암호화·체크섬). GameServer와 같아야 한다. 지금 배포 설정은 `Lan`이다. |

## 결과 파일 (`RunSummary.json`)

| 항목 | 내용 |
| --- | --- |
| `settings` | 실행에 쓴 설정 전체(`test_mode`, `move`, `field_map_id`, `revive_in_place`, `hunt`, `view`, `reconnect` 포함) |
| `stages` | 단계별 누적 진입 수. 재접속하면 다시 센다. |
| `move` | 이동 요청·방향 전환·정지(`stopped`)·도착·응답·거절, 죽은 뒤에 받은 거절(`rejected_by_death`, 거절에 넣지 않으며 실패가 아님), 대기 요청 없는 응답(`unexpected_responses`), 미응답(`unanswered`), 강제 종료로 버린 요청(`abandoned`), Sync 수신·적용·이동 1000건당 비율, 응답 시간(ms) 분포, 보정 거리(cm) 분포 |
| `view` | 시야 통지 수신 수(`spawns`, `despawns`, `move_starts`, `move_stops`, 각각 봇·사람·몬스터), 고정 스텝마다 뜬 보이는 객체 수 표본의 평균·최대(`visible_mean`, `visible_max`), 일관성 오류 종류별 수(`inconsistencies`), 같은 닉네임이 서로 다른 객체로 동시에 보이게 된 횟수(`duplicate_nickname_visible`, 자기 닉네임의 이전 캐릭터 포함, 실패로 보지 않음), 관찰자 화면 오차(`observer_drift_cm`: 건수, 한도 초과 수, 평균·p50·p95·p99·최대, 구간 분포. 백분위는 구간 상한) |
| `hunt` | 대상을 골라 걸어가기 시작한 수(`targets`), 대상이 움직여 목적지를 다시 잡은 수(`follows`), 보낸 스킬 요청(`skill_requested`), 승인(`skill_approved`), Ready에서 벗어날 때 응답이 없던 요청(`unanswered`)과 강제 종료로 버린 요청(`abandoned`), 내가 시전자인 타격 항목(`hits`, 타수마다 하나)과 피해 합(`damage`), 내 타격으로 체력이 0이 된 몬스터(`kills`), 대기 중인 요청이 없는데 온 응답(`unexpected`), 짝지은 응답의 평균·최대 시간과 p99(`response_time_us`, p99는 히스토그램 구간 상한인 `p99_ms`, 마지막 상한을 넘으면 관측 최댓값, 앱 워커 Tick 간격만큼 늦게 잡힐 수 있음), 스킬 ID별 요청·승인·거절·타격·피해(`skills`, 설정 목록 순서로 쓰고 쓰지 못한 스킬도 0으로 남김). 타격은 받은 통지 기준이라 지속 범위·투사체의 타격도 들어가지만, 대상 자리가 내 시야 밖이면 빠진다 |
| `skill_rejections` | 스킬 거절 사유별 수(`Rejected`, `UnknownSkill`, `SkillCooldown`, `SkillOutOfRange`) |
| `reconnect` | 처음 `Ready`가 된 봇 수(`first_ready`), 정상·강제로 끊은 수, 재접속 시작 수, 다시 `Ready`가 된 수, 재접속 중 실패 수 |
| `interval_seconds`, `intervals` | 실행 시작부터 60초마다 그 구간에 생긴 값. 구간마다 `end_s`(마지막 구간은 실행 끝이라 null), Ready 진입(`ready_entries`), 스킬 요청·응답·평균·p99(`skill_*`), 처치(`kills`), 이동 요청·응답·평균·p99(`move_*`), 시야 평균 봇·몬스터 수(`visible_*_mean`), 관찰자 오차 표본·초과(`drift_*`), 재접속 시작·완료·실패(`reconnect_*`), 강제 종료로 버린 요청(`abandoned`), 실패(`failures`)를 쓴다. p99는 구간 상한이고, 마지막 상한을 넘으면 문자열 `"over"`다. 앱 워커가 경계를 지난 Tick에 누적값을 복사하고 끝날 때 합쳐 차이를 낸다 |
| `deaths`, `revives` | 봇이 죽은 수와 부활을 승인받은 수. 죽은 봇은 부활만 요청한다. 부활을 기다리다 재접속하거나 실행이 끝난 봇이 있어 `revives`가 더 적을 수 있다 |
| `max_tick_events` | 봇 `Tick()` 한 번에 처리한 최대 이벤트 수. `Tick()`은 시작할 때 쌓여 있던 만큼 처리하므로, 수신이 처리 속도보다 앞선 정도를 보여 준다 |
| `failure_count`, `failures` | 실패 건수와 샘플(사유, 봇 로그인 ID, 단계, 오류 코드, 사유별 추가 값 `detail`) |
| `app_workers` | 워커별 스레드 ID, 봇 수, 처음 `Ready`가 된 수, 종료 이벤트 수 |

### 실패 분류

검증기의 실패는 둘로 나눈다. 검증기는 생성자로 받은 설정의 `TEST_MODE`로 품질 실패를 어떻게 다룰지 정한다.

| 분류 | 뜻 | 사유 | `Consistency` | `Load` |
| --- | --- | --- | --- | --- |
| 정합성 | 서버가 규칙과 다르게 응답·통지함(버그) | `move_*`(응답 짝, 거절), `skill_*`(응답 짝, 승인 없는 타격), `view_*`(시야 목록 모순) | 실패 | 실패 |
| 품질 | 측정값이 성능 한도를 넘음 | `observer_drift_exceeded` | 실패 | 세고 계속 |

입장 대기 초과처럼 검증기 밖(봇 본체)에서 나는 실패는 두 모드 모두 실패로 끝낸다.

### 주요 실패 사유

| 사유 | 뜻 |
| --- | --- |
| `connect_failed` | TCP 접속 실패(서버가 안 떠 있음 등). 오류 코드 1225는 연결 거부 |
| `login_rejected`, `world_move_rejected`, `world_completion_rejected` | 서버가 로그인·월드 이동·입장 완료를 거절 |
| `field_move_rejected`, `field_move_send_failed` | `FIELD_MAP_ID`로의 맵 이동을 서버가 거절했거나 요청을 보내지 못함 |
| `revive_rejected` | 서버가 부활을 거절. 부활 대기 시간은 공용 클라이언트가 지키므로 서버 오류이거나 마을로 옮기지 못한 것이다 |
| `login_timeout`, `world_entry_timeout` | 단계 기한 초과 |
| `recv_rejected` | 공용 핸들러가 받은 패킷을 거절(역직렬화 실패, 단계에 맞지 않는 응답 등) |
| `unexpected_disconnect` | 더미가 닫지 않았는데 끊김 |
| `disconnected_before_close` | 더미가 닫는 중이었지만 종료 사유가 더미의 닫기(`ERROR_OPERATION_ABORTED`)가 아님. 그 전에 다른 원인으로 이미 끊김 |
| `move_start_rejected` | 살아 있을 때 받은 이동 요청 거절. 시나리오의 클릭은 모두 유효하므로 서버 오류로 본다. `error`는 결과 코드, `detail`은 마지막 스킬 요청 송신부터 이 이동 요청 송신까지(us, 스킬을 쓴 적 없으면 0). 서버 로그 `event=move_start_rejected`의 `remaining_lock_ms`와 맞춰 보면 스킬 요청이 늦게 나갔는지(간격이 잠금보다 짧음) 보낸 뒤 늦게 처리됐는지(간격이 잠금과 같음) 가린다. |
| `move_response_unexpected` | 대기 중인 요청이 없는데 이동 응답이 옴 |
| `move_response_missing` | 정리 뒤에도 응답을 받지 못한 이동 요청이 남음 |
| `skill_response_missing`, `skill_response_unexpected` | 정리 뒤에도 응답을 받지 못한 스킬 요청이 남음, 대기 중인 요청이 없는데 스킬 응답이 옴 |
| `skill_response_request_mismatch` | 응답의 요청 번호가 보낸 순서의 요청과 다름(중복·누락 응답). `error`는 응답의 번호, `detail`은 보낸 번호 |
| `skill_response_mismatch` | 응답의 스킬 ID가 보낸 순서의 스킬과 다름. `error`는 응답의 스킬, `detail`은 보낸 스킬 |
| `skill_hit_unapproved` | 이 봇이 승인받은 적 없는 스킬로 내가 시전자인 타격이 옴. `error`는 스킬, `detail`은 대상 ID |
| `view_duplicate_spawn`, `view_unknown_despawn`, `view_unknown_move`, `view_unknown_skill_caster`, `view_unknown_skill_hit`, `view_unknown_hp_change` | 시야 통지가 보이는 목록과 모순(이미 보이는 객체의 입장, 안 보이는 객체의 퇴장·이동·스킬 사용·피해·체력 변경). 서버 시야 처리 오류로 보며 `detail`에 객체 ID를 남긴다. |
| `observer_drift_exceeded` | 관찰자 화면 오차가 `OBSERVER_DRIFT_LIMIT_CM`을 넘음. `error`에 거리(cm, 올림), `detail`에 대상 객체 ID |
| `graceful_disconnect_timeout` | 정상 종료 재접속에서 이동, 스킬, 부활 요청의 응답이 `DRAIN_TIMEOUT_MS` 안에 모두 오지 않음 |
| `drain_timeout`, `terminal_timeout` | 실행 끝 정리나 연결 종료 대기가 기한 안에 끝나지 않음. 이동, 스킬, 부활 요청의 응답이 오지 않아도 정리가 끝나지 않는다 |
| `ready_count_short` | 처음 `Ready`가 된 봇 수가 `CLIENT_COUNT`보다 적음(실행 시간이 너무 짧은 경우 포함) |
| `config_*`, `game_data_load_failed` | 설정 오류·데이터 로드 실패(종료 코드 2) |

## 구조

기능(이동, 사냥, 시야)마다 디렉터리 하나에 행동·검증기·설정·집계를 함께 둔다. 네임스페이스는 `DummyClient::<디렉터리>`이고 루트 파일은 `DummyClient`에 둔다. include는 프로젝트 루트 기준 경로(`"Move/CMoveBehavior.h"`)로 쓴다. 같은 프로젝트 클래스의 전방 선언은 `DummyClientTypes.h`에 네임스페이스별로 모은다.

| 디렉터리 | 파일 |
| --- | --- |
| (루트) | `Main.cpp`, `CDummyRunner`, `CDummyClient`, `SDummyRunStats`, `DummyClientTypes.h`, `pch` |
| `Config` | `SDummyClientConfig`, `SReconnectConfig` |
| `Interface` | `IDummyBehavior`, `IDummyValidator`, `SDummyEvent.h` |
| `Move` | `CMoveBehavior`, `CMoveValidator`, `SMoveBehaviorConfig`, `SMoveStats` |
| `Hunt` | `CHuntBehavior`, `SHuntBehaviorConfig`, `SHuntStats` |
| `Skill` | `CSkillValidator`, `SSkillStats` |
| `View` | `CViewValidator`, `SViewConfig`, `SViewStats` |

| 파일 | 역할 |
| --- | --- |
| `Main.cpp` | 로거 설정 → `CDummyRunner::Run()` → 종료 코드로 `ExitProcess` |
| `CDummyRunner` | 설정·게임 데이터 1회 로드, 앱 워커 실행, 접속·끊기 예산 분배, 종료 정리, 결과 파일 저장. `attachFeatures`에서 설정에 따라 봇에 행동과 검증기를 붙인다. |
| `CDummyClient` | 봇 본체. `Game::GameClient`를 상속하고 세션 수명(단계 전이, 기한, 단절, 재접속)과 위치 진행(자기·주변 이동 50 ms 고정 스텝)을 맡는다. 공용 훅을 받아 검증기들에 먼저, 행동들에 나중에 넘긴다. 행동의 이동 요청 통로(`RequestSelfMove`)를 제공한다. |
| `IDummyBehavior` | 기능별 행동(입력) 인터페이스. 무엇을 언제 요청할지만 정한다. 콜백은 `OnEvent(client, event)` 하나이고 `Ready`·`Update`·`SelfArrived`·`Leave` 이벤트를 받는다. |
| `IDummyValidator` | 기능별 검증기 인터페이스. 서버 응답·통지를 관찰해 집계하고 실패를 판정한다. 여러 개를 등록하면 모두 검증한다. 콜백은 `OnEvent(client, event)` 하나이고, 검증기는 `event.m_type`으로 나눠 필요한 이벤트만 처리한다. |
| `SDummyEvent.h` | 행동·검증기 공용 이벤트 종류(`EDummyEvent`)와 이벤트별 구조체. 구조체가 종류를 직접 정하므로 종류와 내용이 어긋나지 않고, `event.As<SObservedSpawnEvent>()`처럼 꺼낸다. |
| `CMoveBehavior` | 이동 행동. 무작위 클릭 이동, 방향 전환, 도착 후 대기 |
| `CHuntBehavior` | 사냥 행동. 시야 안 무작위 몬스터를 따라가며, 닿는 거리에 있으면 가장 짧은 쿨타임 간격으로 `SKILL_IDS`의 스킬을 무작위 위치부터 차례로 시도 |
| `CViewValidator` | 시야 검증. 시야 통지 수신 수(봇·사람), 보이는 객체 수 표본, 일관성 오류 실패, 같은 닉네임 동시 표시 횟수, 관찰자 화면 오차 |
| `CMoveValidator` | 이동 검증. 요청·응답 짝짓기, 응답 시간, 거절(죽은 뒤의 거절은 따로)·짝 없는 응답·미응답·버린 요청, 보정 집계 |
| `CSkillValidator` | 스킬 검증(항상 붙음. 사냥이 아니어도 요청하지 않은 응답을 잡는다). 요청·응답을 요청 번호와 스킬 ID까지 맞춰 짝짓기, 응답 시간, 사유별·스킬별 거절, 짝 없는 응답·미응답·버린 요청, 승인받지 않은 스킬의 타격, 내 타격·피해·처치 집계 |
| `SDummyClientConfig`, `SMoveBehaviorConfig`, `SHuntBehaviorConfig`, `SViewConfig`, `SReconnectConfig` | 설정 구역별 값 |
| `SDummyRunStats`, `SMoveStats`, `SHuntStats`, `SSkillStats`, `SViewStats` | 워커별 집계와 합산. `SHuntStats`는 사냥 행동(대상 수, 따라간 수)을, `SSkillStats`는 `CSkillValidator`(나머지)를 센다. 결과 파일의 `hunt` 항목은 둘을 합쳐 쓴다. |
| `DummyClientTypes.h` | 시계 별칭, 봇 단계(`EDummyPhase`), ASCII 변환, 프로젝트 클래스 전방 선언 |

### 스레드 규칙

- 봇 하나는 담당 앱 워커 한 곳에서만 다룬다. `CClient`는 앱 스레드 전용이라 다른 스레드에서 봇을 닫거나 요청을 보내면 안 된다.
- 행동·검증기 객체는 봇마다 하나씩 만들어 봇이 소유한다. 그래서 봇별 상태를 그 안에 락 없이 둔다.
- 집계(`SDummyRunStats`)도 워커별로 하나씩 두고 그 워커에서만 갱신한다. 합산은 워커가 모두 합류한 뒤에 한다.
- 여러 워커가 나눠 쓰는 것은 접속·끊기 예산뿐이고, Runner의 락 하나로 보호한다.

### 봇 단계

`ConnectRequested → Connected → LoginPending → WorldEntryPending → WorldEntryCompletionPending → Ready → Closing → Terminal`

- 공용 응답 핸들러는 `final`이라 끼어들 수 없다. 단계 전이는 `Pump()`에서 `Tick()` 직후 공용 상태(`GetLoginState`, `GetWorldEntry`)를 조회해 정한다.
- 마을에서 부활하면 `Ready`에서 `WorldEntryPending`으로 돌아가 처음 접속했을 때와 같은 길로 필드에 간다. 제자리에서 부활하면 `Ready`에 그대로 있고, 행동에 `Ready` 이벤트를 다시 보내 처음부터 시작하게 한다.
- `Ready`인 동안 `Pump()`는 위치를 고정 스텝으로 진행하고(도착하면 행동에 `SelfArrived` 이벤트, 정리 중에는 꺾이는 점의 새 요청이 나가지 않도록 본인은 걷지 않는다) 행동에 `Update` 이벤트를 보낸다. 행동은 `Ready`인 동안에만 돈다. 행동이 새 요청을 보내도 되는지는 `CanStartAction()`으로 확인한다(죽어 있거나, 실행 정리 중이거나, 정상 종료 재접속을 기다리는 중이면 false).

## 새 행동 추가하기

공격을 예로 든다. 이동(`Move/`의 `CMoveBehavior`, `CMoveValidator`, `SMoveBehaviorConfig`, `SMoveStats`)이 같은 구조라 그대로 따라 하면 된다. 새 기능의 파일은 `Attack/` 디렉터리에 두고 네임스페이스는 `DummyClient::Attack`으로 한다.

- 행동은 입력만 정한다(언제 누구를 공격할지). 위치 진행은 본체가 하므로 행동에서 `StepSelfMovement`·`StepNearbyMovement`를 부르지 않는다.
- 서버 응답·통지의 판정과 집계는 검증기에 둔다. 다른 행동이 같은 패킷을 보내도(예: 공격 행동의 접근 이동) 검증은 한 곳에서 한 번만 한다.
- 세션 수명 검사(접속·로그인·입장·단절)는 본체가 하므로 새로 만들지 않는다.

1. **설정 구조체** `Attack/SAttackBehaviorConfig.h`
   - 켜기·끄기(`m_isEnabled`)와 행동에 필요한 값을 기본값과 함께 둔다.
   - `SDummyClientConfig`에 멤버(`m_attack`)를 추가한다.
2. **설정 읽기** `Config/SDummyClientConfig.cpp`
   - `Attack:` 구역 이름 상수를 두고 `LoadNumber(..., false, kAttackSection)`로 읽는다.
   - 값 사이의 관계(최소 ≤ 최대 등)를 검사하고, 틀리면 `config_attack_invalid`를 반환한다.
   - 배포 설정 `DummyClientConfig.conf`에 `Attack:` 구역과 설명 주석을 추가한다(UTF-16LE BOM 유지).
3. **집계 구조체** `Attack/SAttackStats.h`
   - 셀 항목과 `Merge()`를 둔다. 분포가 필요하면 `SMoveStats`의 구간 집계를 참고한다.
   - `SDummyRunStats`에 멤버(`m_attack`)를 추가하고 `Merge()`에서 합친다.
4. **행동 클래스** `Attack/CAttackBehavior.h/.cpp` (`Interface::IDummyBehavior` 상속)
   - 생성자에서 설정과 (결정에 관한) 집계 참조를 받는다.
   - `OnEvent(client, event)`의 `switch (event.m_type)`에서 필요한 이벤트만 처리하고 나머지는 `default`로 무시한다.
   - `Ready`: 입장(재입장 포함) 직후 상태를 초기화한다.
   - `Update`: `Pump`마다 온다. `client.CanStartAction()`이 false면 새 요청을 보내지 않는다.
   - `Leave`: 단절·재접속·종료로 `Ready`에서 벗어날 때 시나리오 상태를 비운다.
   - 요청은 본체의 요청 함수로 보낸다. 새 요청이면 `CDummyClient::RequestSelfMove`처럼 `RequestAttack`을 본체에 두고, 보낸 직후 `notifyValidators(SAttackRequestedEvent{{}, ...})`로 검증기들에 알린다.
5. **검증기 클래스** `Attack/CAttackValidator.h/.cpp` (`Interface::IDummyValidator` 상속)
   - `OnEvent`의 `switch (event.m_type)`에서 요청 이벤트(`AttackRequested`)와 응답·통지 이벤트를 처리하고, 나머지는 `default`로 무시한다. 요청마다 응답이 하나씩 오는 패킷이면 `CMoveValidator`처럼 송신 시각을 순서대로 보관해 응답과 짝짓고, 짝이 없는 응답·거절을 실패로 본다.
   - `Leave`: 남은 요청을 미응답 또는(강제 종료면 `client.IsAbruptClose()`) 버린 요청으로 센다.
   - 실패는 `client.Fail("attack_...")`로 알린다. 연결을 닫고 결과 파일 샘플에 남는다.
6. **패킷 이벤트 연결** (응답·통지를 써야 할 때)
   - 공용 `GameClient`(`Client/GameClientLib/GameClientMembers.inc`)에 공통 처리 뒤 부르는 가상 훅 `on~()`을 추가한다. 기본 구현은 빈 함수로 두어 UE 동작이 바뀌지 않게 한다(규칙 002).
   - `Interface/SDummyEvent.h`에 `EDummyEvent` 값과 이벤트 구조체(`SDummyEventOf<종류>` 상속, 값만 둠)를 추가한다. `IDummyValidator`와 이 이벤트를 쓰지 않는 기존 검증기는 고치지 않는다. 행동이 이벤트로 결정을 바꿔야 할 때만(예: 도착 후 대기) 본체가 `notifyBehaviors`로도 보낸다.
   - `CDummyClient`가 그 훅을 재정의해 `notifyValidators(이벤트{{}, 값...})` 한 줄로 모든 검증기에 넘긴다(`onMoveStartResponse`, `onObservedDespawn` 참고).
7. **봇에 붙이기** `CDummyRunner::attachFeatures`
   - `if (m_config.m_attack.m_isEnabled)`이면 `client.AddBehavior(std::make_unique<Attack::CAttackBehavior>(m_config.m_attack, stats.m_attack));`와 `client.AddValidator(std::make_unique<Attack::CAttackValidator>(stats.m_attack));`
   - 행동끼리 같은 공용 상태를 바꾸는 경우(예: 공격 전 정지) 붙이는 순서와 서로의 조건을 정해 둔다.
8. **결과 파일과 마무리** `CDummyRunner::writeRunSummary`
   - `settings`에 `attack` 설정을, 본문에 `attack` 집계를 추가한다.
   - 실행 종료 판정이 필요한 항목(예: 미응답이 남으면 실패)은 `Run()`의 판정에 추가한다.
   - `DummyClient.vcxproj`에 새 파일을 `Attack\` 경로로 추가하고 `DummyClient.vcxproj.filters`에 `Attack` 필터로 넣는다. 새 헤더를 include하는 `.cpp`의 include 순서를 맞춘다(일반 헤더에는 `#include`를 두지 않는다).
   - 017 계획의 설정·집계 표와 이 문서의 설정·실패 사유 표를 갱신한다.

### 확인

- `python Tests/Runner/run.py`: 가짜 서버 실패 경로와 실서버 짧은 실행 가운데 고친 코드에 영향받는 것을 돌린다. 새 실패 사유를 만들었다면 `Tests/GameServer/test_dummy_client.py`의 가짜 서버와 `FAILURES`에도 추가한다.
- `MMO_Dummy.sln` Debug·Release 경고 0
- 새 행동 `ENABLED=0`일 때 기존 결과(실패 0)가 그대로인지
- 실제 서버에서 봇 30명 정도로 돌려 실패 0과 집계 값이 맞는지. 서버 집계와 대조하려면 서버 사본의 `FILE_LOG_LEVEL`을 `Debug`로 두고 서버 로그의 이벤트 수를 센다.
- 실패 경로는 위 시험의 가짜 서버(`FakeServer`)에 잘못된 응답 모드를 추가해 확인한다.
- 공용 훅을 추가했다면 `Client/MMO_Client/Source/MMOClientNetwork/BuildNative.cmd`와 `Tests/GameClient`의 클라이언트 시험, UE 빌드도 확인한다.
