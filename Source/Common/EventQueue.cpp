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

		// _index번째로 오래된 이벤트
		Event& At(size_t _index)
		{
			return events[(head + _index) % Capacity];
		}

		// 가득 찼을 때 하나를 버림
		// KeyUp이나 MouseButtonUp을 버리면 눌린 채로 남으므로 가장 오래된 MouseMove를 먼저 버림
		void DropOne()
		{
			for (size_t i = 0; i < count; ++i)
			{
				if (At(i).type != EventType::MouseMove)
				{
					continue;
				}

				// 뒤의 이벤트를 한 칸씩 당김
				for (size_t j = i; j + 1 < count; ++j)
				{
					At(j) = At(j + 1);
				}
				--count;
				return;
			}

			// MouseMove가 없으면 가장 오래된 것을 버림
			head = (head + 1) % Capacity;
			--count;
		}
	}

	void PushEvent(Event _event)
	{
		_event.time = GetTime();

		if (count == Capacity)
		{
			DropOne();
		}

		At(count) = _event;
		++count;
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

		_outEvent = At(0);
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
