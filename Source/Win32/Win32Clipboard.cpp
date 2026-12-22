#include "Win32/Win32Common.h"

#include <cstring>

namespace Liminal::Win32
{
	namespace
	{
		// 클립보드의 소유자가 될 보이지 않는 창
		// 소유자 없이 열면 EmptyClipboard 뒤에 SetClipboardData가 실패함
		HWND clipboardOwner = nullptr;

		// 다른 프로그램이 열고 있으면 실패하므로 잠깐씩 쉬며 다시 시도
		bool OpenClipboardWithRetry()
		{
			constexpr int MaxAttempts = 10;
			for (int i = 0; i < MaxAttempts; ++i)
			{
				if (OpenClipboard(clipboardOwner))
				{
					return true;
				}
				Sleep(1);
			}
			return false;
		}
	}

	bool InitClipboard()
	{
		// HWND_MESSAGE: 화면에 나타나지 않고 메시지만 받는 창
		clipboardOwner = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0,
			HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
		return clipboardOwner != nullptr;
	}

	void ShutdownClipboard()
	{
		DestroyWindow(clipboardOwner);
		clipboardOwner = nullptr;
	}
}

namespace Liminal::Platform
{
	bool SetClipboardText(const char* _text)
	{
		const std::wstring wide  = Win32::Utf8ToWide(_text);
		const size_t       bytes = (wide.size() + 1) * sizeof(wchar_t);     // 끝의 L'\0' 포함

		// 클립보드에는 GMEM_MOVEABLE로 만든 메모리만 넘길 수 있음
		const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
		if (memory == nullptr)
		{
			return false;
		}

		void* destination = GlobalLock(memory);
		if (destination == nullptr)
		{
			GlobalFree(memory);
			return false;
		}
		std::memcpy(destination, wide.c_str(), bytes);
		GlobalUnlock(memory);

		bool succeeded = false;
		if (Win32::OpenClipboardWithRetry())
		{
			EmptyClipboard();
			succeeded = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
			CloseClipboard();
		}

		// 성공하면 메모리의 주인이 시스템으로 바뀌므로 해제하면 안 됨
		if (!succeeded)
		{
			GlobalFree(memory);
		}
		return succeeded;
	}

	std::string GetClipboardText()
	{
		if (!Win32::OpenClipboardWithRetry())
		{
			return {};
		}

		std::string text;

		// 이 메모리의 주인은 클립보드이므로 해제하지 않음
		if (const HANDLE data = GetClipboardData(CF_UNICODETEXT))
		{
			if (const auto* wide = static_cast<const wchar_t*>(GlobalLock(data)))
			{
				// 다른 프로그램이 끝의 L'\0'을 빠뜨렸을 수 있으므로 메모리 크기를 넘지 않게 읽음
				text = Win32::WideToUtf8({ wide, wcsnlen(wide, GlobalSize(data) / sizeof(wchar_t)) });
				GlobalUnlock(data);
			}
		}

		CloseClipboard();
		return text;
	}
}
