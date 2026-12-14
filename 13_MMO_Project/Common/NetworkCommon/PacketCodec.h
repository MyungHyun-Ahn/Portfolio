#pragma once

// 패킷 인코딩·디코딩. 송신은 EncodePacket, 수신은 IsValidPacketHeader → DecodePacket 순서로 쓴다.
// 헤더 배치는 PacketHeaders.h에 있고, 이 파일은 그 헤더를 채우고 검증하는 규칙만 둔다.
namespace NetworkCommonLib
{
	class CSerializableBuffer;

	// 바이트 단위 인코딩·디코딩과 체크섬. 패킷 키(sm_packetKey)는 프로세스 공용이므로 네트워크를 시작하기 전에 한 번 정한다.
	class CEncryption
	{
	public:
		inline static void Encoding(char *pMsg, int len, int randKey) noexcept
		{
			char plainByte = 0;
			char encodedByte = 0;
			int randKeyPlusOne = randKey + 1;
			int packetKeyPlusOne = sm_packetKey + 1;

			int i = 0;
			for (; i <= len - 4; i += 4)
			{
				plainByte = pMsg[i] ^ (plainByte + randKeyPlusOne + i);
				encodedByte = plainByte ^ (encodedByte + packetKeyPlusOne + i);
				pMsg[i] = encodedByte;

				plainByte = pMsg[i + 1] ^ (plainByte + randKeyPlusOne + i + 1);
				encodedByte = plainByte ^ (encodedByte + packetKeyPlusOne + i + 1);
				pMsg[i + 1] = encodedByte;

				plainByte = pMsg[i + 2] ^ (plainByte + randKeyPlusOne + i + 2);
				encodedByte = plainByte ^ (encodedByte + packetKeyPlusOne + i + 2);
				pMsg[i + 2] = encodedByte;

				plainByte = pMsg[i + 3] ^ (plainByte + randKeyPlusOne + i + 3);
				encodedByte = plainByte ^ (encodedByte + packetKeyPlusOne + i + 3);
				pMsg[i + 3] = encodedByte;
			}

			for (; i < len; i++)
			{
				plainByte = pMsg[i] ^ (plainByte + randKeyPlusOne + i);
				encodedByte = plainByte ^ (encodedByte + packetKeyPlusOne + i);
				pMsg[i] = encodedByte;
			}
		}

		// inline static void Encoding(char *msg, int len, int randKey) noexcept
		// {
		// 	char P = 0;
		// 	char E = 0;
		// 	int randKeyPlusOne = randKey + 1;
		// 	int packetKeyPlusOne = PACKET_KEY + 1;
		// 
		// 	for (int i = 0; i < len; i++)
		// 	{
		// 		int iPlusOne = i + 1;
		// 		P = msg[i] ^ (P + randKeyPlusOne + i);
		// 		E = P ^ (E + packetKeyPlusOne + i);
		// 		msg[i] = E;
		// 	}
		// }

		inline static void Decoding(char *pMsg, int len, int randKey) noexcept
		{
			char prevP = 0;
			char prevE = 0;
			int randKeyPlusOne = randKey + 1;
			int packetKeyPlusOne = sm_packetKey + 1;

			int i = 0;
			for (; i <= len - 4; i += 4)
			{
				char plainByte = pMsg[i] ^ (prevE + packetKeyPlusOne + i);
				char decodedByte = plainByte ^ (prevP + randKeyPlusOne + i);
				prevE = pMsg[i];
				pMsg[i] = decodedByte;
				prevP = plainByte;

				plainByte = pMsg[i + 1] ^ (prevE + packetKeyPlusOne + i + 1);
				decodedByte = plainByte ^ (prevP + randKeyPlusOne + i + 1);
				prevE = pMsg[i + 1];
				pMsg[i + 1] = decodedByte;
				prevP = plainByte;

				plainByte = pMsg[i + 2] ^ (prevE + packetKeyPlusOne + i + 2);
				decodedByte = plainByte ^ (prevP + randKeyPlusOne + i + 2);
				prevE = pMsg[i + 2];
				pMsg[i + 2] = decodedByte;
				prevP = plainByte;

				plainByte = pMsg[i + 3] ^ (prevE + packetKeyPlusOne + i + 3);
				decodedByte = plainByte ^ (prevP + randKeyPlusOne + i + 3);
				prevE = pMsg[i + 3];
				pMsg[i + 3] = decodedByte;
				prevP = plainByte;
			}

			for (; i < len; i++)
			{
				char plainByte = pMsg[i] ^ (prevE + packetKeyPlusOne + i);
				char decodedByte = plainByte ^ (prevP + randKeyPlusOne + i);
				prevE = pMsg[i];
				pMsg[i] = decodedByte;
				prevP = plainByte;
			}
		}

