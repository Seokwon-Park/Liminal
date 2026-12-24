#pragma once

// WIN32_LEAN_AND_MEAN, NOMINMAX, UNICODE는 premake5.lua에서 정의
#include <Windows.h>
#include <imm.h>
#include <Xinput.h>

#include <string>
#include <string_view>

#include "Internal.h"

namespace Liminal
{
	struct Window::Impl
	{
		Window* owner  = nullptr;   // 이벤트에 창 ID를 넣기 위해 필요
		HWND    hwnd   = nullptr;

		// 마지막으로 알린 값. 바뀐 것만 이벤트를 보내기 위해 저장
		Platform::WindowState state = Platform::WindowState::Normal;
		UINT    dpi = USER_DEFAULT_SCREEN_DPI;
		Extent  logicalSize;        // 클라이언트 영역
		Extent  pixelSize;
		int32_t x = 0;              // 바깥 테두리, 화면 픽셀
		int32_t y = 0;

		bool    creating       = true;  // 만드는 도중에 온 크기와 위치는 이벤트로 알리지 않음
		bool    keepPixelSize  = false; // SetContentRect 안. 배율이 바뀌어도 정한 픽셀 크기를 지킴
		bool    customTitleBar = false; // WindowDesc::customTitleBar
		bool    focusable        = true;    // WindowDesc::focusable
		bool    mousePassthrough = false;

		DWORD   cursorTracking = 0;     // TrackMouseEvent에 요청해 둔 값. 0이면 커서가 창 밖에 있음
		HCURSOR cursor = nullptr;       // 클라이언트 영역에서 보일 모양
		bool    focusOnShow = true;     // WindowDesc::focusOnShow

		Extent  minSize;                // 논리. 0이면 제한 없음
		Extent  maxSize;

		// 전체 화면에서 돌아갈 상태
		bool            fullscreen = false;
		DWORD           savedStyle = 0;
		RECT            savedRect{};        // 보통 상태일 때의 바깥 테두리
		WINDOWPLACEMENT savedPlacement{};   // 최대화 상태일 때 사용
		Extent          savedSize;          // 논리

		HICON   bigIcon   = nullptr;    // Alt+Tab과 작업 표시줄. SetIcon을 부르지 않았으면 nullptr
		HICON   smallIcon = nullptr;    // 제목줄

		bool    systemImeUI = true;     // WindowDesc::systemImeUI
		RECT    textInputRect{};        // 조합 창과 후보 창을 둘 위치 (논리)
		wchar_t highSurrogate = 0;      // WM_CHAR로 앞쪽 절반만 온 UTF-16 서로게이트
	};
}

namespace Liminal::Win32
{
	inline constexpr wchar_t WindowClassName[] = L"LiminalWindow";

	std::wstring Utf8ToWide(const char* _utf8);
	std::string  WideToUtf8(std::wstring_view _wide);

	LRESULT CALLBACK WindowProc(HWND _hwnd, UINT _message, WPARAM _wParam, LPARAM _lParam);

	Window::Impl* GetFocusedImpl();     // 키보드 포커스를 가진 Liminal 창. 없으면 nullptr

	void          DetachImpl(Window::Impl* _impl);

	Extent ToPixels(Extent _logical, UINT _dpi);
	RECT   GetOuterRect(const Window::Impl* _impl, const RECT& _client, UINT _dpi);    // 클라이언트 영역에 테두리를 더함
	SIZE   GetOuterSize(const Window::Impl* _impl, Extent _logicalSize, UINT _dpi);
	void ReadGeometry(Window::Impl* _impl);

	Key       ScancodeToKey(uint32_t _scancode);                // 스캔코드(8비트) | extended(KF_EXTENDED)
	uint32_t  VirtualKeyToScancode(UINT _virtualKey);           // 위와 같은 형식. 모르는 키는 0
	Modifiers GetModifiers();

	// 커서 (Win32Cursor.cpp)
	void UpdateCursorLock();                        // 포커스와 CursorMode에 맞게 고정하거나 풂
	void ApplyCursor(const Window::Impl* _impl);    // 모양과 숨김을 OS에 적용
	void OnRawInput(const Window::Impl* _impl, LPARAM _lParam);

	// 클립보드 (Win32Clipboard.cpp)
	bool InitClipboard();
	void ShutdownClipboard();

	// 아이콘 (Win32Icon.cpp)
	void DestroyIcons(Window::Impl* _impl);

	// 게임패드 (Win32Gamepad.cpp)
	GamepadState ToGamepadState(const XINPUT_GAMEPAD& _gamepad);

	// 모니터 (Win32Monitor.cpp)
	// OS 메시지는 창마다 하나씩 오므로 표시만 해 두고 PumpEvents 끝에서 한 번만 알림
	void MarkMonitorsChanged();
	void FlushMonitorsChanged();

	// 글자 입력 (Win32Ime.cpp)
	void PushUtf16(Window::Impl* _impl, wchar_t _unit);
	void SetImeEnabled(Window::Impl* _impl, bool _enabled);
	void FinishComposition(const Window::Impl* _impl, DWORD _action);   // CPS_COMPLETE 또는 CPS_CANCEL
	void UpdateImePosition(const Window::Impl* _impl);

	// true면 처리가 끝난 것이므로 WindowProc은 0을 반환
	// false면 계속 진행. 이때 _lParam이 바뀌어 있을 수 있음
	bool HandleImeMessage(Window::Impl* _impl, UINT _message, LPARAM& _lParam);
}
