#include "pch.h"
#include "SClientNetworkSettings.h"
#include "Move/SMoveBehaviorConfig.h"
#include "Hunt/SHuntBehaviorConfig.h"
#include "Config/SReconnectConfig.h"
#include "View/SViewConfig.h"
#include "Config/SDummyClientConfig.h"
#include "Move/SMoveStats.h"
#include "Hunt/SHuntStats.h"
#include "Skill/SSkillStats.h"
#include "View/SViewStats.h"
#include "SDummyRunStats.h"
#include "CDummyRunner.h"
#include "Packet/Game/Custom/GameProtocol.h"

int main(void)
{
	MHLib::diagnostics::CCrashDump::Init();
	const auto processStart = DummyClient::TClock::now();
	MHLib::utils::g_pLogger = MHLib::utils::CLogger::GetInstance();
	MHLib::utils::g_pLogger->SetMainDirectory(L"LogFile");
	NetworkCommonLib::CEncryption::sm_packetKey = Game::kPacketKey;
	DummyClient::CDummyRunner runner;
	const int exitCode = runner.Run(processStart);
	fflush(nullptr);

	// 채팅 더미와 같은 정적 풀 종료 경계. 모든 클라이언트 IO와 결과 파일은 위에서 정리한다.
	ExitProcess(static_cast<UINT>(exitCode));
}