		// 첫 바이트는 체크섬이고, 나머지는 합산할 본문이다.
		[[nodiscard]]
		inline static bool DecodeAndValidateChecksum(char *pMsg, int len, int randKey) noexcept
		{
			if (len <= 0)
				return false;

			char prevP = 0;
			char prevE = 0;
			const int randKeyPlusOne = randKey + 1;
			const int packetKeyPlusOne = sm_packetKey + 1;
			const auto decodeByte = [&](int index) noexcept -> BYTE
			{
				const char encodedByte = pMsg[index];
				const char plainByte = encodedByte ^ (prevE + packetKeyPlusOne + index);
				const char decodedByte = plainByte ^ (prevP + randKeyPlusOne + index);
				prevE = encodedByte;
				prevP = plainByte;
				pMsg[index] = decodedByte;
				return static_cast<BYTE>(decodedByte);
			};

			const BYTE expectedChecksum = decodeByte(0);
			unsigned int sum = 0;
			int i = 1;
			for (; i <= len - 4; i += 4)
			{
				sum += decodeByte(i);
				sum += decodeByte(i + 1);
				sum += decodeByte(i + 2);
				sum += decodeByte(i + 3);
			}
			for (; i < len; ++i)
				sum += decodeByte(i);

			return static_cast<BYTE>(sum) == expectedChecksum;
		}

		// inline static void Decoding(char *msg, int len, int randKey) noexcept
		// {
		// 	char prevP = 0;
		// 	char prevE = 0;
		// 	int randKeyPlusOne = randKey + 1;
		// 	int packetKeyPlusOne = PACKET_KEY + 1;
		// 
		// 	for (int i = 0; i < len; i++)
		// 	{
		// 		int iPlusOne = i + 1;
		// 		char P = msg[i] ^ (prevE + packetKeyPlusOne + i);
		// 		char D = P ^ (prevP + randKeyPlusOne + i);
		// 		prevE = msg[i];
		// 		msg[i] = D;
		// 		prevP = P;
		// 	}
		// }

		// inline static BYTE CalCheckSum(char *msg, int len) noexcept
		// {
		// 	int sum = 0;
		// 	for (int i = 0; i < len; i++)
		// 	{
		// 		sum += msg[i];
		// 	}
		// 
		// 	return (BYTE)(sum % 256);
		// }

		inline static BYTE CalCheckSum(char *pMsg, int len) noexcept
		{
			int sum = 0;
			int i = 0;

			// 루프 전개를 사용하여 4바이트씩 처리
			for (; i <= len - 4; i += 4)
			{
				sum += pMsg[i];
				sum += pMsg[i + 1];
				sum += pMsg[i + 2];
				sum += pMsg[i + 3];
			}

			// 남은 바이트 처리
			for (; i < len; i++)
			{
				sum += pMsg[i];
			}

			return (BYTE)(sum % 256);
		}

	public:
		inline static BYTE sm_packetKey;
	};

	// 헤더를 채우고 Net 모드면 체크섬을 넣고 인코딩한다. 여러 세션에 보낼 메시지도 한 번만 처리한다.
	void EncodePacket(CSerializableBuffer &message, BYTE packetCode, EPacketMode mode = EPacketMode::Net) noexcept;

	// 패킷 코드가 맞고 본문 길이가 최대 패킷 크기 안인지 검사한다.
	[[nodiscard]]
	bool IsValidPacketHeader(const SPacketHeader &header, BYTE packetCode) noexcept;

	// 헤더를 포함한 패킷 전체를 받아 Net 모드면 디코딩하고 체크섬을 검증한다. Lan 모드면 그대로 둔다.
	[[nodiscard]]
	bool DecodePacket(char *pPacket, int packetBytes, EPacketMode mode) noexcept;
}
