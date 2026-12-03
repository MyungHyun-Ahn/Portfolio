#include "ContentsRuntimeLibPch.h"
#include "IContents.h"
#include "CContentsHandle.h"

namespace ContentsRuntimeLib
{
	IContents::IContents(ContentsInstanceId instanceId) noexcept
		: m_instanceId(instanceId)
	{
	}

	ContentsInstanceId IContents::GetInstanceId() const noexcept
	{
		return m_instanceId;
	}
	CContentsHandle IContents::GetContentsHandle() const noexcept
	{
		CContentsHandle handle;
		handle.m_wpMailbox = m_spMailbox;
		return handle;
	}

	void IContents::OnUpdate(std::chrono::milliseconds)
	{
	}
}