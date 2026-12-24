#pragma once

#include "Liminal/Liminal.h"

#include <string>
#include <vector>

// OS 폴더가 구현하고 Common이 호출
namespace Liminal::Platform
{
	enum class WindowState
	{
		Normal,
		Minimized,
		Maximized,
	};

	enum class WindowCommand
	{
		Show,
		Hide,
		Focus,
		Minimize,
		Maximize,
		Restore,
	};

	bool Init();
	void Shutdown();
	void PumpEvents(double _timeoutSeconds);    // 0: 기다리지 않음, 음수: 무한 대기

	uint64_t GetTimerValue();
	uint64_t GetTimerFrequency();

	Window::Impl* CreateWindowImpl(Window* _owner, const WindowDesc& _desc);
	void          DestroyWindowImpl(Window::Impl* _impl);
	NativeHandle  GetNativeHandle(const Window::Impl* _impl);
	Extent        GetWindowSize(const Window::Impl* _impl);         // 논리
	Extent        GetFramebufferSize(const Window::Impl* _impl);    // 픽셀
	float         GetContentScale(const Window::Impl* _impl);
	void          SetWindowSize(Window::Impl* _impl, Extent _size);         // 논리
	void          SetFramebufferSize(Window::Impl* _impl, Extent _size);    // 픽셀. 크기 제한에 맞춤
	void          GetWindowPosition(const Window::Impl* _impl, int32_t& _outX, int32_t& _outY);
	void          SetWindowPosition(Window::Impl* _impl, int32_t _x, int32_t _y);
	void          GetContentPosition(const Window::Impl* _impl, int32_t& _outX, int32_t& _outY);
	void          SetContentPosition(Window::Impl* _impl, int32_t _x, int32_t _y);
	void          SetContentRect(Window::Impl* _impl, int32_t _x, int32_t _y, Extent _size);   // 크기는 픽셀. 크기 제한에 맞춤
	WindowState   GetWindowState(const Window::Impl* _impl);
	bool          IsWindowFocused(const Window::Impl* _impl);
	void          ApplyWindowCommand(Window::Impl* _impl, WindowCommand _command);
	void          SetSizeLimits(Window::Impl* _impl, Extent _min, Extent _max);     // 논리. 저장만 하고 지금 크기는 그대로 둠
	void          SetWindowFullscreen(Window::Impl* _impl, bool _fullscreen);
	bool          IsWindowFullscreen(const Window::Impl* _impl);
	void          SetWindowIcon(Window::Impl* _impl, const IconImage* _images, size_t _count);
	void          SetWindowTitle(Window::Impl* _impl, const char* _title);
	bool          HasCustomTitleBar(const Window::Impl* _impl);
	void          SetWindowOpacity(Window::Impl* _impl, float _opacity);
	void          BringWindowToFront(Window::Impl* _impl);
	void          SetMousePassthrough(Window::Impl* _impl, bool _passthrough);
	void          SetWindowCloaked(const Window::Impl* _impl, bool _cloaked);       // 다른 스레드에서도 불림
	void          SetCursorShape(Window::Impl* _impl, CursorShape _shape);
	void          UpdateCursorMode(Window::Impl* _impl);    // Window::GetCursorMode가 바뀐 뒤에 호출
	void          SetTextInputActive(Window::Impl* _impl, bool _active);
	void          CommitComposition(Window::Impl* _impl);     // 확정된 글자를 돌아오기 전에 PushText로 보냄
	void          SetTextInputRect(Window::Impl* _impl, int32_t _x, int32_t _y, int32_t _width, int32_t _height);

	bool        SetClipboardText(const char* _text);
	std::string GetClipboardText();
	size_t      GetMonitors(MonitorInfo* _outMonitors, size_t _capacity);
	void        GetGlobalCursorPosition(int32_t& _outX, int32_t& _outY);
	bool        DesktopUsesPixels();

	GamepadState ReadGamepad(uint32_t _index);      // 가운데 범위를 자르기 전의 값. 연결되지 않았으면 기본값
}

