#include "Internal.h"

#include <array>
#include <cstddef>

namespace Liminal::Internal
{
	namespace
	{
		// 고정 크기 링 버퍼. 이벤트마다 힙 할당이 일어나지 않음
		constexpr size_t Capacity = 1024;

		std::array<Event, Capacity> events;
		size_t head  = 0;   // 다음에 꺼낼 칸
		size_t count = 0;   // 들어 있는 개수

		void PushEvent(Event _event)
		{
			_event.time = GetTime();

			if (count == Capacity)
			{
				// 가득 차면 가장 오래된 이벤트를 버림
				// TODO(M2): KeyUp이 버려지면 키가 눌린 채로 남으므로 MouseMove부터 버리기
				head = (head + 1) % Capacity;
				--count;
			}

			events[(head + count) % Capacity] = _event;
			++count;
		}
	}

	void PushSimple(const Window* _window, EventType _type)
	{
		Event event{};
		event.type   = _type;
		event.window = _window->GetID();
		PushEvent(event);
	}

	void PushResize(const Window* _window, int32_t _width, int32_t _height)
	{
		Event event{};
		event.type   = EventType::WindowResize;
		event.window = _window->GetID();
		event.size   = { _width, _height };
		PushEvent(event);
	}

	bool PopEvent(Event& _outEvent)
	{
		if (count == 0)
		{
			return false;
		}

		_outEvent = events[head];
		head = (head + 1) % Capacity;
		--count;
		return true;
	}

	bool HasEvents()
	{
		return count > 0;
	}

	void ClearEvents()
	{
		head  = 0;
		count = 0;
	}
}
