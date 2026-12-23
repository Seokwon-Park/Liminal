#include "Internal.h"

#include <array>
#include <cstddef>
#include <deque>
#include <utility>

namespace Liminal::Internal
{
	namespace
	{
		// 고정 크기 링 버퍼. 이벤트마다 힙 할당이 일어나지 않음
		constexpr size_t Capacity = 1024;

		std::array<Event, Capacity> events;
		size_t head  = 0;   // 다음에 꺼낼 칸
		size_t count = 0;   // 들어 있는 개수

		// 경로는 길이가 정해져 있지 않아 이벤트 안에 넣을 수 없음. 큐에 있는 FileDrop과 같은 순서로 보관
		std::deque<std::vector<std::string>> pendingDrops;
		std::vector<std::string>             currentDrop;   // 마지막으로 꺼낸 FileDrop의 경로

		EventWatcher watcher = nullptr;
		void*        watcherUserData = nullptr;

		// _index번째로 오래된 이벤트
		Event& At(size_t _index)
		{
			return events[(head + _index) % Capacity];
		}

		// 버려도 되는 이벤트인지 확인
		// 창을 끄는 동안에는 PollEvents가 돌아오지 않아 이동과 크기 이벤트가 계속 쌓임
		// 이런 값은 마지막 것만 맞으면 되므로 뒤에 같은 종류가 있으면 버릴 수 있음
		bool IsDroppable(size_t _index)
		{
			const Event& event = At(_index);
			switch (event.type)
			{
			case EventType::MouseMove:
				return true;    // 현재 위치는 GetCursorPosition으로도 알 수 있음

			case EventType::WindowMove:
			case EventType::WindowResize:
			case EventType::FramebufferResize:
				for (size_t i = _index + 1; i < count; ++i)
				{
					if (At(i).type == event.type && At(i).window == event.window)
					{
						return true;
					}
				}
				return false;

			default:
				return false;
			}
		}

		// 가득 찼을 때 하나를 버림
		// KeyUp이나 WindowClose를 버리면 안 되므로 버려도 되는 것 중 가장 오래된 것을 고름
		void DropOne()
		{
			for (size_t i = 0; i < count; ++i)
			{
				if (!IsDroppable(i))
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

			// 버려도 되는 것이 없으면 가장 오래된 것을 버림
			if (At(0).type == EventType::FileDrop)
			{
				pendingDrops.pop_front();
			}
			head = (head + 1) % Capacity;
			--count;
		}
	}

	void PushEvent(Event _event)
	{
		_event.time = GetTime();

		if (watcher != nullptr)
		{
			watcher(_event, watcherUserData);
		}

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

	void PushResize(const Window* _window, Extent _size)
	{
		Event event{};
		event.type   = EventType::WindowResize;
		event.window = _window->GetID();
		event.size   = { _size.width, _size.height };
		PushEvent(event);
	}

	void PushFramebufferResize(const Window* _window, Extent _size)
	{
		Event event{};
		event.type   = EventType::FramebufferResize;
		event.window = _window->GetID();
		event.size   = { _size.width, _size.height };
		PushEvent(event);
	}

	void PushMove(const Window* _window, int32_t _x, int32_t _y)
	{
		Event event{};
		event.type     = EventType::WindowMove;
		event.window   = _window->GetID();
		event.position = { _x, _y };
		PushEvent(event);
	}

	void PushContentScale(const Window* _window, float _contentScale)
	{
		Event event{};
		event.type         = EventType::ContentScaleChange;
		event.window       = _window->GetID();
		event.contentScale = _contentScale;
		PushEvent(event);
	}

	void PushMonitorsChanged()
	{
		Event event{};
		event.type = EventType::MonitorsChanged;
		PushEvent(event);
	}

	void PushFileDrop(const Window* _window, std::vector<std::string> _paths, float _x, float _y)
	{
		if (_paths.empty())
		{
			return;
		}

		Event event{};
		event.type   = EventType::FileDrop;
		event.window = _window->GetID();
		event.drop   = { static_cast<uint32_t>(_paths.size()), _x, _y };
		pendingDrops.push_back(std::move(_paths));
		PushEvent(event);
	}

	const char* GetDroppedFile(size_t _index)
	{
		return _index < currentDrop.size() ? currentDrop[_index].c_str() : nullptr;
	}

	bool PopEvent(Event& _outEvent)
	{
		if (count == 0)
		{
			return false;
		}

		_outEvent = At(0);
		if (_outEvent.type == EventType::FileDrop)
		{
			currentDrop = std::move(pendingDrops.front());
			pendingDrops.pop_front();
		}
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
		pendingDrops.clear();
		currentDrop.clear();
	}

	void SetWatcher(EventWatcher _watcher, void* _userData)
	{
		watcher         = _watcher;
		watcherUserData = _userData;
	}
}
