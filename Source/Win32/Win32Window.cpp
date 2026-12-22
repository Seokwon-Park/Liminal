#include "Win32/Win32Common.h"

#include <windowsx.h>   // GET_X_LPARAM, GET_Y_LPARAM

namespace Liminal::Win32
{
	namespace
	{
		Window::Impl* focusedImpl = nullptr;

		void OnKey(Window::Impl* _impl, WPARAM _wParam, LPARAM _lParam)
		{
			const WORD flags  = HIWORD(_lParam);
			const bool down   = (flags & KF_UP) == 0;
			const bool repeat = down && (flags & KF_REPEAT) != 0;

			// 한글 입력 상태에서 IME가 쓰는 키는 가상 키 코드가 VK_PROCESSKEY로 가려져 옴
			// 스캔코드는 그대로이므로 KeyDown을 보낼 수 있음. 한글 상태에서도 WASD가 동작해야 함
			const bool usedByIme  = _wParam == VK_PROCESSKEY;
			const UINT virtualKey = usedByIme ? ImmGetVirtualKey(_impl->hwnd) : static_cast<UINT>(_wParam);

			// 가상 키 코드(wParam)는 키보드 배열을 따르므로 물리 위치인 스캔코드를 사용
			uint32_t scancode = flags & (KF_EXTENDED | 0xFF);
			if ((scancode & 0xFF) == 0)
			{
				// 매크로 프로그램 등이 스캔코드 없이 보낸 입력
				scancode = VirtualKeyToScancode(virtualKey) | (flags & KF_EXTENDED);
			}

			const KeyData data = { ScancodeToKey(scancode), scancode, GetModifiers(), repeat, usedByIme };

			// PrintScreen은 KeyUp만 오므로 KeyDown을 만들어 줌
			if (virtualKey == VK_SNAPSHOT && !down)
			{
				Internal::PushKey(_impl->owner, data, true);
			}

			Internal::PushKey(_impl->owner, data, down);
		}

		void OnMouseButton(Window::Impl* _impl, MouseButton _button, bool _down)
		{
			// 첫 버튼을 누를 때 마우스를 잡아 둠. 창 밖으로 끌어도 이벤트가 계속 옴
			if (_down && !Internal::AnyMouseButtonDown(_impl->owner))
			{
				SetCapture(_impl->hwnd);
			}

			Internal::PushMouseButton(_impl->owner, _button, GetModifiers(), _down);

			if (!_down && !Internal::AnyMouseButtonDown(_impl->owner) && GetCapture() == _impl->hwnd)
			{
				ReleaseCapture();
			}
		}

		void OnMouseMove(Window::Impl* _impl, LPARAM _lParam)
		{
			if (!_impl->cursorTracked)
			{
				// 이 요청을 해 두어야 커서가 나갈 때 WM_MOUSELEAVE가 한 번 옴
				TRACKMOUSEEVENT track{};
				track.cbSize    = sizeof(track);
				track.dwFlags   = TME_LEAVE;
				track.hwndTrack = _impl->hwnd;
				TrackMouseEvent(&track);

				_impl->cursorTracked = true;
				Internal::PushSimple(_impl->owner, EventType::MouseEnter);
			}

			// 창 밖으로 끄는 동안 좌표가 음수일 수 있으므로 LOWORD를 쓰면 안 됨
			Internal::PushMouseMove(_impl->owner,
				static_cast<float>(GET_X_LPARAM(_lParam)),
				static_cast<float>(GET_Y_LPARAM(_lParam)));
		}

		float GetWheelSteps(WPARAM _wParam)
		{
			return static_cast<float>(GET_WHEEL_DELTA_WPARAM(_wParam)) / static_cast<float>(WHEEL_DELTA);
		}

		MouseButton GetXButton(WPARAM _wParam)
		{
			return GET_XBUTTON_WPARAM(_wParam) == XBUTTON1 ? MouseButton::X1 : MouseButton::X2;
		}
	}

	Window::Impl* GetFocusedImpl()
	{
		return focusedImpl;
	}

