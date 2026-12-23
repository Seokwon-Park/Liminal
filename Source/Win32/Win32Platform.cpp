#include "Win32/Win32Common.h"

#include <cassert>

// Liminal(StaticLib)을 링크하는 쪽에서 자동으로 함께 링크되도록 지정
// 링커는 실제로 참조된 .obj의 지시문만 처리하므로 항상 쓰이는 이 파일에 둠
#pragma comment(lib, "user32.lib")   // 창, 메시지
#pragma comment(lib, "gdi32.lib")    // HDC, 픽셀 포맷
#pragma comment(lib, "shell32.lib")  // 드래그 앤 드롭
#pragma comment(lib, "shcore.lib")   // 모니터별 DPI
#pragma comment(lib, "dwmapi.lib")   // 다크 모드 타이틀바 등
#pragma comment(lib, "imm32.lib")    // IME (한글 입력)
#pragma comment(lib, "xinput.lib")   // 게임패드

namespace Liminal::Win32
{
	std::wstring Utf8ToWide(const char* _utf8)
	{
		if (_utf8 == nullptr || _utf8[0] == '\0')
		{
			return {};
		}

		// 첫 호출은 필요한 길이만 구함. -1을 넘겼으므로 끝의 L'\0'까지 포함된 길이
		const int length = MultiByteToWideChar(CP_UTF8, 0, _utf8, -1, nullptr, 0);
		if (length <= 0)
		{
			return {};
		}

		std::wstring wide(static_cast<size_t>(length), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, _utf8, -1, wide.data(), length);
		wide.pop_back();    // std::wstring이 종료 문자를 따로 관리하므로 제거
		return wide;
	}

	std::string WideToUtf8(std::wstring_view _wide)
	{
		if (_wide.empty())
		{
			return {};
		}

		const int wideLength = static_cast<int>(_wide.size());
		const int length = WideCharToMultiByte(CP_UTF8, 0, _wide.data(), wideLength, nullptr, 0, nullptr, nullptr);

		std::string utf8(static_cast<size_t>(length), '\0');
		WideCharToMultiByte(CP_UTF8, 0, _wide.data(), wideLength, utf8.data(), length, nullptr, nullptr);
		return utf8;
	}
}

namespace Liminal::Platform
{
	namespace
	{
		LARGE_INTEGER timerFrequency{};

		// OS가 KeyUp을 보내지 않는 경우를 보정
		//  - 양쪽 Shift를 함께 눌렀다 떼면 KeyUp이 하나만 옴
		//  - Win+V 같은 시스템 단축키는 Win 키의 KeyUp을 가로챔
		void ReleaseMissedKeys()
		{
			const Window::Impl* impl = Win32::GetFocusedImpl();
			if (impl == nullptr)
			{
				return;
			}

			struct KeyPair
			{
				int virtualKey;
				Key key;
			};
			constexpr KeyPair pairs[] =
			{
				{ VK_LSHIFT, Key::LeftShift },
				{ VK_RSHIFT, Key::RightShift },
				{ VK_LWIN,   Key::LeftSuper },
				{ VK_RWIN,   Key::RightSuper },
			};

			for (const KeyPair& pair : pairs)
			{
				const bool isDown = (GetKeyState(pair.virtualKey) & 0x8000) != 0;
				if (!isDown)
				{
					// 눌려 있지 않던 키는 PushKey가 걸러 냄
					Internal::PushKey(impl->owner, { pair.key, 0, Win32::GetModifiers(), false, false }, false);
				}
			}
		}
	}

	bool Init()
	{
		// 모니터별 DPI를 직접 처리하겠다고 알림. 안 하면 Windows가 창을 비트맵 확대해서 흐려짐
		// 실패는 무시: 매니페스트로 이미 지정된 경우에도 실패로 돌아옴
		SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

		QueryPerformanceFrequency(&timerFrequency);

		WNDCLASSEXW windowClass{};
		windowClass.cbSize        = sizeof(windowClass);
		windowClass.style         = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;  // CS_OWNDC: WGL이 HDC를 유지하려면 필요
		windowClass.lpfnWndProc   = Win32::WindowProc;
		windowClass.hInstance     = GetModuleHandleW(nullptr);
		windowClass.hIcon         = LoadIconW(nullptr, IDI_APPLICATION);
		windowClass.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
		windowClass.lpszClassName = Win32::WindowClassName;
		if (RegisterClassExW(&windowClass) == 0)
		{
			return false;
		}

		if (!Win32::InitClipboard())
		{
			UnregisterClassW(Win32::WindowClassName, GetModuleHandleW(nullptr));
			return false;
		}
		return true;
	}

	void Shutdown()
	{
		Win32::ShutdownClipboard();

		// 이 클래스로 만든 창이 남아 있으면 실패함
		[[maybe_unused]] const BOOL unregistered = UnregisterClassW(Win32::WindowClassName, GetModuleHandleW(nullptr));
		assert(unregistered && "Shutdown 전에 모든 Window를 Destroy해야 함");
	}

	void PumpEvents(double _timeoutSeconds)
	{
		if (_timeoutSeconds != 0.0)
		{
			const DWORD milliseconds = _timeoutSeconds < 0.0 ? INFINITE : static_cast<DWORD>(_timeoutSeconds * 1000.0);

			// MWMO_INPUTAVAILABLE: 이전에 확인만 하고 꺼내지 않은 메시지가 있어도 바로 깨어남
			MsgWaitForMultipleObjectsEx(0, nullptr, milliseconds, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
		}

		MSG message;
		while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&message);     // 키 메시지에서 WM_CHAR 생성 (M3에서 사용)
			DispatchMessageW(&message);     // 해당 창의 WindowProc 호출
		}

		ReleaseMissedKeys();
		Win32::FlushMonitorsChanged();

		// 포커스를 얻는 순간이 아니라 여기서 고정
		// 제목줄을 눌러 돌아온 경우 바로 고정하면 커서가 튀어 창을 끌 수 없음
		Win32::UpdateCursorLock();
	}

	uint64_t GetTimerValue()
	{
		LARGE_INTEGER value;
		QueryPerformanceCounter(&value);
		return static_cast<uint64_t>(value.QuadPart);
	}

	uint64_t GetTimerFrequency()
	{
		return static_cast<uint64_t>(timerFrequency.QuadPart);
	}
}
