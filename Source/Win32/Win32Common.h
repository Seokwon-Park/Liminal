#pragma once

// WIN32_LEAN_AND_MEAN, NOMINMAX, UNICODE는 premake5.lua에서 정의
#include <Windows.h>

#include <string>

#include "Internal.h"

namespace Liminal
{
	struct Window::Impl
	{
		Window* owner  = nullptr;   // 이벤트에 창 ID를 넣기 위해 필요
		HWND    hwnd   = nullptr;
		int32_t width  = 0;         // 클라이언트 영역 픽셀 크기
		int32_t height = 0;
		bool    cursorTracked = false;  // TrackMouseEvent를 요청해 둔 상태 = 커서가 창 안에 있음
	};
}

namespace Liminal::Win32
{
	inline constexpr wchar_t WindowClassName[] = L"LiminalWindow";

	std::wstring Utf8ToWide(const char* _utf8);

	LRESULT CALLBACK WindowProc(HWND _hwnd, UINT _message, WPARAM _wParam, LPARAM _lParam);

	Window::Impl* GetFocusedImpl();     // 키보드 포커스를 가진 Liminal 창. 없으면 nullptr

	void          DetachImpl(Window::Impl* _impl);

	Key       ScancodeToKey(uint32_t _scancode);                // 스캔코드(8비트) | extended(KF_EXTENDED)
	uint32_t  VirtualKeyToScancode(UINT _virtualKey);           // 위와 같은 형식. 모르는 키는 0
	Modifiers GetModifiers();
}
