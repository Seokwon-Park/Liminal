#pragma once

#include "TestWindow.h"
#include "X11/X11Common.h"

inline Liminal::Window::Impl* GetImpl(const TestWindow& _test)
{
	return Liminal::X11::FindImpl(_test.window->GetNativeHandle().x11.window);
}

// 서버를 거치지 않고 이벤트를 바로 처리. Win32 테스트의 SendMessage와 같은 역할
inline XEvent MakeEvent(const TestWindow& _test, int _type)
{
	XEvent event{};
	event.xany.type    = _type;
	event.xany.display = Liminal::X11::connection.display;
	event.xany.window  = _test.window->GetNativeHandle().x11.window;
	return event;
}

inline void SendKey(const TestWindow& _test, int _type, uint32_t _keycode, uint32_t _state = 0, Time _time = 0)
{
	XEvent event = MakeEvent(_test, _type);
	event.xkey.root    = Liminal::X11::connection.root;
	event.xkey.keycode = _keycode;
	event.xkey.state   = _state;
	event.xkey.time    = _time;
	Liminal::X11::Dispatch(event);
}

inline void SendButton(const TestWindow& _test, int _type, uint32_t _button)
{
	XEvent event = MakeEvent(_test, _type);
	event.xbutton.button = _button;
	Liminal::X11::Dispatch(event);
}

inline void SendCrossing(const TestWindow& _test, int _type, int _x, int _y)
{
	XEvent event = MakeEvent(_test, _type);
	event.xcrossing.x = _x;
	event.xcrossing.y = _y;
	Liminal::X11::Dispatch(event);
}

inline void SendMotion(const TestWindow& _test, int _x, int _y)
{
	XEvent event = MakeEvent(_test, MotionNotify);
	event.xmotion.x = _x;
	event.xmotion.y = _y;
	Liminal::X11::Dispatch(event);
}

inline void SendFocus(const TestWindow& _test, int _type, int _mode = NotifyNormal)
{
	XEvent event = MakeEvent(_test, _type);
	event.xfocus.mode   = _mode;
	event.xfocus.detail = NotifyNonlinear;
	Liminal::X11::Dispatch(event);
}

// X11은 요청한 결과가 나중에 이벤트로 옴. _done이 true가 될 때까지 최대 2초 기다림
template <typename Function>
bool WaitUntil(TestWindow& _test, std::vector<Liminal::Event>& _outEvents, Function _done)
{
	const double deadline = Liminal::GetTime() + 2.0;
	while (!_done())
	{
		if (Liminal::GetTime() >= deadline)
		{
			return false;
		}
		Liminal::WaitEvents(0.01);
		const std::vector<Liminal::Event> events = _test.Pump();
		_outEvents.insert(_outEvents.end(), events.begin(), events.end());
	}
	return true;
}
