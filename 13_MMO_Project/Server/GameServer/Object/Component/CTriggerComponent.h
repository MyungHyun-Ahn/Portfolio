#pragma once

namespace GameServer::Object::Component
{
	// 트리거를 가진 객체(지속 범위, 투사체)가 구현한다. 트리거가 겹침의 시작과 끝을 이 인터페이스로 알린다.
	// 인자는 겹친 대상의 ID다. 앞선 알림에서 대상이 죽어 맵에서 빠졌을 수 있으므로 받는 쪽이 CMap::FindObject로 찾는다.
	// 알림 안에서 대상에게 피해를 주거나 대상을 맵에서 빼도 된다. 트리거를 가진 객체 자신은 없애면 안 된다.
	// 없앨 객체는 표시만 해 두고, 갱신이 끝난 뒤 소유자가 뺀다.
	class ITriggerHandler
	{
	public:
		virtual ~ITriggerHandler() = default;

		// 대상이 범위에 들어왔다.
		virtual void OnTriggerEnter(NetEntityId targetId) = 0;
		// 대상이 범위를 벗어났다. 대상이 죽거나 맵을 떠난 경우도 여기로 온다. 그때는 이미 맵에 없다.
		virtual void OnTriggerExit(NetEntityId targetId) = 0;
	};

	// 막지 않고 겹침만 알리는 컴포넌트다. 감지하는 객체(지속 범위, 투사체)에만 붙인다.
	// 감지되는 쪽에는 붙이지 않는다. 위치와 몸 반지름만 있으면 맵의 겹침 질의(CMap::ForEachObjectInArea)가 찾는다.
	// 갱신마다 겹침을 처음부터 다시 계산하고, 직전 목록과 비교해 끝 → 시작 순으로 알린다.
	// - 반응하는 객체는 만들 때 정한 종류(targetType) 중 감지될 수 있는 객체(CObject::CanBeDetected)다.
	// - 모양을 감싼 사각형을 대상 종류의 가장 큰 몸 반지름만큼 넓혀, 그 사각형이 닿는 섹터의 모든 객체를 돌며 종류로 거른다.
	//   부하를 잰 뒤 섹터에 종류별 목록을 둘지 정한다.
	// - 트리거는 가진 객체가 자기 갱신에서 Update를 부른다. 트리거만 따로 모아 갱신하지 않는다.
	// 맵 워커에서만 쓴다.
	class CTriggerComponent
	{
	public:
		// handler는 이 컴포넌트를 가진 객체다. 컴포넌트는 그 객체의 멤버라서 객체보다 오래 살지 않는다.
		// targetType은 겹침을 알릴 객체 종류다. 처음 갱신하기 전에 SetArea로 모양을 정한다.
		CTriggerComponent(ITriggerHandler &handler, GameData::EObjectType targetType) noexcept;

		// 가진 객체의 참조를 들고 있으므로 복사하거나 옮기면 다른 객체의 알림을 받게 된다.
		CTriggerComponent(const CTriggerComponent &) = delete;
		CTriggerComponent &operator=(const CTriggerComponent &) = delete;
		CTriggerComponent(CTriggerComponent &&) = delete;
		CTriggerComponent &operator=(CTriggerComponent &&) = delete;

		// 겹침을 판정할 모양을 바꾼다. 지속 범위는 만들 때 한 번, 투사체는 갱신마다 그 프레임에 전진한 구간으로 바꾼다.
		void SetArea(const GameCoreLib::Geometry::SShape &area) noexcept;
		// 모양에 몸이 걸치는 대상으로 겹침 목록을 새로 만들고 달라진 것을 알린다.
		// 끝(빠진 대상)을 먼저, 시작(새 대상)을 나중에 알린다. 순서는 섹터 순회 순서이고 거리순이 아니다.
		// 서버 좌표끼리의 판정이라 허용 오차는 쓰지 않는다.
		void Update(const Map::CMap &map);
		// 지금 겹쳐 있는 대상이다. 섹터 순회 순서다. 머무는 대상에게 하는 일(지속 범위의 틱 피해)이 읽는다.
		[[nodiscard]]
		const NetEntityIdVec &GetOverlaps() const noexcept;

	private:
		ITriggerHandler 				&m_handler;
		const GameData::EObjectType		m_targetType;
		GameCoreLib::Geometry::SShape	m_area;
		NetEntityIdVec 					m_overlaps;
	};
}
