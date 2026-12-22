# 서버 IOCP와 세션 수명

`ServerNetworkLib`의 현재 구현을 기준으로, 접속을 수락한 뒤 패킷을 주고받고 세션 슬롯을 반환하기까지의 흐름을 정리한다. 채팅은 네트워크와 콘텐츠가 만나는 예제로만 사용한다. 로그인부터 채팅 응답까지는 [채팅 패킷 송수신 흐름](002_채팅_패킷_송수신_흐름.md)을 참고한다.

## 세션 수명 한눈에 보기

```mermaid
flowchart TD
    A["AcceptEx: 수락 후보 대기"] --> B{"등록에 성공했는가?"}
    B -->|아니오| C["소켓 닫기 · 후보를 풀에 반환"]
    B -->|예| D["세션 ID 부여 · 등록 세션 슬롯에 게시"]
    D --> E["OnAccept 통지 · 첫 PostRecv 시도"]
    E --> F["수신 완료 처리 · 콘텐츠 송신 요청"]
    F --> G["종료 감지 또는 Disconnect로 취소 요청"]
    G --> H["남은 I/O 완료와 임시 사용을 정리"]
    H --> I["카운트 0에서 해제 비트 설정"]
    I --> J["소켓 닫기 · OnClientLeave 통지"]
    J --> K["큐 정리 · 세션을 풀에 반납 · 빈 슬롯 반환"]
```

등록 세션의 대표 경로다. 등록 전에 실패한 후보는 `OnClientLeave()`나 등록 세션 슬롯 반환을 거치지 않는다. 등록된 세션은 `Disconnect()` 호출 여부와 관계없이 남아 있던 카운트가 0이 되어야 해제 단계에 들어간다.

## 1. 역할과 실행 스레드

| 구성 | 역할 |
| --- | --- |
| `CServer` | 리슨 소켓, IOCP와 워커, 수락 대기 배열과 등록 세션 배열을 관리한다. 완료 통지를 분기하고 세션의 등록·해제를 담당한다. |
| `CSession` | 연결 하나의 소켓, `OVERLAPPED`, 수신 페이지와 미완성 프레임, 송수신 큐와 진행 중 송신 묶음을 관리한다. |
| 콘텐츠 | 세션 ID로 수신 큐에서 패킷을 꺼내 처리하고, 응답 송신이나 연결 종료를 요청한다. 세션 객체를 직접 보관하거나 반환하지 않는다. |

IOCP 워커는 `GetQueuedCompletionStatus()`에서 꺼낸 수락·수신·송신 완료를 처리한다. 채팅의 `OnAccept()`와 `OnClientLeave()`는 콘텐츠의 입장·퇴장 작업을 `PostCompletion()`으로 게시한다. 실제 입장·퇴장 작업과 `OnUpdate()`의 패킷 처리는 콘텐츠 워커가 실행한다. 콘텐츠가 `SendPacket()`을 요청할 때 송신 큐 등록과 첫 `PostSend()` 시도는 호출한 스레드에서 할 수 있다. **모든 소켓 요청이 IOCP 워커에서만 시작되는 구조는 아니다.**

## 2. 수락 대기 → 세션 등록

