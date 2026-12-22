#include "Internal.h"

namespace Liminal::Internal
{
	void PushKey(Window* _window, Key _key, uint32_t _scancode, Modifiers _mods, bool _down, bool _repeat)
	{
		auto& keys = WindowAccess::Keys(*_window);
		const size_t index = static_cast<size_t>(_key);

		// Unknown은 상태를 추적하지 않지만 이벤트는 보냄. 스캔코드를 보고 표에 추가할 수 있게
		if (_key != Key::Unknown && index < keys.size())
		{
			// 이미 떼어진 키의 KeyUp은 버림. OS와 보정 코드가 같은 KeyUp을 두 번 보낼 수 있음
			if (!_down && !keys[index])
			{
				return;
			}

			// 키를 누른 채 창으로 돌아오면 OS는 첫 KeyDown도 반복이라고 알려줌
			// 이쪽에서는 이미 뗀 것으로 처리했으므로 직접 판단
			_repeat = _down && keys[index];
			keys[index] = _down;
		}

		Event event{};
		event.type   = _down ? EventType::KeyDown : EventType::KeyUp;
		event.window = _window->GetID();
		event.key    = { _key, _scancode, _mods, _repeat };
		PushEvent(event);
	}

	void PushMouseButton(Window* _window, MouseButton _button, Modifiers _mods, bool _down)
	{
		auto& buttons = WindowAccess::Buttons(*_window);
		const size_t index = static_cast<size_t>(_button);

		if (index >= buttons.size() || (!_down && !buttons[index]))
		{
			return;
		}
		buttons[index] = _down;

		Event event{};
		event.type   = _down ? EventType::MouseButtonDown : EventType::MouseButtonUp;
		event.window = _window->GetID();
		event.button = { _button, _mods };
		PushEvent(event);
	}

	void PushMouseMove(Window* _window, float _x, float _y)
	{
		WindowAccess::SetCursor(*_window, _x, _y);

		Event event{};
		event.type   = EventType::MouseMove;
		event.window = _window->GetID();
		event.motion = { _x, _y };
		PushEvent(event);
	}

	void PushWheel(const Window* _window, float _dx, float _dy, bool _precise)
	{
		Event event{};
		event.type   = EventType::MouseWheel;
		event.window = _window->GetID();
		event.wheel  = { _dx, _dy, _precise };
		PushEvent(event);
	}

	void ReleaseAllKeys(Window* _window)
	{
		for (size_t i = 0; i < static_cast<size_t>(Key::Count); ++i)
		{
			// 눌려 있지 않은 키는 PushKey가 걸러 냄. Unknown(0)은 추적하지 않으므로 제외
			const Key key = static_cast<Key>(i);
			if (key != Key::Unknown)
			{
				PushKey(_window, key, 0, Mod::None, false, false);
			}
		}
	}

	void ReleaseAllMouseButtons(Window* _window)
	{
		for (size_t i = 0; i < static_cast<size_t>(MouseButton::Count); ++i)
		{
			PushMouseButton(_window, static_cast<MouseButton>(i), Mod::None, false);
		}
	}

	bool AnyMouseButtonDown(const Window* _window)
	{
		for (size_t i = 0; i < static_cast<size_t>(MouseButton::Count); ++i)
		{
			if (_window->IsMouseButtonDown(static_cast<MouseButton>(i)))
			{
				return true;
			}
		}
		return false;
	}
}
