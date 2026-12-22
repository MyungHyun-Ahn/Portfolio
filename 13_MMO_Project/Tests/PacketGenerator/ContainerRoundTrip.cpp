#include "pch.h"
#include "NetworkCommonLibPch.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "IClientPacketHandler.g.h"
#include "ClientPacketDispatch.g.h"

namespace ServerNetworkLib
{
	// 이 시험은 실제 CSession을 링크하지 않고 기존 View 초기화 경계에 본문을 공급한다.
	class CSession
	{
	public:
		[[nodiscard]]
		static bool LoadTestBody(NetworkCommonLib::CSerializableBufferView &view,
			const NetworkCommonLib::CSerializableBuffer &source, int bodyBytes) noexcept
		{
			return view.tryInitHeapStorage(source.GetFullSize()) &&
				view.copy(source.GetContentBufferPtr(), source.GetHeaderSize(), bodyBytes);
		}
	};
}

namespace
{
	using NetworkCommonLib::CSerializableBuffer;
	using NetworkCommonLib::CSerializableBufferView;
	using Game::SNotiContainers;
	using Game::SSkillHit;

	constexpr std::uint16_t kOpcode = 3;
	// 스키마의 max: ids 4, hits 3, counts 3, records 2.
	constexpr std::size_t kMaxIds = 4;

	class CHandler final : public Game::IClientPacketHandler
	{
	public:
		bool HandleNotiContainers(const SNotiContainers &packet) noexcept override
		{
			++m_calls;
			m_packet = packet;
			return true;
		}

		bool HandleResTargets(const Game::SResTargets &) noexcept override
		{
			return false;
		}

		int m_calls = 0;
		SNotiContainers m_packet;
	};

	[[nodiscard]]
	SSkillHit MakeHit(std::uint64_t targetId, std::uint32_t damage, std::uint32_t hp) noexcept
	{
		SSkillHit hit;
		hit.m_targetId = targetId;
		hit.m_damage = damage;
		hit.m_hp = hp;
		return hit;
	}

	[[nodiscard]]
	bool SameHit(const SSkillHit &left, const SSkillHit &right) noexcept
	{
		return left.m_targetId == right.m_targetId && left.m_damage == right.m_damage && left.m_hp == right.m_hp;
	}

	// umap은 전송 순서가 정해져 있지 않으므로 내용으로 비교한다.
	[[nodiscard]]
	bool Same(const SNotiContainers &left, const SNotiContainers &right)
	{
		if (left.m_prefix != right.m_prefix || left.m_suffix != right.m_suffix || left.m_ids != right.m_ids ||
			left.m_counts != right.m_counts || left.m_hits.size() != right.m_hits.size() ||
			left.m_records.size() != right.m_records.size())
		{
			return false;
		}
		for (std::size_t index = 0; index < left.m_hits.size(); ++index)
		{
			if (!SameHit(left.m_hits[index], right.m_hits[index]))
			{
				return false;
			}
		}
		for (const auto &[key, hit] : left.m_records)
		{
			const auto it = right.m_records.find(key);
			if (it == right.m_records.end() || !SameHit(hit, it->second))
			{
				return false;
			}
		}
		return true;
	}

	[[nodiscard]]
	std::shared_ptr<CSerializableBuffer> MakeWire(const SNotiContainers &packet)
	{
		auto spWire = CSerializableBuffer::MakeShared();
		if (spWire == nullptr)
		{
			return nullptr;
		}
		*spWire << kOpcode << packet;
		return spWire->IsValid() ? spWire : nullptr;
	}