1. `CServer::Start()`는 리슨 소켓을 준비하고 IOCP에 연결한 뒤 초기 `AcceptEx`를 건다. IOCP 워커를 만든 뒤 `OnServerReady()`를 호출하고, `Start()`를 호출한 스레드는 워커 종료를 기다린다.
2. `PostAcceptEx()`는 풀에서 수락 후보 `CSession`을 가져와 `m_pAcceptExSessions`에 넣는다. 이때는 아직 등록 세션이 아니다. 수락 대기 인덱스는 `OVERLAPPED`에서 찾고, 등록 세션 인덱스는 별도로 빈 슬롯 스택 `m_stackDisconnectIndex`에서 꺼낸다. **`ACCEPTEX_COUNT`는 수락 게시를 시도할 슬롯 수, `MAX_SESSION_COUNT`는 등록 세션 슬롯 수**다. 초기 게시 루프는 개별 실패로 중단하지 않으므로 `OnServerReady()`가 모든 슬롯의 게시 성공을 뜻하지는 않는다.
3. 완료를 받은 워커는 `AcceptExCompleted()`에서 수락 소켓 컨텍스트를 갱신하고 IOCP 연결을 요청한 뒤, `OnConnectionRequest()`와 빈 슬롯 확보를 거친다. 등록할 때 상위 16비트의 슬롯 인덱스와 증가 ID를 조합해 `sessionId`를 만들고 `m_pSessions`에 세션을 게시한다. 슬롯을 재사용해도 같은 슬롯의 이전 ID와 새 ID를 구분한다.
4. 등록에 성공하면 워커가 `OnAccept()`를 호출한 뒤 첫 `PostRecv()`를 시도한다. 중단 중이 아니면 같은 수락 대기 인덱스에 다음 `AcceptEx`를 건다. 등록 전 완료 처리에서 실패하면 소켓을 닫고 후보를 직접 반환한다. 등록·카운트한 뒤 중단 상태를 감지하면 `AcceptExCompleted()`가 `Disconnect()`를 먼저 요청하고도 성공을 반환한다. 워커는 `OnAccept()`와 첫 `PostRecv()` 시도까지 진행하며, 후보 직접 반환이 아닌 등록 세션 해제 경로로 정리한다.

## 3. 수신 페이지와 `RecvPacketPtr`

게임 서버가 `DrainPlayerPackets()`에서 세션 참조를 한 번 잡고, 큐에서 꺼낸 패킷을 한 건씩 바로 처리하는 흐름이다.

```mermaid
sequenceDiagram
    participant IO as IOCP 워커
    participant S as 세션 큐와 진행 중 버퍼
    participant C as 게임 서버의 수신 루프
    Note over IO,S: PostRecv가 확보한 페이지에 대한 수신 완료
    IO->>S: RecvCompleted에서 완성된 View를 수신 큐에 등록
    C->>S: AcquireRecvSession으로 세션 참조 획득 시도
    Note over S: 카운트 증가 · 해제 비트와 전체 세션 ID 확인
    S-->>C: 수신 스코프 반환
    opt 세션 참조를 획득한 경우
        loop 큐가 비거나 상한에 닿거나 핸들러가 거절할 때까지
            C->>S: PopRecvPacket으로 한 건 꺼내기
            S-->>C: RecvPacketPtr로 View 소유권 이전
            Note over C: 패킷이 있으면 즉시 핸들러 실행
        end
        C->>S: 수신 스코프 소멸로 카운트 감소
        Note over S: 카운트가 0이면 세션 해제 시도
    end
```

