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

// Common이 구현하고 OS 폴더가 호출
// OS 코드는 큐를 직접 건드리지 않고 Push 함수만 사용
namespace Liminal::Internal
{
	void PushSimple(const Window* _window, EventType _type);
	void PushResize(const Window* _window, int32_t _width, int32_t _height);

	bool PopEvent(Event& _outEvent);
	bool HasEvents();
	void ClearEvents();
}
