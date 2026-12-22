#pragma once

#include <cstdint>

namespace Liminal
{
	// 포인터 대신 숫자로 창을 구분. 창이 파괴된 뒤 큐에 남은 이벤트도 안전하게 비교 가능
	// 0은 "창 없음"
	using WindowID = uint32_t;

	enum class EventType : uint8_t
	{
		None,

		WindowClose,    // 닫기 요청. 실제로 닫을지는 사용하는 쪽이 결정
		WindowResize,   // size
		WindowFocus,
		WindowBlur,
	};

	// 주의: 아래 union에 들어가는 구조체에는 멤버 기본값을 주지 말 것
	//       (union의 기본 생성자가 삭제되어 Event를 만들 수 없게 됨)
	struct ResizeData
	{
		int32_t width;
		int32_t height;
	};

	struct Event
	{
		EventType type   = EventType::None;
		WindowID  window = 0;
		double    time   = 0.0;     // 큐에 들어간 시각 (Liminal::GetTime 기준)

		// type에 해당하는 멤버만 유효
		union
		{
			ResizeData size;        // WindowResize
		};
	};
}