- **수신 요청:** `PostRecv()`가 `CRecvBuffer` 페이지를 확보하고 완료 통지까지 그 참조를 유지한다. 완료 통지가 오지 않는 즉시 게시 실패는 요청한 쪽에서 정리한다. 워커가 실패 또는 0바이트 수신 완료를 받으면 페이지와 미완성 프레임을 정리하고, 해당 요청의 카운트를 내린다.
- **프레임 완성:** `RecvCompleted()`는 헤더 코드·길이를 확인하고 `Net`에서는 복호화·체크섬까지 검사한다. 한 수신 페이지에 온전히 들어 있는 프레임은 페이지 참조와 오프셋을 가진 `CSerializableBufferView`로 만든다. 헤더나 본문이 나뉜 프레임은 `m_pDelayedBuffer`에 이어 붙이고, 완성된 뒤에야 큐에 넣는다. 수신 완료가 잘 처리되면 다음 `PostRecv()`를 걸고, 검증 실패면 연결 종료를 요청한다.
- **세션 참조:** `AcquireRecvSession()`은 슬롯 범위와 후보 포인터를 확인하고, 기존 방식으로 I/O 카운트를 올린 뒤 해제 비트와 전체 세션 ID를 확인한다. 검증 실패로 획득하지 못한 경우 올린 카운트를 즉시 반납한다. 획득에 성공하면 수신 스코프가 소멸할 때 반납하며, 감소 결과가 0이면 기존 `ReleaseSession()`을 호출한다. 슬롯 관리 방식은 바꾸지 않는다.
- **콘텐츠 인계:** `CGameServer`는 `DrainPlayerPackets()` 한 번에 수신 스코프 하나만 사용한다. 큐가 비거나 64건을 처리했거나 핸들러가 거절하면 루프를 끝낸다. 한 건을 `RecvPacketPtr`로 꺼낼 때마다 바로 처리하므로 중간 패킷 목록을 만들지 않는다. 세션 참조는 핸들러 실행 중에도 유지된다. Hub에는 `PlayerId`만 노출한다. 기존 `TryPopRecvPacket()` 호출자는 출력 핸들을 비우고 같은 절차로 한 건만 꺼내는 인터페이스를 그대로 쓴다.
- **수신 방식(`ERecvMode`):** 완성된 패킷을 넘기는 방식은 서버 구현이 정한다. 설정 파일에서 읽지 않고 파생 서버가 `Start()` 전에 `SServerNetworkSettings::m_recvMode`를 채운다(기본 `Mailbox`).
  - `Mailbox`: 위의 수신 큐에 넣고 프레임 루프가 `AcquireRecvSession()`으로 꺼낸다. 프레임마다 세션을 도는 서버(GameServer)용이다.
  - `Direct`: 수신 큐를 거치지 않고 `RecvCompleted()`가 패킷마다 `OnRecv(sessionId, packet)`을 부른다. 로그인·경매장처럼 프레임 없이 요청마다 처리하는 서버용이다. 호출 스레드는 수신을 완료한 IOCP 워커다. 같은 세션은 수신이 하나씩만 걸려 있어 순서대로 하나씩 들어오고, 다른 세션은 여러 워커에서 동시에 들어오므로 공유 상태는 구현이 동기화한다. 수신 I/O 카운트가 세션 수명을 보장하므로 수신 스코프는 쓰지 않는다. 패킷은 반환 뒤 라이브러리가 해제한다. 오래 걸리는 처리는 그 워커의 다른 송수신을 멈추므로 구현이 다른 스레드로 넘긴다.
  - `OnRecv()`가 `false`를 반환하면 같은 수신에 뒤따른 패킷은 넘기지 않고 연결 종료를 요청한다. 핸들러 안에서 `Disconnect()`를 직접 부르지 않는다. 기본 구현은 `false`라서, `Direct`인데 재정의하지 않은 서버는 첫 패킷에서 끊긴다.
  - **패킷 생성기 연결:** 생성된 `<프로토콜>::DispatchServerPacket(sessionId, message, handler)`은 `OnRecv()`와 앞 두 인자·반환값이 같다. Direct 서버는 `OnRecv()`에서 그대로 부른다. 새 서버는 자기 프로토콜 스키마(예: `Login`)를 추가하면 그 네임스페이스의 `DispatchServerPacket`과 `IServerPacketHandler`가 생긴다. 읽지 못한 opcode, 표에 없는 opcode, 역직렬화 실패, 핸들러 거절은 모두 `false`가 되어 세션이 끊긴다(GameServer `DrainPlayerPackets()`의 실패 처리와 같다). 느린 핸들러 로그가 필요하면 `outOpcode`·`outElapsed`를 받아 `OnRecv()`에서 남긴다.

    ```cpp
    class CLoginServer final : public ServerNetworkLib::CServer, private Login::IServerPacketHandler
    {
        bool OnRecv(UINT64 sessionId, CSerializableBufferView &packet) noexcept override
        {
            return Login::DispatchServerPacket(sessionId, packet, *this);
        }
    };
    ```

  - **Direct 핸들러 구현 규칙**
    - 핸들러는 IOCP 워커에서 불리고, 다른 세션의 핸들러가 동시에 돈다. 핸들러끼리 함께 쓰는 상태(계정 목록, 경매 물품 등)는 구현이 동기화한다. 생성 코드의 패킷 카운터(atomic)와 프로파일 지점은 여러 스레드에서 불러도 된다.
    - 세션을 끊으려면 `false`를 반환한다. 핸들러 안에서 `Disconnect()`를 부르지 않는다.
    - 응답은 생성된 `CServerPacketSender`로 보낸다. `SendPacket()`은 IOCP 워커에서도 바로 송신을 건다. 지연 송신(`BeginDeferredSend()`·`FlushDeferredSend()`)은 맵 프레임용이라 쓰지 않는다.
    - 받은 패킷(`packet`)은 핸들러가 반환하면 해제된다. 나중에 쓸 값은 핸들러 안에서 복사한다.
    - DB 조회처럼 오래 걸리는 처리는 그 워커의 다른 세션 송수신을 멈춘다. 작업을 다른 스레드로 넘기고 `true`를 바로 반환한 뒤, 결과가 나오면 그 스레드에서 세션 ID로 송신한다. 그 사이 세션이 끊겼다면 송신은 무시된다.
