#include "Win32/Win32Common.h"

namespace Liminal::Win32
{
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
			Internal::PushSimple(impl->owner, EventType::WindowFocus);
			return 0;

		case WM_KILLFOCUS:
			Internal::PushSimple(impl->owner, EventType::WindowBlur);
			return 0;

		case WM_ERASEBKGND:
			// 배경은 렌더러가 그림. OS가 지우면 크기를 바꿀 때 깜빡임
			return 1;

		default:
			return DefWindowProcW(_hwnd, _message, _wParam, _lParam);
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

		// 파괴 중에 오는 메시지가 곧 지워질 impl을 건드리지 않도록 먼저 떼어 냄
		SetWindowLongPtrW(_impl->hwnd, GWLP_USERDATA, 0);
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
}
