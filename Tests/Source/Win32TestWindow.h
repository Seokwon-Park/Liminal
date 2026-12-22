#pragma once

#include "TestWindow.h"
#include "Win32/Win32Common.h"

inline HWND GetHwnd(const TestWindow& _test)
{
	return static_cast<HWND>(_test.window->GetNativeHandle().win32.hwnd);
}