	LRESULT CALLBACK WindowProc(HWND _hwnd, UINT _message, WPARAM _wParam, LPARAM _lParam)
	{
		// CreateWindowExW의 마지막 인자(impl)가 여기로 들어옴. 이후 메시지에서 꺼낼 수 있게 HWND에 저장
		if (_message == WM_NCCREATE)
		{
			const auto* createStruct = reinterpret_cast<const CREATESTRUCTW*>(_lParam);
			auto* newImpl = static_cast<Window::Impl*>(createStruct->lpCreateParams);
			newImpl->hwnd = _hwnd;
			SetWindowLongPtrW(_hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(newImpl));
			return DefWindowProcW(_hwnd, _message, _wParam, _lParam);
		}

		auto* impl = reinterpret_cast<Window::Impl*>(GetWindowLongPtrW(_hwnd, GWLP_USERDATA));
		if (impl == nullptr)
		{
			// WM_NCCREATE보다 먼저 오는 메시지(WM_GETMINMAXINFO)이거나 창을 파괴하는 중
			return DefWindowProcW(_hwnd, _message, _wParam, _lParam);
		}

		if (HandleImeMessage(impl, _message, _lParam))
		{
			return 0;
		}

		switch (_message)
		{
		case WM_CLOSE:
			// DefWindowProc에 넘기면 창이 바로 파괴됨. 이벤트만 보내고 결정은 사용하는 쪽에 맡김
			Internal::PushSimple(impl->owner, EventType::WindowClose);
			return 0;

		case WM_SIZE:
			// TODO(M4): 최소화하면 0x0이 옴. 스왑체인까지 전달되지 않도록 WindowMinimize로 분리
			impl->width  = LOWORD(_lParam);
			impl->height = HIWORD(_lParam);
			Internal::PushResize(impl->owner, impl->width, impl->height);
			return 0;

		case WM_SETFOCUS:
			focusedImpl = impl;
			Internal::PushSimple(impl->owner, EventType::WindowFocus);
			return 0;

		case WM_KILLFOCUS:
			// 누른 채로 포커스를 잃으면 Up이 오지 않으므로 직접 모두 뗌 (Alt+Tab 등)
			Internal::ReleaseAllKeys(impl->owner);
			Internal::ReleaseAllMouseButtons(impl->owner);
			if (GetCapture() == _hwnd)
			{
				ReleaseCapture();
			}
			if (focusedImpl == impl)
			{
				focusedImpl = nullptr;
			}
			Internal::PushSimple(impl->owner, EventType::WindowBlur);
			return 0;

		case WM_ENTERMENULOOP:
			// 제목줄 메뉴가 열려 있는 동안에는 메뉴가 키를 모두 가져감
			Internal::ReleaseAllKeys(impl->owner);
			break;

		case WM_ERASEBKGND:
			// 배경은 렌더러가 그림. OS가 지우면 크기를 바꿀 때 깜빡임
			return 1;

		// 키보드. SYS 계열은 Alt를 누른 상태이거나 F10
		case WM_KEYDOWN:
		case WM_SYSKEYDOWN:
		case WM_KEYUP:
		case WM_SYSKEYUP:
			OnKey(impl, _wParam, _lParam);
			break;      // DefWindowProc으로 넘겨야 Alt+F4가 동작

		// 글자. 한글 확정 글자는 HandleImeMessage에서 처리
		case WM_CHAR:
			PushUtf16(impl, static_cast<wchar_t>(_wParam));
			return 0;

		case WM_SYSCHAR:
			// Alt+글자. DefWindowProc에 넘기면 메뉴 단축키를 찾다가 실패음이 남
			return 0;

		case WM_UNICHAR:
			// 일부 입력기가 코드포인트를 직접 보냄. UNICODE_NOCHAR는 지원하는지 묻는 것
			if (_wParam == UNICODE_NOCHAR)
			{
				return TRUE;
			}
			Internal::PushText(impl->owner, static_cast<char32_t>(_wParam));
			return 0;

		case WM_SYSCOMMAND:
			// Alt나 F10만 눌렀다 떼면 메뉴 모드로 들어가 다음 키를 삼키므로 막음
			// Alt+Space(창 메뉴)도 함께 막힘. 하위 4비트는 OS가 내부적으로 사용
			if ((_wParam & 0xFFF0) == SC_KEYMENU)
			{
				return 0;
			}
			break;

		// 마우스
		case WM_LBUTTONDOWN: OnMouseButton(impl, MouseButton::Left, true);    return 0;
		case WM_LBUTTONUP:   OnMouseButton(impl, MouseButton::Left, false);   return 0;
		case WM_RBUTTONDOWN: OnMouseButton(impl, MouseButton::Right, true);   return 0;
		case WM_RBUTTONUP:   OnMouseButton(impl, MouseButton::Right, false);  return 0;
		case WM_MBUTTONDOWN: OnMouseButton(impl, MouseButton::Middle, true);  return 0;
		case WM_MBUTTONUP:   OnMouseButton(impl, MouseButton::Middle, false); return 0;

		// X 버튼은 처리했으면 TRUE를 반환하는 것이 규칙
		case WM_XBUTTONDOWN: OnMouseButton(impl, GetXButton(_wParam), true);  return TRUE;
		case WM_XBUTTONUP:   OnMouseButton(impl, GetXButton(_wParam), false); return TRUE;

		case WM_CAPTURECHANGED:
			// 다른 창이 마우스를 가져가면 Up이 오지 않으므로 직접 뗌
			if (reinterpret_cast<HWND>(_lParam) != _hwnd)
			{
				Internal::ReleaseAllMouseButtons(impl->owner);
			}
			return 0;

		case WM_MOUSEMOVE:
			OnMouseMove(impl, _lParam);
			return 0;

		case WM_MOUSELEAVE:
			impl->cursorTracked = false;
			Internal::PushSimple(impl->owner, EventType::MouseLeave);
			return 0;

		case WM_MOUSEWHEEL:
			Internal::PushWheel(impl->owner, 0.0f, GetWheelSteps(_wParam), false);
			return 0;

		case WM_MOUSEHWHEEL:
			Internal::PushWheel(impl->owner, GetWheelSteps(_wParam), 0.0f, false);
			return 0;
		}

		return DefWindowProcW(_hwnd, _message, _wParam, _lParam);
	}

