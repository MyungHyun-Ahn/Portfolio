# MMORPG Project

C++ IOCP 기반 MMORPG 게임 서버를 개발하는 개인 프로젝트입니다. (2026-11-17 ~)

콘텐츠를 구현한 개발자가 서버의 동작을 직접 검증하고, 성능 문제가 생기면 원인까지 추적할 수 있는 개발 환경을 만드는 것을 목표로 합니다.

<!-- 시연 영상 자리 -->

- 개발 환경: MacBook Pro, Windows Desktop
- 시험 환경: Windows Desktop 3대(GameServer 1대, 더미 클라이언트 2대). 각 6코어(12스레드), RAM 32 GB. Jenkins로 빌드·배포·실행하고 더미는 Tailscale로 접속한다.
- 기술: C++20(MSVC), Unreal Engine 5.8, Jenkins, Prometheus · Grafana · Loki, Python(시험)

## 1. 주요 구현 기능

| 영역 | 구현 |
| --- | --- |
| 네트워크 | IOCP 기반 비동기 TCP 서버, 세션 수명 관리, 수신 프레임 조립, 송신 묶음, 수신 방식 선택(메일박스 / 즉시 호출) |
| 콘텐츠 런타임 | 워커 N개의 프레임 실행, 콘텐츠별 메일박스, 실행 중 등록·해제, 부하에 따른 워커 간 인계 |
| 월드 | 맵 인스턴스 동적 생성·회수, 섹터 기반 시야, 맵 간 이동, 서버 기준 이동 동기화 |
| 전투 | 몬스터 스포너·리스폰, 대상 지정·자동 대상·논타겟 판정, 지속 범위 스킬, 투사체 |
| 클라이언트 | UE 클라이언트와 더미가 같이 쓰는 패킷 처리 라이브러리 |
| 개발 도구 | 패킷·게임 데이터 코드 생성기, 더미 클라이언트, Jenkins 부하 시험, Prometheus · Grafana · Loki 모니터링, TLS 프로파일러 |

## 2. 성능 목표와 검증 결과

| 시험 | 최대 시험 인원 | 운영 목표 | 근거 |
| --- | --- | --- | --- |
| 단일 맵 한곳 밀집 이동(서로 1000명 가까이 보임) | 1500명 6시간, 20 FPS 유지, 더미 실패 0 | 맵 인스턴스 정원 1000명, 맵 프레임 처리(`Map.Update`) 최대 25 ms 이하 | [단일 맵 밀집 부하 시험](Docs/Server/008_맵_입장과_이동_동기화.md) (9.8·9.9절) |
| 전투 동접(사냥, 필드 맵 정원 200) | 8000명 6시간, 더미 실패 0, 시야 오차 초과 0 | 5000명 유지 | [8000명 6시간 부하 시험](Docs/Server/009_전투와_스킬.md) (10.5절) |

- 콘텐츠 추가와 순간 부하에 여유를 남기도록, 최대 시험 인원의 약 60~70 %에서 목표를 정했다(1500 → 1000, 8000 → 5000). 8000명은 서버의 한계가 아니라 측정 환경이 먼저 막힌 인원이다.
- 콘텐츠를 추가하면 같은 시나리오를 다시 돌려 목표 안에 있는지 확인한다.

| 항목 | 단일 맵 1000명 | 단일 맵 1500명 | 동접 8000명 6시간 |
| --- | --- | --- | --- |
| `Map.Update` 평균 / 최대 | 3.8 ms / 22.5 ms | 8.1 ms / 26.5 ms | 0.47 ms / 15.1 ms |
| 맵 프레임 | 분당 1200(20 FPS) | 분당 1200 | 맵 40개 × 분당 1200, 밀림 없음 |
| 서버 송신 | 초당 64만 패킷 | 초당 143만 패킷 | 초당 62만 패킷 |
| 서버 메모리 | 39 MB, 평탄 | 50 MB, 평탄 | 첫 1시간 뒤 증가 거의 없음 |

## 3. 전체 구조

```mermaid
flowchart LR
    subgraph Server
        GS[GameServer] --> SNL[ServerNetworkLib]
        GS --> CRL[ContentsRuntimeLib]
        GS --> ML[MetricsLib]
    end
    subgraph Common
        NCL[NetworkCommonLib] --> MH[MHLib]
        GCore[GameCoreLib]
        PK[Packet · GameData 생성 코드]
    end
    subgraph Client
        DC[DummyClient] --> GCL[GameClientLib]
        UE[UE MMOClientNetwork] --> GCL
        DC --> CNL[ClientNetworkLib]
        UE --> CNL
    end
    SNL --> NCL
    CNL --> NCL
    GS --> GCore
    GCL --> GCore
    T[Tools<br/>PacketGenerator · GameDataGenerator · DBGenerator] -.코드 생성.-> PK
```

