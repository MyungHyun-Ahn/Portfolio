#include "NetworkCommonLibPch.h"
#include "PacketCodec.h"

namespace NetworkCommonLib
{
	void EncodePacket(CSerializableBuffer &message, BYTE packetCode, EPacketMode mode) noexcept
	{
		if (message.GetIsEnqueueHeader())
			return;

		auto *pHeader = reinterpret_cast<SPacketHeader *>(message.GetBufferPtr());
		pHeader->m_code = packetCode;
		pHeader->m_len = static_cast<USHORT>(message.GetDataSize());
		pHeader->m_randKey = 0;
		pHeader->m_checkSum = 0;
		// CheckSum부터 인코딩. 여러 세션에 넣기 전에 한 번만 수행한다.
		if (mode == EPacketMode::Net)
		{
			pHeader->m_checkSum = CEncryption::CalCheckSum(message.GetContentBufferPtr(), message.GetDataSize());
			CEncryption::Encoding(message.GetBufferPtr() + 4, message.GetDataSize() + 1, pHeader->m_randKey);
		}
		message.m_isEnqueueHeader = TRUE;
	}

	bool IsValidPacketHeader(const SPacketHeader &header, BYTE packetCode) noexcept
	{
		constexpr int kHeaderBytes = sizeof(SPacketHeader);
		constexpr int kMaxPacketBytes = static_cast<int>(CSerializableBuffer::EBufferDefine::PacketMaxSize);
		return header.m_code == packetCode && header.m_len <= kMaxPacketBytes - kHeaderBytes;
	}

	bool DecodePacket(char *pPacket, int packetBytes, EPacketMode mode) noexcept
	{
		if (mode != EPacketMode::Net)
		{
			return true;
		}

		// 체크섬 필드부터 끝까지가 인코딩 범위다. randKey는 인코딩하지 않는다.
		constexpr int kChecksumOffset = offsetof(SPacketHeader, m_checkSum);
		const BYTE randKey = static_cast<BYTE>(pPacket[offsetof(SPacketHeader, m_randKey)]);
		return CEncryption::DecodeAndValidateChecksum(pPacket + kChecksumOffset, packetBytes - kChecksumOffset, randKey);
	}
}
