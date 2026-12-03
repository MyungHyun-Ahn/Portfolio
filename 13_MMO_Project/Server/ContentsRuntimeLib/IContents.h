#pragma once

namespace ContentsRuntimeLib
{
	using ContentsInstanceId = std::uint64_t;

	class CContentsRuntime;
	class CContentsHandle;
	struct SCompletionMailbox;

	class IContents
	{
	public:
		virtual ~IContents() = default;
		IContents(const IContents &) = delete;
		IContents &operator=(const IContents &) = delete;

		// 등록에 사용하는 인스턴스 식별자를 반환한다.
		[[nodiscard]]
		ContentsInstanceId GetInstanceId() const noexcept;
		// 등록 시 연결된 메일박스의 핸들을 반환한다. 미등록 상태에서는 빈 핸들이다.
		// 같은 인스턴스의 RegisterContents()와 동시에 호출하지 않는다.
		[[nodiscard]]
		CContentsHandle GetContentsHandle() const noexcept;

	protected:
		// 인스턴스 식별자를 지정한다.
		explicit IContents(ContentsInstanceId instanceId) noexcept;

		// 프레임을 등록한 인스턴스에서만 호출한다.
		// frameInterval은 이번 호출이 진행시키는 시간이다. 실제 경과 시간이 아니라 설정된 프레임 간격이며,
		// 밀린 프레임은 런타임이 한 간격씩 따라잡으므로 합계는 실제 시간과 같다.
		virtual void OnUpdate(std::chrono::milliseconds frameInterval);

	private:
		friend class CContentsRuntime;

	private:
		const ContentsInstanceId m_instanceId;
		std::shared_ptr<SCompletionMailbox> m_spMailbox;
	};
}