- **반환:** 전송 계층의 세션 수명과 이미 꺼낸 패킷의 수명은 별개다. 큐에서 꺼낸 View는 `RecvPacketPtr`가 소유하고, 페이지를 참조하는 View는 자신이 가진 페이지 참조로 데이터를 유지한다. 수신 요청 쪽 참조와 마지막 View 참조가 모두 사라져야 페이지가 풀로 돌아간다. 세션에 남은 큐 항목은 `CSession::Clear()`가 반환한다.

## 4. 송신 큐와 `SendPacketPtr`

1. 콘텐츠는 `MakePacket()`으로 만든 `SendPacketPtr`를 가지고 송신을 요청한다. `CServer::SendPacket()`은 큐에 넣기 전에 보내는 스레드에서 프레이밍한다(헤더, `Net`이면 체크섬과 인코딩까지). 이미 프레이밍한 버퍼는 건너뛰므로 같은 버퍼를 여러 세션에 보내도 한 번만 한다. 등록해 둔 세션 ID에 대한 요청이 유효 경로를 통과하면 `CSession::SendPacket()`이 버퍼 참조를 올리고 송신 큐에 넣는다. 큐에 들어간 참조는 호출자가 가진 핸들과 별개다. 송신 큐 상한(`MAX_PENDING_SEND_COUNT`)을 넘으면 연결 종료를 요청한다(`send_queue_overflow`).
   - 세션은 송신 큐를 둘 가지고 수신 방식에 따라 하나만 쓴다. 넣는 스레드 수가 다르기 때문이며, NetworkLib은 락을 쓰지 않는다. 구분은 `CSession`의 `enqueueSendBuffer()`·`dequeueSendBuffer()`·`isSendQueueEmpty()`에만 있다.

     | 수신 방식 | 송신 큐 | 넣는 쪽 | 상한을 넘으면 |
     | --- | --- | --- | --- |
     | `Mailbox` | `CLFSpscQueue`(고정 크기, 노드 할당 없음) | 세션을 소유한 콘텐츠 하나 | 넣지 않고 올린 참조를 되돌린다 |
     | `Direct` | `CLfQueue`(넣을 때 노드 할당) | IOCP 워커, DB 콜백 등 여러 스레드 | 넣은 뒤 확인하고, 남은 참조는 `Clear()`가 내린다 |

   - Mailbox에서 소유 콘텐츠는 한 번에 한 워커에서만 돌고, 맵 이동·워커 인계는 메일박스(락)를 거친다. 다른 콘텐츠 소속 플레이어에게 보낼 때나 DB 콜백에서는 직접 넣지 않고 소유 콘텐츠로 작업을 넘긴다.
   - Direct는 어느 스레드에서 보내도 되지만, 서로 다른 스레드가 보낸 패킷 사이의 순서는 정해지지 않는다.
   - 꺼내는 쪽은 두 방식 모두 `m_sendFlag`를 잡은 `PostSend()` 하나와, I/O 참조가 0일 때만 도는 `Clear()`다.
2. `PostSend()`는 `m_sendFlag`로 동시에 두 송신을 걸지 않도록 한다. 큐에서 꺼낸 버퍼를 `m_pSendBuffers`에 보관하며, 최대 `kWsasendMaxBufferCount`개의 `WSABUF`를 한 번의 `WSASend()`에 넘긴다.
   - `m_sendFlag`의 최하위 비트는 송신 권한 보유, 최상위 비트(`sm_enqueueFlag`)는 새 패킷이 들어왔다는 표시다. `CSession::SendPacket()`은 큐에 넣은 뒤 최상위 비트를 켠다.
   - 권한을 잡을 때는 최상위 비트를 건드리지 않는다. 권한을 가진 스레드만, 큐가 비었는지 확인하기 **전에** 지운다. 확인한 뒤 들어온 패킷은 비트를 다시 켜므로 권한을 놓는 CAS가 실패하고, 큐를 다시 확인한다.
   - 이 순서를 어기면 패킷이 큐에 남거나 재귀가 끝나지 않는다. 발생 순서는 아래 "`m_sendFlag` 경합"에 적었다.
