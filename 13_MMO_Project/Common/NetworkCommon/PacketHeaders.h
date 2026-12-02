#pragma once

namespace NetworkCommonLib
{
enum class EPacketMode
{
	Net,
	Lan
};

#pragma pack(push, 1)
struct SPacketHeader
{
	BYTE m_code = 119;
	USHORT m_len;
	BYTE m_randKey;
	BYTE m_checkSum;
};
#pragma pack(pop)
}