| 구성 | 책임 | 문서 |
| --- | --- | --- |
| ServerNetworkLib | IOCP 서버, 세션 수명, 송신 묶음, 수신 방식 | [서버 IOCP와 세션 수명](Docs/Server/003_서버_IOCP와_세션_수명.md) |
| ContentsRuntimeLib | 콘텐츠 워커, 메일박스, 인계, 해제 | [콘텐츠 런타임과 워커 인계](Docs/Server/004_콘텐츠_런타임과_워커_인계.md) |
| MHLib · MetricsLib | 비동기 로거, TLS 프로파일러, 메모리 풀, Prometheus 지표 | [비동기 로그와 메트릭](Docs/Server/005_서버_비동기_로그와_메트릭.md) |
| GameServer | 맵 인스턴스, 시야, 이동, 전투·스킬, 몬스터 | [월드 오브젝트](Docs/Server/007_월드_오브젝트_공통_설계.md) · [맵 입장과 이동](Docs/Server/008_맵_입장과_이동_동기화.md) · [전투와 스킬](Docs/Server/009_전투와_스킬.md) |
| ClientNetworkLib · GameClientLib | 클라이언트 IOCP 연결, 공용 패킷 처리 | [클라이언트 네트워크와 이벤트 처리](Docs/Client/001_클라이언트_네트워크와_이벤트_처리.md) |
| Tools | 패킷 코드, 게임 데이터, 서버 저장 헤더 생성 | [PacketGenerator](Tools/PacketGenerator/README.md) · [DBGenerator](Tools/DBGenerator/README.md) |

### 3.1 ContentsRuntime: 워커 N개가 콘텐츠를 프레임 단위로 실행

```mermaid
flowchart LR
    IO[IOCP 워커] -->|접속 · 종료: PostCompletion| MB[콘텐츠 메일박스<br/>완료 큐]
    IO -->|게임 패킷| RQ[세션 수신 큐]
    subgraph W1[콘텐츠 워커 1]
        M1[맵 A] --- M2[맵 B]
    end
    subgraph W2[콘텐츠 워커 2]
        M3[맵 C]
    end
    MB --> M1
    RQ -->|프레임마다 DrainPlayerPackets| M1
    M2 -.부하가 이어지면 실행 경계에서 인계.-> W2
```

- 맵마다 스레드를 두지 않는다. 워커가 자기 목록의 콘텐츠를 프레임 예정 시각에 실행한다.
- 다른 스레드에서 오는 일은 두 경로로 들어온다. 접속·종료 같은 작업은 콘텐츠의 메일박스(완료 큐)로, 게임 패킷은 세션 수신 큐에 쌓였다가 맵 프레임이 꺼내 처리한다. 맵의 게임 상태(플레이어, 섹터, 몬스터)는 담당 워커만 만지므로 그 상태에는 락을 두지 않는다.
- 인계와 해제는 워커가 엔트리 방문을 마친 실행 경계에서만 일어난다. 앱은 해제를 요청만 하고, 런타임이 남은 완료를 처리한 뒤 파괴한다. 락 순서는 등록 락 → 워커 락 → 완료 큐 락 하나로 고정한다.
- 네트워크 라이브러리에 의존하지 않는다(위 의존성 그림).
- 워커별 실행 시간이 프로파일러에 바로 나오고, 등록·인계·해제가 `contents_registered`, `delegate_submit`, `contents_unregistered` 로그로 남는다.

### 3.2 더미와 UE 클라이언트가 같이 쓰는 패킷 처리

```mermaid
flowchart TB
    PG[PacketGenerator] -.생성.-> GC[Game::GameClient<br/>송신 함수 · 수신 디스패치]
    GCL[GameClientLib<br/>Handle* 구현 · 이동 · 스킬 상태] --> GC
    UE[UE 클라이언트<br/>MMOClientNetwork 모듈] --> GCL
    DC[DummyClient<br/>부하 · 정합성 시험] --> GC
    DC --> GCL
    GC --> CNL[ClientNetworkLib<br/>IOCP 연결]
```