3. `SendCompleted()`는 완료 묶음의 참조를 내리고 플래그를 풀어 다음 송신을 시도한다. 완료 처리에서 빠진 남은 묶음과 대기 큐는 `Clear()`에서 반환한다. **송신 요청이나 완료는 상대 앱이 패킷을 처리했다는 뜻이 아니다.**

### `m_sendFlag` 경합: 송신 유실과 끝나지 않는 재귀

2026-12-22에 고친 문제다. Mailbox와 Direct 모두 해당하며, 넣는 스레드가 하나여도 송신 완료를 처리하는 IOCP 워커와 겹치면 생긴다.

```cpp
// 수정 전: 권한을 잡으면서 enqueue 비트까지 지운다.
if ((InterlockedExchange(&m_sendFlag, TRUE) & ~(sm_enqueueFlag)) == TRUE)
    return FALSE;
if (isSendQueueEmpty())
    // CAS(TRUE → FALSE)로 권한을 놓는다. enqueue 비트가 켜져 있으면 실패하고 PostSend(TRUE)를 부른다.

// 수정 후: 권한만 잡고, 잡은 스레드가 큐를 확인하기 전에 비트를 지운다.
if ((InterlockedOr(&m_sendFlag, TRUE) & TRUE) == TRUE)
    return FALSE;
InterlockedAnd(&m_sendFlag, TRUE);
if (isSendQueueEmpty())
    // 위와 같다.
```

아래에서 A는 앞선 송신의 완료를 처리하는 스레드, B는 패킷을 보내는 스레드다.

**송신 유실**

| 순서 | A | B | 큐 | 권한 | enqueue 비트 |
| --- | --- | --- | --- | --- | --- |
| 1 | `PostSend`에서 큐가 비어 있지 않음을 본다 | | 1개 | 없음 | 켜짐 |
| 2 | | 권한을 잡아 그 패킷을 보내고, 완료 통지로 권한이 풀린다 | 0개 | 없음 | 꺼짐 |
| 3 | 권한을 잡는다. 큐가 비어 있어 놓으려 한다 | | 0개 | A | 꺼짐 |
| 4 | | 새 패킷을 넣고 비트를 켠다 | 1개 | A | 켜짐 |
| 5 | | `InterlockedExchange(TRUE)`가 비트를 지운다. A가 보내는 중이라 보고 나간다 | 1개 | A | **꺼짐** |
| 6 | 비트가 없어 CAS가 성공하고 나간다 | | **1개** | 없음 | 꺼짐 |

- 발생 조건: 1과 3 사이에 다른 스레드의 송신과 완료가 모두 끝나고, 3과 6 사이에 새 패킷이 들어온다.
- 남은 패킷은 그 세션에 다음 송신이 있어야 함께 나간다. 통지가 이어지는 GameServer에서는 곧 풀린다.
- **클라이언트가 응답을 받아야 다음 요청을 보내는 구조면 무한 대기가 된다.** 다음 송신을 일으킬 요청이 오지 않기 때문이다. Direct 요청·응답 서버가 여기에 해당한다.
- 수정 후에는 5에서 비트가 남아 6의 CAS가 실패하고, A가 큐를 다시 확인해 보낸다.

**끝나지 않는 재귀**

| 순서 | A | B | 큐 | 권한 | enqueue 비트 |
| --- | --- | --- | --- | --- | --- |
| 1 | `PostSend`에서 큐가 비어 있지 않음을 본다 | 패킷을 넣었고 비트는 아직 켜지 않았다 | 1개 | 없음 | 꺼짐 |
| 2 | | (다른 스레드가 그 패킷을 보내고 완료까지 끝낸다) | 0개 | 없음 | 꺼짐 |
| 3 | 권한을 잡는다 | | 0개 | A | 꺼짐 |
| 4 | | 비트를 켠다. 큐가 비어 있어 `PostSend`에서 바로 나간다 | 0개 | A | **켜짐** |
| 5 | 큐는 비었는데 비트 때문에 CAS가 실패해 `PostSend(TRUE)`를 부른다 | | 0개 | A | 켜짐 |
| 6 | 비트를 지우는 곳이 없어 5를 반복한다 | | 0개 | A | 켜짐 |

