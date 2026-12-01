#include "ContentsRuntimeLibPch.h"
#include "IContents.h"
#include "ContentsHandle.h"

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
	ContentsHandle IContents::GetContentsHandle() const noexcept
	{
		ContentsHandle handle;
		handle.m_wpMailbox = m_spMailbox;
		return handle;
	}

	void IContents::OnUpdate()
	{
	}
}