- 패킷 검증과 상태 갱신(로그인, 맵 이동, 이동·보정, 주변 객체, 스킬)을 GameClientLib에 한 번만 구현한다. 생성된 `Game::GameClient`가 `Handle*()`를 선언하고 GameClientLib이 구현한다.
- DummyClient는 `Game::GameClient`를 상속해 같은 핸들러를 쓰고, UE는 같은 라이브러리를 [GameClientFacade](Client/GameClientLib/GameClientFacade.h) 너머로 링크한다.
- 그래서 8000명 규모의 더미 부하 시험에서도 UE 클라이언트와 같은 패킷 처리와 상태 갱신 코드를 검증한다. 더미가 잡은 이동 거절(5.2)도 이 공용 코드에서 고쳤고, 고친 코드가 그대로 UE에 들어간다.

## 4. 주요 소스 안내

| 소스 | 볼 내용 |
| --- | --- |
| [CContentsRuntime.cpp](Server/ContentsRuntimeLib/CContentsRuntime.cpp) | 워커 실행 루프(`runWorker`), 인계와 해제, 락 순서 |
| [GameClientHandlers.cpp](Client/GameClientLib/GameClientHandlers.cpp) | 더미와 UE가 같이 쓰는 패킷 처리 |
| [CServer.cpp](Server/NetworkLib/CServer.cpp) · [CSession.cpp](Server/NetworkLib/CSession.cpp) | IOCP, 세션 수명, 송신 묶음 |
| [CMap.cpp](Server/GameServer/Map/CMap.cpp) | 맵 프레임, 패킷 처리, 송신 지연 |
| [CMapManager.cpp](Server/GameServer/Map/CMapManager.cpp) | 맵 인스턴스 생성·배정·회수 |
| [CSkillManager.cpp](Server/GameServer/Skill/CSkillManager.cpp) | 스킬 검증, 시전, 발동, 피해 처리 |
| [CTriggerComponent.cpp](Server/GameServer/Object/Component/CTriggerComponent.cpp) | 공간 겹침과 진입·이탈 판정 |
| [CProfiler.h](Server/MHLib/includes/MHLib/utils/CProfiler.h) | TLS 프로파일러 |

## 5. 검증 환경과 문제 해결 사례

```mermaid
flowchart LR
    J[Jenkins<br/>빌드 · 배포 · 시험 실행] --> G
    J --> D
    D[더미 클라이언트 2대<br/>공용 핸들러 + 시야 검증기] -- Tailscale --> G[GameServer]
    G --> PR[TLS 프로파일러<br/>구간별 CSV]
    G --> PM[Prometheus · Grafana<br/>서버 · 네트워크 지표]
    G --> LK[Loki<br/>event= 구조화 로그]
    D --> RS[RunSummary<br/>실패 · 응답 · 시야 오차]
```

| 도구 | 알려 주는 것 |
| --- | --- |
| [더미 클라이언트](Client/DummyClient/README.md) | 실제 클라이언트와 같은 패킷 처리 코드로 수천 명 부하를 만든다. 보이는 목록과 맞지 않는 통지, 이동 거절, 관찰자 화면 오차를 실패로 잡는다. 정합성 시험(첫 실패에서 중단)과 부하 시험(품질 실패는 세고 계속)을 고른다. |
| [TLS 프로파일러](Server/MHLib/includes/MHLib/utils/CProfiler.h) | 구간마다 스레드별 횟수·평균·분위수·최대를 락 없이 모아 60초마다 CSV로 남긴다. |
| [Prometheus · Grafana](Infra/Monitoring) | 세션, 송수신 패킷, WSASend 대기, CPU, NIC, TCP 재전송, 메모리, 맵 인원 |
| [로그](Docs/Server/005_서버_비동기_로그와_메트릭.md) (Loki) | `event=` 키로 검색한다. 느린 맵 프레임처럼 조치가 필요한 일은 인스턴스 ID와 함께 Error로 남긴다. |
| [Jenkins](Docs/Infra/004_게임서버_젠킨스.md) | 빌드 → 배포 → 서버 실행 → 더미 2대 실행을 같은 조건으로 다시 돌린다. 배포마다 커밋과 dirty 여부를 남긴다. |

### 5.1 밀집 지역 송신 병목: 한곳 밀집 한계 약 200명 → 1500명

300명 밀집에서 프로파일러로 맵 스레드 시간의 약 96 %가 `WSASend` 호출이고, 한 번에 담긴 패킷이 평균 1.13개인 것을 확인했다. 받는 세션마다 그 자리에서 송신하던 것을 프레임 끝에 세션마다 한 번 IOCP 워커로 넘기도록 바꿨다.

