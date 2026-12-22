#pragma once

#include "Liminal/Liminal.h"

// OS 폴더가 구현하고 Common이 호출
namespace Liminal::Platform
{
	bool Init();
	void Shutdown();
	void PumpEvents(double _timeoutSeconds);    // 0: 기다리지 않음, 음수: 무한 대기

	uint64_t GetTimerValue();
	uint64_t GetTimerFrequency();

	Window::Impl* CreateWindowImpl(Window* _owner, const WindowDesc& _desc);
	void          DestroyWindowImpl(Window::Impl* _impl);
	NativeHandle  GetNativeHandle(const Window::Impl* _impl);
	Extent        GetWindowSize(const Window::Impl* _impl);
	void          SetWindowTitle(Window::Impl* _impl, const char* _title);
}

namespace Liminal
{
	// Window의 private 입력 상태에 접근하는 유일한 통로 (Window.h의 friend 선언과 짝)
	struct WindowAccess
	{
		static auto& Keys(Window& _window)    { return _window.keys; }
		static auto& Buttons(Window& _window) { return _window.buttons; }

		static void SetCursor(Window& _window, float _x, float _y)
		{
			_window.cursorX = _x;
			_window.cursorY = _y;
		}
	};
}

// Common이 구현하고 OS 폴더가 호출
// OS 코드는 큐를 직접 건드리지 않고 Push 함수만 사용
namespace Liminal::Internal
{
	void PushSimple(const Window* _window, EventType _type);
	void PushResize(const Window* _window, int32_t _width, int32_t _height);

	// 입력 상태를 갱신하고 이벤트를 넣음
	// _repeat는 OS가 알려준 값. 상태를 추적하는 키는 무시하고 직접 판단
	void PushKey(Window* _window, Key _key, uint32_t _scancode, Modifiers _mods, bool _down, bool _repeat);
	void PushMouseButton(Window* _window, MouseButton _button, Modifiers _mods, bool _down);
	void PushMouseMove(Window* _window, float _x, float _y);
	void PushWheel(const Window* _window, float _dx, float _dy, bool _precise);

	// 눌려 있는 것을 모두 뗌. OS가 Up을 보내 주지 않는 상황에서 사용
	void ReleaseAllKeys(Window* _window);
	void ReleaseAllMouseButtons(Window* _window);
	bool AnyMouseButtonDown(const Window* _window);

	void PushEvent(Event _event);
	bool PopEvent(Event& _outEvent);
	bool HasEvents();
	void ClearEvents();
}