- 발생 조건: B가 큐에 넣고 비트를 켜기까지의 사이에 다른 스레드가 그 패킷을 보내 완료까지 끝내고, A가 빈 큐로 권한을 잡은 뒤에 비트가 켜진다.
- 그 사이 이 세션에 새 패킷이 들어오지 않으면 스택 오버플로(`0xC00000FD`)로 프로세스가 종료된다.
- 수정 후에는 `PostSend(TRUE)`가 들어올 때마다 비트를 먼저 지우므로 한 번 더 확인하고 끝난다.

**재현과 확인**

경합 구간이 짧아 지연 없이는 수정 전 코드도 `ServerRecvDirectTests`를 통과한다. 아래 구간에 0~100 µs 무작위 지연을 임시로 넣어 확인했다(지연 코드는 저장소에 없다). 실제 부하 시험에서 발생했다는 기록은 없다.

| 문제 | 지연을 넣은 곳 | 수정 전 | 수정 후 |
| --- | --- | --- | --- |
| 송신 유실 | 권한을 잡기 직전, 권한을 놓는 CAS 직전 | 8회 중 8회 실패 | 12회 모두 통과 |
| 끝나지 않는 재귀 | 큐에 넣고 비트를 켜기 직전, 권한을 잡기 직전 | 8회 중 7회 스택 오버플로 | 12회 모두 통과 |

## 5. 연결 종료와 슬롯 반환

| 구분 | 코드가 추적하는 것 |
| --- | --- |
| `m_ioCountAndRelease` | 진행 중인 I/O와 세션을 사용하는 코드의 임시 카운트, 그리고 해제 진입을 표시하는 `sm_releaseFlag`. `ReleaseSession()`은 값이 `0`일 때만 CAS로 해제 비트를 세운다. |
| 패킷·수신 페이지 참조 | 큐, 진행 중 송신 묶음 또는 콘텐츠가 버퍼를 얼마나 오래 사용할 수 있는지. 세션 카운트가 아님. |

`SendPacket()`과 `Disconnect()`는 `AcquireRecvSession()`과 달리 슬롯 범위와 `nullptr`을 검사하지 않는다. 앱은 `OnAccept()`로 받은 세션 ID를 사용한다. `Stop()`의 순회는 비어 있지 않은 슬롯을 `Disconnect()`에 넘기며, 현재 연결인지 확인하는 것은 그 함수의 해제 비트·전체 ID 비교다.

1. `Disconnect()`는 ID와 해제 상태를 확인하고 `m_cancelIoCalled`를 세운 뒤 `CancelIoEx()`를 호출한다. 이 시점은 **취소 요청**이며 세션 반환은 아니다. 완료 소비 또는 임시 사용 종료로 카운트가 0이 된 쪽에서 `ReleaseSession()`을 시도한다.
2. 해제 비트를 얻은 경로는 직접 정리하거나, `isPqcs`가 전달된 해제 진입이라면 IOCP에 `ReleaseSession` 완료 항목을 게시해 워커의 `ReleaseSessionPqcs()`로 넘긴다. `Disconnect(..., TRUE)`를 호출해도 그 호출에서 해제에 진입하지 못하면, 이후 실제 완료에 의한 해제는 일반 경로를 탈 수 있다.
3. 두 해제 경로 모두 **소켓 닫기 → 이전 ID로 `OnClientLeave()` 호출 → `CSession::Free()`의 `Clear()`와 풀 반납 → 세션 수 감소 → 빈 슬롯 인덱스 반환** 순서다. `OnClientLeave()` 호출은 콘텐츠의 퇴장 작업이 끝났다는 뜻이 아니다. 슬롯은 새 세션에 재사용할 수 있게 되며, 현재 코드는 슬롯 포인터를 `nullptr`로 지우는 대신 다음 등록 때 덮어쓰므로 슬롯 포인터가 있다는 사실만으로 살아 있는 연결로 판단하지 않는다.
4. `CServer::Stop()`은 중단 표시를 세우고 리슨 소켓을 닫은 뒤 세션 배열을 훑으며 종료를 요청한다. 등록 세션 수가 0이 되면 워커 실행 플래그를 내리고 종료 통지를 넣는다. 이 수치가 0이어도 수락 대기 후보나 그 완료 통지까지 모두 회수했다는 뜻은 아니다. 현재 `ChatServer`의 `/exit`는 이 경로를 호출하지 않고 콘텐츠를 정리한 뒤 프로세스를 종료한다. **채팅의 `/exit` 결과는 `CServer::Stop()`의 전체 정리를 검증한 결과가 아니다.**

