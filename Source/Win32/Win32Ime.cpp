#include "Win32/Win32Common.h"

namespace Liminal::Win32
{
	namespace
	{
		bool IsHighSurrogate(wchar_t _unit) { return _unit >= 0xD800 && _unit <= 0xDBFF; }
		bool IsLowSurrogate(wchar_t _unit)  { return _unit >= 0xDC00 && _unit <= 0xDFFF; }

		// U+10000 이상(이모지 등)은 UTF-16에서 앞뒤 두 개로 나뉨. 각각 10비트씩 담고 있음
		char32_t CombineSurrogates(wchar_t _high, wchar_t _low)
		{
			return 0x10000 + ((static_cast<char32_t>(_high) - 0xD800) << 10) + (static_cast<char32_t>(_low) - 0xDC00);
		}

		std::u32string WideToUtf32(const wchar_t* _text, size_t _length)
		{
			std::u32string result;
			result.reserve(_length);

			for (size_t i = 0; i < _length; ++i)
			{
				if (IsHighSurrogate(_text[i]) && i + 1 < _length && IsLowSurrogate(_text[i + 1]))
				{
					result.push_back(CombineSurrogates(_text[i], _text[i + 1]));
					++i;
				}
				else
				{
					result.push_back(_text[i]);
				}
			}
			return result;
		}

		std::wstring ReadCompositionString(HIMC _context, DWORD _type)
		{
			// 길이가 글자 수가 아니라 바이트 수로 돌아옴
			const LONG bytes = ImmGetCompositionStringW(_context, _type, nullptr, 0);
			if (bytes <= 0)
			{
				return {};
			}

			std::wstring text(static_cast<size_t>(bytes) / sizeof(wchar_t), L'\0');
			ImmGetCompositionStringW(_context, _type, text.data(), static_cast<DWORD>(bytes));
			return text;
		}

		void OnComposition(Window::Impl* _impl, LPARAM _flags)
		{
			const HIMC context = ImmGetContext(_impl->hwnd);
			if (context == nullptr)
			{
				return;
			}

			// 메시지 하나에 확정 글자와 다음 조합 글자가 같이 올 수 있음
			// "한" 다음에 ㄱ을 치면 RESULTSTR = 한, COMPSTR = ㄱ. 확정 글자를 먼저 보내야 순서가 맞음
			if (_flags & GCS_RESULTSTR)
			{
				const std::wstring result = ReadCompositionString(context, GCS_RESULTSTR);
				for (const char32_t codepoint : WideToUtf32(result.data(), result.size()))
				{
					Internal::PushText(_impl->owner, codepoint);
				}
			}

			if (_flags & GCS_COMPSTR)
			{
				const std::wstring   composition = ReadCompositionString(context, GCS_COMPSTR);
				const std::u32string text = WideToUtf32(composition.data(), composition.size());

				// 커서 위치는 UTF-16 단위로 오므로 글자 단위로 바꿈
				// 한글은 커서가 늘 조합 중인 글자 뒤에 있으므로 IME가 알려 주는 값을 쓰지 않음
				const bool korean = PRIMARYLANGID(LOWORD(GetKeyboardLayout(0))) == LANG_KOREAN;
				size_t cursor = composition.size();
				if (!korean && (_flags & GCS_CURSORPOS))
				{
					const LONG position = ImmGetCompositionStringW(context, GCS_CURSORPOS, nullptr, 0);
					if (position >= 0 && static_cast<size_t>(position) < cursor)
					{
						cursor = static_cast<size_t>(position);
					}
				}
				cursor = WideToUtf32(composition.data(), cursor).size();

				Internal::PushComposition(_impl->owner, text.data(), text.size(), static_cast<int32_t>(cursor));
			}

			ImmReleaseContext(_impl->hwnd, context);
		}
	}