	// 버퍼 경로, View 경로, 디스패처 경로가 모두 같은 내용을 돌려주는지 본다.
	[[nodiscard]]
	bool CheckRoundTrip(const SNotiContainers &outgoing)
	{
		const auto spWire = MakeWire(outgoing);
		if (spWire == nullptr)
		{
			return false;
		}
		const int bodyBytes = spWire->GetDataSize();

		CSerializableBufferView view;
		std::uint16_t opcode = 0;
		SNotiContainers fromView;
		if (!ServerNetworkLib::CSession::LoadTestBody(view, *spWire, bodyBytes))
		{
			return false;
		}
		view >> opcode;
		if (opcode != kOpcode || !fromView.Deserialize(view) || view.GetDataSize() != 0 || !Same(fromView, outgoing))
		{
			return false;
		}

		CHandler handler;
		if (!Game::DispatchClientPacket(*spWire, handler) || handler.m_calls != 1 || !Same(handler.m_packet, outgoing))
		{
			return false;
		}

		// 이미 값이 든 패킷에 읽어도 이전 내용이 남지 않는다.
		const auto spAgain = MakeWire(outgoing);
		SNotiContainers fromBuffer;
		fromBuffer.m_ids = {99, 98, 97};
		fromBuffer.m_counts.emplace(1000, 1);
		*spAgain >> opcode;
		return fromBuffer.Deserialize(*spAgain) && spAgain->GetDataSize() == 0 && Same(fromBuffer, outgoing);
	}

	// 본문을 그대로 넣었을 때 View 읽기와 디스패처가 모두 거절하는지 본다. 핸들러는 불리지 않아야 한다.
	[[nodiscard]]
	bool IsRejected(const CSerializableBuffer &body)
	{
		CSerializableBufferView view;
		std::uint16_t opcode = 0;
		SNotiContainers packet;
		if (!ServerNetworkLib::CSession::LoadTestBody(view, body, body.GetDataSize()))
		{
			return false;
		}
		view >> opcode;
		if (packet.Deserialize(view))
		{
			return false;
		}
		auto spCopy = CSerializableBuffer::MakeShared();
		CHandler handler;
		return spCopy != nullptr && spCopy->Enqueue(body.GetContentBufferPtr(), body.GetDataSize()) &&
			!Game::DispatchClientPacket(*spCopy, handler) && handler.m_calls == 0;
	}

	[[nodiscard]]
	bool CheckWireFormat()
	{
		SNotiContainers packet;
		packet.m_prefix = 0x7F;
		packet.m_ids = {0x1122334455667788ULL, 2};
		packet.m_hits = {MakeHit(0x0A, 0x0B0C0D0E, 0x01020304)};
		packet.m_counts.emplace(7, 9);
		packet.m_suffix = 0x5678;
		const auto spWire = MakeWire(packet);
		// opcode, prefix, [개수 2, uint64 둘], [개수 1, 구조체 하나], [개수 1, 키 uint32, 값 uint64], [개수 0], suffix
		constexpr std::array<unsigned char, 57> kExpected{
			0x03, 0x00, 0x7F,
			0x02, 0x00, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
			0x01, 0x00, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0E, 0x0D, 0x0C, 0x0B, 0x04, 0x03, 0x02, 0x01,
			0x01, 0x00, 0x07, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
			0x00, 0x00,
			0x78, 0x56};
		return spWire != nullptr && spWire->GetDataSize() == static_cast<int>(kExpected.size()) &&
			std::memcmp(spWire->GetContentBufferPtr(), kExpected.data(), kExpected.size()) == 0 && CheckRoundTrip(packet);
	}