	// 파괴 중에 오는 메시지와 보정 코드가 곧 지워질 impl을 건드리지 않도록 떼어 냄
	void DetachImpl(Window::Impl* _impl)
	{
		SetWindowLongPtrW(_impl->hwnd, GWLP_USERDATA, 0);
		if (focusedImpl == _impl)
		{
			focusedImpl = nullptr;
		}
	}
}

namespace Liminal::Platform
{
	Window::Impl* CreateWindowImpl(Window* _owner, const WindowDesc& _desc)
	{
		DWORD style = WS_OVERLAPPEDWINDOW;
		if (!_desc.resizable)
		{
			style &= ~static_cast<DWORD>(WS_THICKFRAME | WS_MAXIMIZEBOX);
		}
		const DWORD exStyle = WS_EX_APPWINDOW;

		// 요청 크기는 클라이언트 영역이므로 테두리와 제목줄을 더한 바깥 크기로 변환
		// TODO(M4): 지금은 시스템 DPI 기준. 창이 놓인 모니터의 DPI로 바꾸기
		const UINT dpi = GetDpiForSystem();
		RECT rect{};
		rect.right  = MulDiv(_desc.width, static_cast<int>(dpi), USER_DEFAULT_SCREEN_DPI);
		rect.bottom = MulDiv(_desc.height, static_cast<int>(dpi), USER_DEFAULT_SCREEN_DPI);
		AdjustWindowRectExForDpi(&rect, style, FALSE, exStyle, dpi);

		const std::wstring title = Win32::Utf8ToWide(_desc.title);

		auto* impl  = new Window::Impl();
		impl->owner = _owner;
		impl->systemImeUI = _desc.systemImeUI;

		const HWND hwnd = CreateWindowExW(
			exStyle, Win32::WindowClassName, title.c_str(), style,
			CW_USEDEFAULT, CW_USEDEFAULT,
			rect.right - rect.left, rect.bottom - rect.top,
			nullptr, nullptr, GetModuleHandleW(nullptr),
			impl);      // WM_NCCREATE의 lpCreateParams로 전달됨

		if (hwnd == nullptr)
		{
			delete impl;
			return nullptr;
		}

		// 숨긴 채로 만들면 WM_SIZE가 아직 오지 않을 수 있으므로 직접 읽어 둠
		RECT client{};
		GetClientRect(hwnd, &client);
		impl->width  = client.right;
		impl->height = client.bottom;

		if (_desc.visible)
		{
			ShowWindow(hwnd, SW_SHOW);
		}

		return impl;
	}

	void DestroyWindowImpl(Window::Impl* _impl)
	{
		if (_impl == nullptr)
		{
			return;
		}

		Win32::DetachImpl(_impl);
		DestroyWindow(_impl->hwnd);
		delete _impl;
	}

	NativeHandle GetNativeHandle(const Window::Impl* _impl)
	{
		NativeHandle handle{};
		handle.type  = NativeHandleType::Win32;
		handle.win32 = { _impl->hwnd, GetModuleHandleW(nullptr) };
		return handle;
	}

	Extent GetWindowSize(const Window::Impl* _impl)
	{
		return { _impl->width, _impl->height };
	}

	void SetWindowTitle(Window::Impl* _impl, const char* _title)
	{
		SetWindowTextW(_impl->hwnd, Win32::Utf8ToWide(_title).c_str());
	}

	void SetTextInputActive(Window::Impl* _impl, bool _active)
	{
		Win32::SetImeEnabled(_impl, _active);
	}

	void SetTextInputRect(Window::Impl* _impl, int32_t _x, int32_t _y, int32_t _width, int32_t _height)
	{
		_impl->textInputRect = { _x, _y, _x + _width, _y + _height };
		Win32::UpdateImePosition(_impl);
	}
}
