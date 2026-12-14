#pragma once

namespace GameServer::Session
{
	// 단순 증가 PlayerId를 생성하는 제너레이터
	class CSequentialPlayerIdGenerator final
	{
	public:
		[[nodiscard]]
		PlayerId operator()() noexcept;

	private:
		uint64 m_lastPlayerId = 0;
	};

	// 세션 ID와 PlayerId를 매핑
	class CPlayerSessionRegistry final
	{
	public:
		[[nodiscard]]
		std::optional<PlayerId> GetPlayerId(uint64 sessionId) const noexcept;
		[[nodiscard]]
		std::optional<uint64> GetSessionId(PlayerId playerId) const noexcept;
		// 목록의 플레이어 중 연결이 등록된 플레이어의 세션 ID만 outSessionIds 뒤에 덧붙인다. 락은 한 번만 잡는다.
		void GetSessionIds(const PlayerIdVec &playerIds, SessionIdVec &outSessionIds) const;
		[[nodiscard]]
		std::optional<ContentsRuntimeLib::ContentsInstanceId> GetOwner(PlayerId playerId) const noexcept;

		// 이미 등록한 연결이면 기존 ID를 반환하고 소유자는 바꾸지 않는다.
		// 할당 예외가 나면 부분 등록 상태에서 계속하지 않고 서버를 종료한다.
		[[nodiscard]]
		PlayerId RegisterSession(uint64 sessionId, ContentsRuntimeLib::ContentsInstanceId ownerInstanceId) noexcept;
		// 성공 시에만 제거한 연결의 PlayerId와 현재 소유자 ID를 돌려준다.
		[[nodiscard]]
		bool RemoveSession(uint64 sessionId, PlayerId &outPlayerId,
			ContentsRuntimeLib::ContentsInstanceId &outOwnerInstanceId) noexcept;
		// 새 소유자의 정리 경로를 갖춘 뒤 호출한다. 캐릭터와 수신권은 콘텐츠 워커가 인계한다.
		[[nodiscard]]
		bool ChangeOwner(PlayerId playerId, ContentsRuntimeLib::ContentsInstanceId expectedOwnerInstanceId,
			ContentsRuntimeLib::ContentsInstanceId nextOwnerInstanceId) noexcept;
			
		void Clear() noexcept;

	private:
		// PlayerId와 세션 ID를 매핑하는 맵을 위한 RWLock
		mutable std::shared_mutex m_playerSessionsRWLock;
		// 현재는 단순 증가 ID를 사용한다.
		// - 추후 분산 서버 환경에서도 중복되지 않을 ID 생성기를 구현해야 함
		// - 64비트 ID에 밀리초 타임스탬프 39비트 + 서버 ID 15비트 + 시퀀스 9비트를 넣는 식으로 구현할 예정
		CSequentialPlayerIdGenerator m_playerIdGenerator;
		SessionPlayerUMap m_playerBySession;
		PlayerSessionUMap m_sessionByPlayer;
		PlayerOwnerUMap m_ownerByPlayer;
	};
}