| 인원 | 변경 전 `Map.Update` 평균 / 최대 | 변경 후 평균 / 최대 | 변경 후 WSASend 한 번의 패킷 수 |
| --- | --- | --- | --- |
| 400 | 38.6 ms / 877 ms | 1.29 ms / 6 ms | 14.6 |
| 500 | 39초(분당 1프레임) | 1.89 ms / 6 ms | 18.3 |
| 1000 | - | 4.9 ms / 9.5 ms | 35.4 |
| 1500 | - | 11.8 ms / 24.1 ms | 53.5 |

같은 PC에서 같은 조건으로 잰 값이다. 서버와 더미를 나눈 구성에서도 1500명이 20 FPS를 유지했다.
[관련 소스](Server/GameServer/Map/CMap.cpp) · [측정 결과](Docs/Server/008_맵_입장과_이동_동기화.md) (9.3~9.4절) · [작업 계획과 회차별 수치](Docs/Plan/Server/018_맵_프레임_송신_지연_계획.md)

### 5.2 스킬 사용 뒤 이동 거절

더미의 정합성 검사가 LAN 8000명 시험에서 이동 거절을 실패로 잡았다. 서버 거절 로그와 더미 송신 간격 계측으로, 클라이언트는 스킬을 보낸 시각부터, 서버는 승인한 시각부터 이동 잠금을 센다는 것을 찾았다. 클라이언트도 승인 응답부터 세도록 통일한 뒤 같은 조건에서 이동 요청 16.5만 건 중 거절 0건이었다.
[관련 소스](Client/GameClientLib/CSkillState.cpp) · [추적 과정](Docs/Server/009_전투와_스킬.md) (10.2절)

### 5.3 동접 증가에 따른 응답 지연의 위치

이동 응답 평균이 5000명 59 ms에서 6000명 159 ms, 8000명 약 200 ms로 늘었다. 그동안 서버의 맵 프레임은 밀리지 않았고 WSASend 대기도 늘지 않았으며, 노드별 인원이 달라도 지연이 같았다. 부하 중에는 게임 프로세스를 거치지 않는 ICMP도 6 ms에서 103 ms로 늘었다. 서버 처리 시간과 외부 ICMP 지연을 비교한 결과, 측정 환경의 네트워크 경로를 주요 지연 원인으로 판단했다.
[측정 결과](Docs/Server/009_전투와_스킬.md) (10.3절) · [LAN 경로 한계](Docs/Infra/005_LAN_부하_시험_경로_한계.md)

### 5.4 워커 부하 불균형과 자동 인계

맵을 등록 수로만 배정해 비용이 큰 필드 맵 둘이 한 워커에 모이면 그 워커만 프레임이 밀렸다. 워커별 프로파일로 점유를 확인하고, 점유 80 % 이상이 이어진 워커의 맵을 한가한 워커로 옮기는 인계 정책을 넣었다. 개발 PC의 같은 부하에서 가장 바쁜 워커 점유가 69~96 %에서 47~67 %로 내려갔다.
[관련 소스](Server/ContentsRuntimeLib/CContentsRuntime.cpp) · [비교 결과](Docs/Server/004_콘텐츠_런타임과_워커_인계.md) (6.2절)

## 6. 문서

| 제목 | 설명 |
|---|---|
| [로드맵](./Docs/ROADMAP.md) | 현재 목표, 진행 순서와 상태, 완료된 작업 |
| [작업 계획](./Docs/Plan/) | 작업별 목적, 범위, 진행 순서와 확인 방법 |
| [프로젝트 규칙](./Docs/Rule/) | 공통·언어별 코딩 규칙과 프로젝트 기준 |
| [서버 문서](./Docs/Server/) | 서버 구조, 동작 흐름, 소유권·수명과 스레딩, 성능 측정 |
| [클라이언트 문서](./Docs/Client/) | 클라이언트 네트워크, 설정, 더미 클라이언트 |
| [인프라 문서](./Docs/Infra/) | Jenkins, 모니터링, 측정 환경의 한계 |
| [DBGenerator 사용법](./Tools/DBGenerator/README.md) | 서버 저장 헤더와 공개 값 변환 생성·검증 |
| [PacketGenerator 사용법](./Tools/PacketGenerator/README.md) | 공용 구조체와 패킷 송수신 코드 생성 |