namespace Liminal
{
	// Window의 private 입력 상태에 접근하는 유일한 통로 (Window.h의 friend 선언과 짝)
	struct WindowAccess
	{
		static auto& Keys(Window& _window)    { return _window.keys; }
		static auto& Buttons(Window& _window) { return _window.buttons; }
		static bool& Composing(Window& _window) { return _window.composing; }

		static bool& CursorKnown(Window& _window) { return _window.cursorKnown; }

		static WindowHitTest HitTest(const Window& _window)         { return _window.hitTest; }
		static void*         HitTestUserData(const Window& _window) { return _window.hitTestUserData; }

		static void SetCursor(Window& _window, float _x, float _y)
		{
			_window.cursorX = _x;
			_window.cursorY = _y;
			_window.cursorKnown = true;
		}
	};
}

// Common이 구현하고 OS 폴더가 호출
// OS 코드는 큐를 직접 건드리지 않고 Push 함수만 사용
namespace Liminal::Internal
{
	void PushSimple(const Window* _window, EventType _type);
	void PushResize(const Window* _window, Extent _size);               // 논리
	void PushFramebufferResize(const Window* _window, Extent _size);    // 픽셀
	void PushMove(const Window* _window, int32_t _x, int32_t _y);
	void PushContentScale(const Window* _window, float _contentScale);
	void PushMonitorsChanged();

	// 입력 상태를 갱신하고 이벤트를 넣음
	// _data.repeat는 OS가 알려준 값. 상태를 추적하는 키는 무시하고 직접 판단
	void PushKey(Window* _window, KeyData _data, bool _down);
	void PushMouseButton(Window* _window, MouseButton _button, Modifiers _mods, bool _down, bool _canceled = false);
	void PushMouseMove(Window* _window, float _x, float _y);
	void PushMouseDelta(const Window* _window, float _dx, float _dy);   // 커서를 고정한 동안의 이동량
	void ForgetCursor(Window* _window);     // 다음 MouseMove는 같은 자리여도 보내고 이동량은 0
	void PushWheel(const Window* _window, float _dx, float _dy, bool _precise);

	// OS 계층은 코드포인트(UTF-32)로 넘기고, UTF-8 변환과 제어 문자 제거는 Common이 담당
	void PushText(const Window* _window, char32_t _codepoint);
	void PushComposition(Window* _window, const char32_t* _text, size_t _length, int32_t _cursor);

	void PushFileDrop(const Window* _window, std::vector<std::string> _paths, float _x, float _y);

	void SetGamepad(uint32_t _index, GamepadState _state);      // 바뀐 연결 상태를 이벤트로 알림
	void UpdateGamepads();
	void ResetGamepads();

	// 직접 그리는 제목줄에서 논리 좌표가 어느 영역인지 사용하는 쪽에 물어봄
	WindowArea HitTest(const Window& _window, float _x, float _y);

	// 0인 값은 제한하지 않음
	Extent ClampSize(Extent _size, Extent _min, Extent _max);

	// 원하는 크기 이상인 것 중 가장 작은 그림. 없으면 가장 큰 그림
	const IconImage& ChooseIcon(const IconImage* _images, size_t _count, int32_t _size);

	// 반환값은 쓴 바이트 수. 글자가 될 수 없는 값이면 0
	size_t EncodeUtf8(char32_t _codepoint, char (&_out)[4]);

	// 눌려 있는 것을 모두 뗌. OS가 Up을 보내 주지 않는 상황에서 사용
	void ReleaseAllKeys(Window* _window);
	void ReleaseAllMouseButtons(Window* _window);       // canceled로 표시됨
	bool AnyMouseButtonDown(const Window* _window);

	void PushEvent(Event _event);
	bool PopEvent(Event& _outEvent);
	const char* GetDroppedFile(size_t _index);
	bool HasEvents();
	void ClearEvents();
	void SetWatcher(EventWatcher _watcher, void* _userData);
}