	void PushUtf16(Window::Impl* _impl, wchar_t _unit)
	{
		// 서로게이트 쌍은 WM_CHAR 두 번에 나눠 옴
		if (IsHighSurrogate(_unit))
		{
			_impl->highSurrogate = _unit;
			return;
		}

		// 짝이 없는 뒤쪽 절반은 그대로 넘겨도 PushText가 버림
		char32_t codepoint = _unit;
		if (IsLowSurrogate(_unit) && _impl->highSurrogate != 0)
		{
			codepoint = CombineSurrogates(_impl->highSurrogate, _unit);
		}
		_impl->highSurrogate = 0;

		Internal::PushText(_impl->owner, codepoint);
	}

	void FinishComposition(const Window::Impl* _impl, DWORD _action)
	{
		// 확정된 글자는 이 함수가 돌아오기 전에 WM_IME_COMPOSITION으로 옴
		if (const HIMC context = ImmGetContext(_impl->hwnd))
		{
			ImmNotifyIME(context, NI_COMPOSITIONSTR, _action, 0);
			ImmReleaseContext(_impl->hwnd, context);
		}
	}

	void SetImeEnabled(Window::Impl* _impl, bool _enabled)
	{
		if (!_enabled)
		{
			// 조합 중이면 먼저 취소. 그대로 떼면 만들다 만 글자가 남음
			FinishComposition(_impl, CPS_CANCEL);
			Internal::PushComposition(_impl->owner, nullptr, 0, 0);
		}

		// 창에서 입력 컨텍스트를 떼면 IME가 꺼지고, IACE_DEFAULT로 기본 컨텍스트를 되돌리면 켜짐
		ImmAssociateContextEx(_impl->hwnd, nullptr, _enabled ? IACE_DEFAULT : 0);
		_impl->highSurrogate = 0;
	}

	void UpdateImePosition(const Window::Impl* _impl)
	{
		const HIMC context = ImmGetContext(_impl->hwnd);
		if (context == nullptr)
		{
			return;
		}

		const auto toPixels = [_impl](LONG _value)
		{
			return static_cast<LONG>(MulDiv(_value, static_cast<int>(_impl->dpi), USER_DEFAULT_SCREEN_DPI));
		};
		const RECT& logical = _impl->textInputRect;
		const RECT  rect    = { toPixels(logical.left), toPixels(logical.top), toPixels(logical.right), toPixels(logical.bottom) };

		// 조합 창은 입력란의 왼쪽 위에
		COMPOSITIONFORM composition{};
		composition.dwStyle      = CFS_POINT;
		composition.ptCurrentPos = { rect.left, rect.top };
		ImmSetCompositionWindow(context, &composition);

		// 후보 창은 입력란을 가리지 않도록 그 아래에
		CANDIDATEFORM candidate{};
		candidate.dwIndex      = 0;
		candidate.dwStyle      = CFS_EXCLUDE;
		candidate.ptCurrentPos = { rect.left, rect.bottom };
		candidate.rcArea       = rect;
		ImmSetCandidateWindow(context, &candidate);

		ImmReleaseContext(_impl->hwnd, context);
	}

	bool HandleImeMessage(Window::Impl* _impl, UINT _message, LPARAM& _lParam)
	{
		switch (_message)
		{
		case WM_IME_SETCONTEXT:
			if (!_impl->systemImeUI)
			{
				// OS 조합 창만 숨기고 후보 창은 그대로 둠
				_lParam &= ~static_cast<LPARAM>(ISC_SHOWUICOMPOSITIONWINDOW);
			}
			return false;

		case WM_IME_STARTCOMPOSITION:
			UpdateImePosition(_impl);
			return !_impl->systemImeUI;     // DefWindowProc에 넘기면 OS가 조합 창을 띄움

		case WM_IME_COMPOSITION:
			OnComposition(_impl, _lParam);

			// 확정 글자는 이미 보냈음. 이 비트를 남기면 DefWindowProc이 WM_CHAR로 한 번 더 보냄
			_lParam &= ~static_cast<LPARAM>(GCS_RESULTSTR);
			return !_impl->systemImeUI;

		case WM_IME_ENDCOMPOSITION:
			Internal::PushComposition(_impl->owner, nullptr, 0, 0);
			return !_impl->systemImeUI;

		default:
			return false;
		}
	}
}