	[[nodiscard]]
	bool CheckSizes()
	{
		// 모두 빈 컨테이너.
		SNotiContainers empty;
		empty.m_prefix = 1;
		empty.m_suffix = 2;
		if (!CheckRoundTrip(empty))
		{
			return false;
		}

		// 모두 최대 개수.
		SNotiContainers full;
		full.m_prefix = 3;
		full.m_ids = {1, 2, 3, 4};
		full.m_hits = {MakeHit(1, 10, 100), MakeHit(2, 20, 200), MakeHit(3, 30, 0)};
		full.m_counts = {{1, 11}, {2, 22}, {3, 33}};
		full.m_records.emplace(std::uint16_t{5}, MakeHit(5, 50, 500));
		full.m_records.emplace(std::uint16_t{6}, MakeHit(6, 60, 600));
		full.m_suffix = 4;
		if (!CheckRoundTrip(full))
		{
			return false;
		}

		// 최대 개수를 하나라도 넘으면 보내지 않는다. 컨테이너마다 확인한다.
		auto spBuffer = CSerializableBuffer::MakeShared();
		SNotiContainers over = full;
		over.m_ids.push_back(5);
		if (spBuffer == nullptr || over.m_ids.size() != kMaxIds + 1 || over.Serialize(*spBuffer) || MakeWire(over) != nullptr)
		{
			return false;
		}
		over = full;
		over.m_hits.push_back(MakeHit(4, 40, 400));
		if (over.Serialize(*spBuffer))
		{
			return false;
		}
		over = full;
		over.m_counts.emplace(4, 44);
		if (over.Serialize(*spBuffer))
		{
			return false;
		}
		over = full;
		over.m_records.emplace(std::uint16_t{7}, MakeHit(7, 70, 700));
		return !over.Serialize(*spBuffer);
	}

	[[nodiscard]]
	bool CheckBadBodies()
	{
		SNotiContainers packet;
		packet.m_prefix = 1;
		packet.m_ids = {1, 2};
		packet.m_hits = {MakeHit(1, 10, 100)};
		packet.m_counts = {{1, 11}};
		packet.m_records.emplace(std::uint16_t{5}, MakeHit(5, 50, 500));
		packet.m_suffix = 2;
		const auto spWire = MakeWire(packet);
		auto spBad = CSerializableBuffer::MakeShared();
		if (spWire == nullptr || spBad == nullptr || !CheckRoundTrip(packet))
		{
			return false;
		}

		// 본문을 어디에서 자르든 거절한다. 원소 중간, 개수 중간, 구조체 원소 중간을 모두 지난다.
		for (int bytes = static_cast<int>(sizeof(kOpcode)); bytes < spWire->GetDataSize(); ++bytes)
		{
			spBad->Clear();
			if (!spBad->Enqueue(spWire->GetContentBufferPtr(), bytes) || !IsRejected(*spBad))
			{
				return false;
			}
		}

		// 개수가 최대보다 크면 원소를 읽기 전에 거절한다. 뒤에 원소가 충분히 있어도 같다.
		spBad->Clear();
		*spBad << kOpcode << std::uint8_t{1} << static_cast<std::uint16_t>(kMaxIds + 1);
		for (std::uint64_t id = 1; id <= kMaxIds + 1; ++id)
		{
			*spBad << id;
		}
		*spBad << std::uint16_t{0} << std::uint16_t{0} << std::uint16_t{0} << std::uint16_t{2};
		if (!spBad->IsValid() || !IsRejected(*spBad))
		{
			return false;
		}

		// umap에 같은 키가 두 번 오면 거절한다.
		spBad->Clear();
		*spBad << kOpcode << std::uint8_t{1} << std::uint16_t{0} << std::uint16_t{0}
			<< std::uint16_t{2} << std::uint32_t{7} << std::uint64_t{1} << std::uint32_t{7} << std::uint64_t{2}
			<< std::uint16_t{0} << std::uint16_t{2};
		if (!spBad->IsValid() || !IsRejected(*spBad))
		{
			return false;
		}

		// 뒤에 남는 바이트가 있으면 디스패처가 거절한다.
		spBad->Clear();
		if (!spBad->Enqueue(spWire->GetContentBufferPtr(), spWire->GetDataSize()))
		{
			return false;
		}
		*spBad << std::uint8_t{1};
		CHandler handler;
		return !Game::DispatchClientPacket(*spBad, handler) && handler.m_calls == 0;
	}
}

int main(void)
{
	return CheckWireFormat() && CheckSizes() && CheckBadBodies() ? 0 : 1;
}
