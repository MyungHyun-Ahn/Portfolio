// PacketGenerator generated file. Do not edit.
#include "pch.h"
#include <utility>
#include <new>
#include "NetworkCommonLibPch.h"
#include "CSerializableBuffer.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "CClientManager.h"
#include "CClient.h"
#include "ClientPacketDispatch.g.h"
#include "GameClient.g.h"

namespace Game
{
	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqLogin(const SReqLogin &packet) noexcept
	{
		auto spBuffer = NetworkCommonLib::CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return nullptr;
		}

		*spBuffer << static_cast<std::uint16_t>(EPacketType::ReqLogin) << packet;
		if (!spBuffer->IsValid())
		{
			return nullptr;
		}
		return spBuffer;
	}

	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqSkill(const SReqSkill &packet) noexcept
	{
		auto spBuffer = NetworkCommonLib::CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return nullptr;
		}

		*spBuffer << static_cast<std::uint16_t>(EPacketType::ReqSkill) << packet;
		if (!spBuffer->IsValid())
		{
			return nullptr;
		}
		return spBuffer;
	}

	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqMoveStart(const SReqMoveStart &packet) noexcept
	{
		auto spBuffer = NetworkCommonLib::CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return nullptr;
		}

		*spBuffer << static_cast<std::uint16_t>(EPacketType::ReqMoveStart) << packet;
		if (!spBuffer->IsValid())
		{
			return nullptr;
		}
		return spBuffer;
	}

	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqMoveStop(const SReqMoveStop &packet) noexcept
	{
		auto spBuffer = NetworkCommonLib::CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return nullptr;
		}

		*spBuffer << static_cast<std::uint16_t>(EPacketType::ReqMoveStop) << packet;
		if (!spBuffer->IsValid())
		{
			return nullptr;
		}
		return spBuffer;
	}

	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqRevive(const SReqRevive &packet) noexcept
	{
		auto spBuffer = NetworkCommonLib::CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return nullptr;
		}

		*spBuffer << static_cast<std::uint16_t>(EPacketType::ReqRevive) << packet;
		if (!spBuffer->IsValid())
		{
			return nullptr;
		}
		return spBuffer;
	}

	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqWorldMove(const SReqWorldMove &packet) noexcept
	{
		auto spBuffer = NetworkCommonLib::CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return nullptr;
		}

		*spBuffer << static_cast<std::uint16_t>(EPacketType::ReqWorldMove) << packet;
		if (!spBuffer->IsValid())
		{
			return nullptr;
		}
		return spBuffer;
	}

	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqWorldMoveCompletion(const SReqWorldMoveCompletion &packet) noexcept
	{
		auto spBuffer = NetworkCommonLib::CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return nullptr;
		}

		*spBuffer << static_cast<std::uint16_t>(EPacketType::ReqWorldMoveCompletion) << packet;
		if (!spBuffer->IsValid())
		{
			return nullptr;
		}
		return spBuffer;
	}

	bool GameClient::onRecv(NetworkCommonLib::CSerializableBuffer &message) noexcept
	{
		return DispatchClientPacket(message, *this);
	}

	bool GameClient::SendReqLogin(
		const std::wstring &loginId) noexcept
	{
		SReqLogin packet;
		try
		{
			packet.m_loginId = loginId;
		}
		catch (const std::bad_alloc &)
		{
			return false;
		}
		return this->sendPacket(MakePacketReqLogin(packet));
	}

	bool GameClient::SendReqSkill(
		std::uint32_t requestId,
		std::uint32_t skillId,
		std::uint64_t targetId,
		std::int32_t aimXCm,
		std::int32_t aimYCm,
		const std::vector<std::uint64_t> &targetIds) noexcept
	{
		SReqSkill packet;
		packet.m_requestId = requestId;
		packet.m_skillId = skillId;
		packet.m_targetId = targetId;
		packet.m_aimXCm = aimXCm;
		packet.m_aimYCm = aimYCm;
		try
		{
			packet.m_targetIds = targetIds;
		}
		catch (const std::bad_alloc &)
		{
			return false;
		}
		return this->sendPacket(MakePacketReqSkill(packet));
	}

	bool GameClient::SendReqMoveStart(
		std::int32_t destXCm,
		std::int32_t destYCm,
		std::int32_t clientXCm,
		std::int32_t clientYCm) noexcept
	{
		SReqMoveStart packet;
		packet.m_destXCm = destXCm;
		packet.m_destYCm = destYCm;
		packet.m_clientXCm = clientXCm;
		packet.m_clientYCm = clientYCm;
		return this->sendPacket(MakePacketReqMoveStart(packet));
	}

	bool GameClient::SendReqMoveStop(
		std::int32_t clientXCm,
		std::int32_t clientYCm) noexcept
	{
		SReqMoveStop packet;
		packet.m_clientXCm = clientXCm;
		packet.m_clientYCm = clientYCm;
		return this->sendPacket(MakePacketReqMoveStop(packet));
	}

	bool GameClient::SendReqRevive(
		std::uint8_t useItem) noexcept
	{
		SReqRevive packet;
		packet.m_useItem = useItem;
		return this->sendPacket(MakePacketReqRevive(packet));
	}

	bool GameClient::SendReqWorldMove(
		std::uint32_t mapId,
		std::uint64_t instanceId) noexcept
	{
		SReqWorldMove packet;
		packet.m_mapId = mapId;
		packet.m_instanceId = instanceId;
		return this->sendPacket(MakePacketReqWorldMove(packet));
	}

	bool GameClient::SendReqWorldMoveCompletion() noexcept

	{
		SReqWorldMoveCompletion packet;
		return this->sendPacket(MakePacketReqWorldMoveCompletion(packet));
	}
}