## 코드와 검증 범위

- [CServer.cpp](../../Server/NetworkLib/CServer.cpp): `Start()` → `PostAcceptEx()` → `AcceptExCompleted()` → `WorkerThread()` → `Disconnect()`와 두 해제 함수.
- [CSession.h](../../Server/NetworkLib/CSession.h), [CSession.cpp](../../Server/NetworkLib/CSession.cpp): 큐 등록과 `PostRecv()` / `RecvCompleted()`, `PostSend()` / `SendCompleted()`, `Clear()`.
- [CChatServer.cpp](../../Tests/Chatting/Server/CChatServer.cpp), [CChatContents.cpp](../../Tests/Chatting/Server/CChatContents.cpp): 접속·퇴장 통지, 콘텐츠에서의 수신 큐 소비와 공용 알림 송신.
- [Direct 수신 루프백](../../Tests/ServerRecvView/ServerRecvDirectTests.cpp)은 `python -B Tests/ServerRecvView/run_server_recv_view.py --direct`로 실행한다. 한 번에 보낸 여러 패킷이 순서대로 `OnRecv()`에 들어오고 수신 큐에는 남지 않는지, `false` 반환 뒤의 패킷은 넘기지 않고 세션이 끊겨 해제되는지, 여러 스레드가 한 세션에 동시에 보낸 패킷이 빠지거나 겹치지 않고 스레드별 순서대로 도착하는지, 뒤따르는 송신이 없을 때 마지막 패킷이 큐에 남지 않는지 확인한다.
- [송신 큐 포화 루프백](../../Tests/ServerRecvView/ServerSendQueueFullTests.cpp)은 `python -B Tests/ServerRecvView/run_server_recv_view.py --send-queue-full`로 실행한다. Mailbox 세션의 송신 큐가 가득 차면 넣지 못한 버퍼의 참조를 바로 되돌리고, 연결을 끊은 뒤 큐에 남은 버퍼의 참조까지 모두 내리는지 확인한다.
- [수신 스코프 루프백](../../Tests/ServerRecvView/ServerRecvScopeTests.cpp)은 `python -B Tests/ServerRecvView/run_server_recv_view.py --scope`로 실행한다. 하나의 스코프에서 FIFO 수신, 단건 수신과의 혼용, 같은 슬롯의 다른 ID 및 해제 중 세션의 거절, 스코프 종료 전후의 단절 처리와 패킷 데이터 수명을 확인한다.
- [채팅 루프백](../../Tests/Chatting/test_server_event_input.py)의 `chat`·`chat-lan`은 두 클라이언트 사이의 실제 왕복을 본다. [고정 맵 루프백](../../Tests/WorldServer/test_fixed_maps.py)의 `migration_round_trip`은 분할 입력 중 응답이 없고 프레임을 완성한 뒤 순서대로 응답하는지 본다. 소켓에서 나눠 보냈다는 사실만으로 개별 IOCP 완료 경계, View 주소 동일성 또는 풀 반환 횟수까지 확인한 것은 아니다.
- 위 두 루프백은 세션이 남아 있을 때의 `Stop()` 전체 경로, 중단과 수락 완료의 경합, `AcceptEx` 즉시 실패·슬롯 포기, 슬롯 재사용 중 이전 ID 접근을 각각 검증하는 전용 시험은 아니다.
