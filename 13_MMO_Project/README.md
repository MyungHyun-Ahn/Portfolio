# MMORPG Project

C++ IOCP 기반 MMORPG 게임 서버를 개발하는 개인 프로젝트입니다. (2026-11-17 ~)

콘텐츠를 구현한 개발자가 서버의 동작을 직접 검증하고, 성능 문제가 생기면 원인까지 추적할 수 있는 개발 환경을 만드는 것을 목표로 합니다.

[![시연 영상: 단일 맵 1,200명 사냥](Docs/Images/demo_thumbnail.jpg)](https://youtu.be/z66mGGtTPl0)

[▶ 시연 영상 (2분 34초)](https://youtu.be/z66mGGtTPl0): 단일 맵 1,200명이 사냥하는 필드에 언리얼 클라이언트로 접속한 화면과 Grafana 지표

- 필드 맵당 몬스터 100마리에서 사냥 더미로 잰 결과다(게임 서버 1대, 더미 PC 2대).
  - 10분 최대: 단일 맵 2,200명, 맵당 200명 분산 18,000명
  - 6시간 유지: 단일 맵 1,900명, 분산 16,000명
  - 재접속 포함 6시간: 초당 20명씩 재접속하며 86만 회 모두 재입장 성공
  - 근거: [성능 검증 결과](#4-성능-검증-결과) · [시험 기록](Docs/DummyTest/261218_DummyTest.md)

- 개발 환경: MacBook Pro, Windows Desktop
- 시험 환경: Windows Desktop 3대(GameServer 1대, 더미 클라이언트 2대). 각 6코어(12스레드), RAM 32 GB. Jenkins로 빌드·배포·실행하고 더미는 Tailscale로 접속한다.
- 기술: C++20(MSVC), Unreal Engine 5.8, Jenkins, Prometheus · Grafana · Loki, Python(시험)

## 1. 포트폴리오 문서에서 오셨다면

포트폴리오 문서(PDF)의 각 절이 설명한 코드로 바로 이동할 수 있습니다. 코드 링크는 문서를 쓴 시점의 커밋(`829a35c`)에 고정해, 이후 변경이 있어도 문서에 실린 코드와 같은 줄을 가리킵니다.

| 문서의 절 | 코드 | 자세한 설명 |
| --- | --- | --- |
| 2-1 스레드 구조와 송수신 흐름 | [`CServer::WorkerThread`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/NetworkLib/CServer.cpp#L571-L722) · [`CSession::RecvCompleted`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/NetworkLib/CSession.cpp#L21-L218) · [`CSession::PostSend`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/NetworkLib/CSession.cpp#L307-L411) · [`CServer::FlushDeferredSend`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/NetworkLib/CServer.cpp#L309-L345) | [서버 IOCP와 세션 수명](Docs/Server/003_서버_IOCP와_세션_수명.md) |
| 2-3 패킷 디스패처 연동 | [`DispatchServerPacket (생성 코드)`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Common/Packet/Game/Generated/Server/ServerPacketDispatch.g.cpp#L77-L107) | [PacketGenerator](Tools/PacketGenerator/README.md) |
| 2-4 Mailbox 방식 패킷 처리 | [`CGameServer::DrainPlayerPackets`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/CGameServer.cpp#L141-L190) | [서버 IOCP와 세션 수명](Docs/Server/003_서버_IOCP와_세션_수명.md) |
| 3-3 실행권 인계와 등록 해제 | [`CContentsRuntime::RequestDelegate`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/ContentsRuntimeLib/CContentsRuntime.cpp#L293-L318) · [`CContentsRuntime::runWorker`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/ContentsRuntimeLib/CContentsRuntime.cpp#L359-L529) | [콘텐츠 런타임과 워커 인계](Docs/Server/004_콘텐츠_런타임과_워커_인계.md) |
| 3-4 PostCompletion | [`CContentsRuntime::PostCompletion`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/ContentsRuntimeLib/CContentsRuntime.cpp#L276-L291) · [`CContentsHandle`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/ContentsRuntimeLib/CContentsHandle.h) | [콘텐츠 런타임과 워커 인계](Docs/Server/004_콘텐츠_런타임과_워커_인계.md) |
| 3-5 지속 과부하 Delegate 정책 | [`selectCandidate (인계 후보·gain 계산)`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/ContentsRuntimeLib/DelegatePolicies/CPersistentOverloadDelegatePolicy.cpp#L250-L306) · [`CContentsScheduler::OnUpdate`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/ContentsRuntimeLib/CContentsScheduler.cpp#L17-L54) | [콘텐츠 런타임과 워커 인계](Docs/Server/004_콘텐츠_런타임과_워커_인계.md) (6절) |
| 4-1 월드 허브 | [`CGameServer::OnAccept`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/CGameServer.cpp#L83-L93) | [맵 입장과 이동 동기화](Docs/Server/008_맵_입장과_이동_동기화.md) |
| 4-2 맵 이동 | [`HandleReqWorldMove`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/CGameServer.cpp#L291-L352) · [`CMap::MovePlayerTo`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/Map/CMap.cpp#L622-L642) · [`CMap::acceptWorldMove`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/Map/CMap.cpp#L302-L319) · [`HandleReqWorldMoveCompletion`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/CGameServer.cpp#L354-L410) | [맵 입장과 이동 동기화](Docs/Server/008_맵_입장과_이동_동기화.md) |
| 4-3 이동 동기화 | [`CCharacter::sendMoveSyncIfNeeded`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/Object/Character/CCharacter.cpp#L159-L171) | [캐릭터 이동 동기화 계획](Docs/Plan/Server/016_캐릭터_이동_동기화_계획.md) |
| 4-4 맵의 프레임 처리 | [`CMap::OnUpdate`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/Map/CMap.cpp#L106-L129) · [`CMap::updateFrame`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/Map/CMap.cpp#L131-L161) | [맵 입장과 이동 동기화](Docs/Server/008_맵_입장과_이동_동기화.md) |
| 4-5 전투와 스킬 판정 | [`CSkillManager::findAreaTargets`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/Skill/CSkillManager.cpp#L375-L406) · [`CTriggerComponent::Update`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/Object/Component/CTriggerComponent.cpp#L22-L51) · [`CProjectile::UpdateSkill`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/Object/SkillObject/CProjectile.cpp#L29-L59) · [`CMap::ForEachObjectInArea`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/Map/CMap.cpp#L535-L566) | [전투와 스킬](Docs/Server/009_전투와_스킬.md) |
| 5-2 클라이언트 네트워크와 처리 스레드 | [`CClient::Tick`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Client/ClientNetworkLib/CClient.cpp#L29-L72) | [클라이언트 네트워크와 이벤트 처리](Docs/Client/001_클라이언트_네트워크와_이벤트_처리.md) |
| 5-3 공용 핸들러와 클라이언트별 콜백 | [`HandleNotiSkillHit (공용)`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Client/GameClientLib/GameClient.cpp#L671-L684) · [`GameClientMembers.inc`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Client/GameClientLib/GameClientMembers.inc) · [`언리얼 onObservedSkillHit`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Client/GameClientLib/GameClientFacade.cpp#L74-L77) · [`더미 onObservedSkillHit`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Client/DummyClient/CDummyClient.cpp#L274-L278) | [클라이언트 네트워크와 이벤트 처리](Docs/Client/001_클라이언트_네트워크와_이벤트_처리.md) |
| 5-5 사냥 더미 | [`CHuntBehavior::pickAndChaseTarget`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Client/DummyClient/Hunt/CHuntBehavior.cpp#L104-L127) | [더미 클라이언트](Client/DummyClient/README.md) |
| 5-6 스킬 사용 직후 이동 거절 | [`CSkillState::commitUse`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Client/GameClientLib/CSkillState.cpp#L39-L65) · [`CSkillState::OnSkillResponse`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Client/GameClientLib/CSkillState.cpp#L81-L100) | [전투와 스킬](Docs/Server/009_전투와_스킬.md) (10.2절) |
| 5-6 밀집 이동 송신 병목 | [`CMap::OnUpdate (프레임 단위 송신)`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/Map/CMap.cpp#L106-L129) · [`CServer::FlushDeferredSend`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/NetworkLib/CServer.cpp#L309-L345) | [맵 프레임 송신 지연 계획](Docs/Plan/Server/018_맵_프레임_송신_지연_계획.md) |
| 6 성능 측정 | [`CMap::SendToPlayersInView (단일 맵 병목 지점)`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/GameServer/Map/CMap.cpp#L573-L587) · [`TLS 프로파일러`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Server/MHLib/includes/MHLib/utils/CProfiler.h) | [261218 장기 부하 시험 결과](Docs/DummyTest/261218_DummyTest.md) |
| 7-1 · 7-2 게임 데이터 생성기 | [`GameDataGenerator`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Tools/GameDataGenerator/Program.cs) · [`CSkillTable (Init · Validate)`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/GameData/Tables/Server/CSkillTable.h) | [GameDataGenerator](Tools/GameDataGenerator/README.md) |
| 7-3 · 7-4 패킷 생성기와 커스텀 직렬화 | [`SkillHit.yaml`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Common/Packet/Game/Schema/Skill/SkillHit.yaml) · [`Spawn.yaml`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Common/Packet/Game/Schema/World/Spawn.yaml) · [`ObjectData.h`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Common/Packet/Game/Custom/ObjectData.h) · [`GeneratePackets.py`](https://github.com/MyungHyun-Ahn/Portfolio/blob/829a35c468d984e4d3ec0046f6d9c227adf189c9/13_MMO_Project/Tools/PacketGenerator/GeneratePackets.py) | [PacketGenerator](Tools/PacketGenerator/README.md) |

## 2. 디렉터리 구조

```
13_MMO_Project/
├─ Server/
│  ├─ NetworkLib/           ServerNetworkLib: IOCP 서버, 세션, 송수신, 수신 방식(Mailbox / Direct)
│  ├─ ContentsRuntimeLib/   콘텐츠 워커, 메일박스, 실행권 인계, 자동 인계 정책(DelegatePolicies/)
│  ├─ GameServer/           맵 · 시야 · 이동 · 전투 · 스킬 · 몬스터 (Map/ · Object/ · Skill/ · Contents/)
│  ├─ MHLib/                로거, TLS 프로파일러, 락프리 큐, 메모리 풀
│  ├─ MetricsLib/           Prometheus 지표 수집과 HTTP 응답
│  └─ ServerMetrics/        서버 네트워크 지표를 MetricsLib 스냅샷으로 옮기는 연결부
├─ Client/
│  ├─ ClientNetworkLib/     클라이언트 IOCP 연결과 연결별 메일박스
│  ├─ GameClientLib/        언리얼과 더미가 같이 쓰는 패킷 핸들러 · 게임 상태
│  ├─ DummyClient/          부하 · 정합성 시험용 더미 (Behavior / Validator)
│  └─ MMO_Client/           Unreal Engine 5.8 클라이언트
├─ Common/                  패킷 정의(YAML)와 생성 코드, GameCoreLib(이동 · 범위 판정 · 피해 계산)
├─ GameData/                엑셀 원본 → CSV → 서버 · 클라이언트 바이너리와 C++ 테이블
├─ Database/                저장 스키마(YAML)와 생성된 저장 구조체 (DB 연결은 아직 없음)
├─ Tools/                   PacketGenerator · GameDataGenerator · DBGenerator · LogSplitter
├─ Tests/                   생성기 · 프로파일러 · 로거 · SPSC 큐 · 게임 서버 · 클라이언트 시험
├─ Infra/                   Jenkins 파이프라인, Prometheus · Grafana · Loki 설정
└─ Docs/                    설계(Server · Client · Infra), 작업 계획(Plan), 규칙(Rule), 부하 시험(DummyTest)
```

## 3. 주요 구현 기능

| 영역 | 구현 |
| --- | --- |
| 네트워크 | IOCP 기반 비동기 TCP 서버, 세션 수명 관리, 수신 프레임 조립, 송신 묶음, 수신 방식 선택(메일박스 / 즉시 호출) |
| 콘텐츠 런타임 | 워커 N개의 프레임 실행, 콘텐츠별 메일박스, 실행 중 등록·해제, 부하에 따른 워커 간 인계 |
| 월드 | 맵 인스턴스 동적 생성·회수, 섹터 기반 시야, 맵 간 이동, 서버 기준 이동 동기화 |
| 전투 | 몬스터 스포너·리스폰, 대상 지정·자동 대상·논타겟 판정, 지속 범위 스킬, 투사체 |
| 클라이언트 | UE 클라이언트와 더미가 같이 쓰는 패킷 처리 라이브러리 |
| 개발 도구 | 패킷·게임 데이터 코드 생성기, 더미 클라이언트, Jenkins 부하 시험, Prometheus · Grafana · Loki 모니터링, TLS 프로파일러 |

## 4. 성능 검증 결과

- 최신 장기 부하 시험: [261218 더미 테스트](Docs/DummyTest/261218_DummyTest.md) (2026-12-17 ~ 12-19, 커밋 a415f5a)
- 조건
  - 더미 2대가 사냥 전투를 한다(이동 · 스킬 · 처치). 필드 맵마다 몬스터 100마리(스포너 25개), 맵 프레임 20 FPS, 콘텐츠 워커 4개.
  - 더미는 Tailscale 경로로 접속한다.
- 판정
  - 실패: 50 ms 넘게 밀린 맵 프레임, 더미 실패, 송신 큐 초과, 종료 뒤 남은 세션.
  - 기록만 하고 실패로 보지 않는 것: 응답 지연, 화면 오차, TCP 재전송.

| 시험 | 결과 | 비고 |
| --- | --- | --- |
| 단일 맵 최대 수용 수 (10분 단계) | 2200명 안정, 2300명 경계 | 2300명에서 맵 워커 시간의 약 78 %가 이동 통지 경로다(WPR 호출 스택). |
| 정원 200 분산 맵 최대 수용 수 (10분 단계) | 18000명(맵 90개) 통과 | 19000명은 서버 지표가 정상인 채로 Tailscale 터널 송신 한계(약 53 MB/s)에서 끊겼다. |
| 최대 동접 6시간 | 단일 맵 1900명, 분산 맵 16000명 | 단일 맵 1900명은 약 43만 프레임 중 2개가 밀렸다(최대 62.5 ms). |
| 재접속 포함 6시간 (초당 20명 재접속) | 단일 맵 1200명, 분산 맵 10000명 | 시험마다 재접속 약 43만 회, 실패 0. 밀린 프레임 0, 시야 불일치 0이다. |
| 몬스터 수에 따른 부하 (10분 단계) | 단일 맵 1200명에서 맵당 100 → 600마리 통과 | `Map.Update` 평균이 4.8 → 5.4 ms였다. 몬스터 수는 병목이 아니다. |

- 안정성 목표 동접은 6시간 최대 동접의 약 60 %다. 단일 맵 1200명, 분산 맵 10000명이다.
- 분산 맵의 한계는 서버가 아니라 측정 경로(Tailscale)가 먼저 정했다.
- 단일 맵 수용 수를 올릴 후보는 문서에 남겼다. 맵 워커가 같은 통지를 시야 인원만큼 송신 큐에 넣는 비용이다([개선 후보](Docs/DummyTest/261218_DummyTest.md)).

| 6시간 시험 | 단일 맵 1900명 | 분산 맵 16000명 | 단일 맵 1200명 (재접속) | 분산 맵 10000명 (재접속) |
| --- | --- | --- | --- | --- |
| 밀린 프레임 (50 ms 초과) | 2 | 0 | 0 | 0 |
| `Map.Update` 평균 / 최대 | 11.1 ms / 109.3 ms | 0.46 ms / 12.3 ms (맵 하나) | 2.9 ms / 34.5 ms | 0.49 ms / 27.1 ms (맵 하나) |
| 워커 점유 최대 | 25.0 % | 19.0 % | 12.7 % | 13.3 % |
| 서버 송신 | 초당 93만 패킷 | 초당 113만 패킷 | 초당 45만 패킷 | 초당 71만 패킷 |
| 서버 메모리 | 108 → 163 MB (약 3시간에 한 번 증가 뒤 평탄) | 222 → 223 MB | 61 → 90 MB (약 3시간에 한 번 증가 뒤 평탄) | 157 → 161 MB |

## 5. 전체 구조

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

### 5.1 ContentsRuntime: 워커 N개가 콘텐츠를 프레임 단위로 실행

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

### 5.2 더미와 UE 클라이언트가 같이 쓰는 패킷 처리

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
- 그래서 18000명 규모의 더미 부하 시험에서도 UE 클라이언트와 같은 패킷 처리와 상태 갱신 코드를 검증한다. 더미가 잡은 이동 거절(6.2)도 이 공용 코드에서 고쳤고, 고친 코드가 그대로 UE에 들어간다.

## 6. 검증 환경과 문제 해결 사례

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

### 6.1 밀집 지역 송신 병목: 한곳 밀집 한계 약 200명 → 1500명

300명 밀집에서 프로파일러로 맵 스레드 시간의 약 96 %가 `WSASend` 호출이고, 한 번에 담긴 패킷이 평균 1.13개인 것을 확인했다. 받는 세션마다 그 자리에서 송신하던 것을 프레임 끝에 세션마다 한 번 IOCP 워커로 넘기도록 바꿨다.

| 인원 | 변경 전 `Map.Update` 평균 / 최대 | 변경 후 평균 / 최대 | 변경 후 WSASend 한 번의 패킷 수 |
| --- | --- | --- | --- |
| 400 | 38.6 ms / 877 ms | 1.29 ms / 6 ms | 14.6 |
| 500 | 39초(분당 1프레임) | 1.89 ms / 6 ms | 18.3 |
| 1000 | - | 4.9 ms / 9.5 ms | 35.4 |
| 1500 | - | 11.8 ms / 24.1 ms | 53.5 |

같은 PC에서 같은 조건으로 잰 값이다. 서버와 더미를 나눈 구성에서도 1500명이 20 FPS를 유지했다.
[관련 소스](Server/GameServer/Map/CMap.cpp) · [측정 결과](Docs/Server/008_맵_입장과_이동_동기화.md) (9.3~9.4절) · [작업 계획과 회차별 수치](Docs/Plan/Server/018_맵_프레임_송신_지연_계획.md)

### 6.2 스킬 사용 뒤 이동 거절

더미의 정합성 검사가 LAN 8000명 시험에서 이동 거절을 실패로 잡았다. 서버 거절 로그와 더미 송신 간격 계측으로, 클라이언트는 스킬을 보낸 시각부터, 서버는 승인한 시각부터 이동 잠금을 센다는 것을 찾았다. 클라이언트도 승인 응답부터 세도록 통일한 뒤 같은 조건에서 이동 요청 16.5만 건 중 거절 0건이었다.
[관련 소스](Client/GameClientLib/CSkillState.cpp) · [추적 과정](Docs/Server/009_전투와_스킬.md) (10.2절)

### 6.3 동접 증가에 따른 응답 지연의 위치

이동 응답 평균이 5000명 59 ms에서 6000명 159 ms, 8000명 약 200 ms로 늘었다. 그동안 서버의 맵 프레임은 밀리지 않았고 WSASend 대기도 늘지 않았으며, 노드별 인원이 달라도 지연이 같았다. 부하 중에는 게임 프로세스를 거치지 않는 ICMP도 6 ms에서 103 ms로 늘었다. 서버 처리 시간과 외부 ICMP 지연을 비교한 결과, 측정 환경의 네트워크 경로를 주요 지연 원인으로 판단했다.
[측정 결과](Docs/Server/009_전투와_스킬.md) (10.3절) · [LAN 경로 한계](Docs/Infra/005_LAN_부하_시험_경로_한계.md)

### 6.4 워커 부하 불균형과 자동 인계

맵을 등록 수로만 배정해 비용이 큰 필드 맵 둘이 한 워커에 모이면 그 워커만 프레임이 밀렸다. 워커별 프로파일로 점유를 확인하고, 점유 80 % 이상이 이어진 워커의 맵을 한가한 워커로 옮기는 인계 정책을 넣었다. 개발 PC의 같은 부하에서 가장 바쁜 워커 점유가 69~96 %에서 47~67 %로 내려갔다.
[관련 소스](Server/ContentsRuntimeLib/CContentsRuntime.cpp) · [비교 결과](Docs/Server/004_콘텐츠_런타임과_워커_인계.md) (6.2절)

## 7. 문서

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
