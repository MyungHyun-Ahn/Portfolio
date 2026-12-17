#pragma once

namespace DummyClient
{
	// 설정 로드, 게임 데이터 로드, 앱 워커 실행, 종료 정리, 결과 파일 저장을 맡는다.
	class CDummyRunner final
	{
	public:
		// 종료 코드: 0 정상, 1 검증 실패, 2 설정 오류
		[[nodiscard]]
		int Run(TClock::time_point processStart);

	private:
		struct SAppWorkerResult
		{
			DWORD m_threadId = 0;
			size_t m_clientCount = 0;
			UINT64 m_readyCount = 0;
			UINT64 m_terminalCount = 0;
		};

		void runClients(const ClientNetworkLib::SClientNetworkSettings &networkSettings, TClock::time_point deadline);
		// 설정에서 켠 기능별 행동과 검증기를 봇에 붙인다.
		void attachFeatures(CDummyClient &client, SDummyRunStats &stats) const;

		[[nodiscard]]
		bool writeRunSummary(const std::filesystem::path &path, const std::string &runId,
			const ClientNetworkLib::SClientNetworkSettings &networkSettings, long long startUnixMilliseconds, int exitCode) const;
		// 결과 파일의 "view" 항목
		void writeViewSection(std::ostream &file) const;
		// 결과 파일의 "intervals" 항목. 구간마다 그 구간에 생긴 값만 쓴다.
		void writeIntervalsSection(std::ostream &file) const;

	private:
		std::vector<SAppWorkerResult> 	m_appWorkers;
		Config::SDummyClientConfig		m_config;
		SDummyRunStats 					m_stats;
		// 실행 시작부터 구간 경계마다 모든 앱 워커를 합친 누적 통계. 마지막 경계 뒤는 m_stats와의 차이다.
		std::vector<SDummyRunStats> 	m_intervalTotals;
	};
}
