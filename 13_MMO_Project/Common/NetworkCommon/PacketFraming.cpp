#include "NetworkCommonLibPch.h"
#include "PacketFraming.h"

namespace NetworkCommonLib
{
	void PreparePacket(CSerializableBuffer &message, BYTE packetCode, EPacketMode mode) noexcept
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
			pHeader->m_checkSum = MHLib::security::CEncryption::CalCheckSum(message.GetContentBufferPtr(), message.GetDataSize());
			MHLib::security::CEncryption::Encoding(message.GetBufferPtr() + 4, message.GetDataSize() + 1, pHeader->m_randKey);
		}
		message.m_isEnqueueHeader = TRUE;
	}
}
