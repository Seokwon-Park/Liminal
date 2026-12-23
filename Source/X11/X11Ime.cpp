#include "X11/X11Common.h"

#include <algorithm>
#include <climits>
#include <cwchar>

namespace Liminal::X11
{
	namespace
	{
		bool inputMethodLost = false;

		std::u32string ToUtf32(const XIMText& _text)
		{
			std::u32string result;
			if (_text.encoding_is_wchar)
			{
				// 리눅스의 wchar_t는 4바이트라 그대로 코드포인트
				for (unsigned short i = 0; i < _text.length; ++i)
				{
					result.push_back(static_cast<char32_t>(_text.string.wide_char[i]));
				}
				return result;
			}

			// 로캘의 인코딩으로 옴
			const char*    source = _text.string.multi_byte;
			std::mbstate_t state{};
			for (unsigned short i = 0; i < _text.length; ++i)
			{
				wchar_t character = 0;
				const size_t length = std::mbrtowc(&character, source, MB_LEN_MAX, &state);
				if (length == 0 || length > MB_LEN_MAX)     // 글의 끝이거나 변환 실패
				{
					break;
				}
				result.push_back(static_cast<char32_t>(character));
				source += length;
			}
			return result;
		}

		void SendPreedit(const Window::Impl* _impl, int _caret)
		{
			Internal::PushComposition(_impl->owner, _impl->preedit.data(), _impl->preedit.size(), _caret);
		}

		void ClearPreedit(Window::Impl* _impl)
		{
			_impl->preedit.clear();
			SendPreedit(_impl, 0);
		}

		// 입력기가 부르는 콜백. 조합 중인 글자를 직접 그리는 창(systemImeUI = false)에서만 사용
		Bool OnPreeditStart(XIC, XPointer _userData, XPointer)
		{
			reinterpret_cast<Window::Impl*>(_userData)->preedit.clear();
			return -1;      // 글자 수 제한 없음
		}

		Bool OnPreeditDone(XIC, XPointer _userData, XPointer)
		{
			ClearPreedit(reinterpret_cast<Window::Impl*>(_userData));
			return True;
		}

		Bool OnPreeditDraw(XIC, XPointer _userData, XPointer _callData)
		{
			if (_callData != nullptr)
			{
				ChangePreedit(reinterpret_cast<Window::Impl*>(_userData), *reinterpret_cast<const XIMPreeditDrawCallbackStruct*>(_callData));
			}
			return True;
		}

		Bool OnPreeditCaret(XIC, XPointer _userData, XPointer _callData)
		{
			const auto* impl  = reinterpret_cast<const Window::Impl*>(_userData);
			const auto* caret = reinterpret_cast<const XIMPreeditCaretCallbackStruct*>(_callData);
			if (caret != nullptr && caret->direction == XIMAbsolutePosition && !impl->preedit.empty())
			{
				SendPreedit(impl, caret->position);
			}
			return True;
		}

		// 입력기 프로그램이 꺼짐. 이 연결에 속한 것은 Xlib이 모두 정리하므로 다시 건드리면 안 됨
		void OnInputMethodDestroyed(XIM, XPointer, XPointer)
		{
			connection.inputMethod = nullptr;
			inputMethodLost = true;
			for (Window::Impl* impl : connection.windows)
			{
				impl->inputContext  = nullptr;
				impl->tracksPreedit = false;
				ClearPreedit(impl);
			}
		}

		// _preedit 방식 중 입력기가 지원하는 것. 없으면 0
		XIMStyle FindStyle(const XIMStyles& _styles, XIMStyle _preedit)
		{
			for (unsigned short i = 0; i < _styles.count_styles; ++i)
			{
				const XIMStyle style = _styles.supported_styles[i];
				if (style == (_preedit | XIMStatusNothing) || style == (_preedit | XIMStatusNone))
				{
					return style;
				}
			}
			return 0;
		}

		XIC CreateWithPreedit(const Window::Impl* _impl, XIMStyle _style, XVaNestedList _preedit)
		{
			const XIC context = XCreateIC(connection.inputMethod,
				XNInputStyle, _style,
				XNClientWindow, _impl->handle,
				XNFocusWindow, _impl->handle,
				XNPreeditAttributes, _preedit,
				nullptr);
			XFree(_preedit);
			return context;
		}

		// 조합 중인 글자를 콜백으로 받는 방식
		XIC CreateCallbackContext(Window::Impl* _impl, XIMStyle _style)
		{
			const XPointer userData = reinterpret_cast<XPointer>(_impl);
			XICCallback start = { userData, OnPreeditStart };
			XICCallback done  = { userData, OnPreeditDone };
			XICCallback draw  = { userData, OnPreeditDraw };
			XICCallback caret = { userData, OnPreeditCaret };
			return CreateWithPreedit(_impl, _style, XVaCreateNestedList(0,
				XNPreeditStartCallback, &start,
				XNPreeditDoneCallback, &done,
				XNPreeditDrawCallback, &draw,
				XNPreeditCaretCallback, &caret,
				nullptr));
		}

		// 입력기가 조합 창을 textSpot에 띄우는 방식
		XIC CreatePositionContext(Window::Impl* _impl, XIMStyle _style)
		{
			return CreateWithPreedit(_impl, _style, XVaCreateNestedList(0, XNSpotLocation, &_impl->textSpot, nullptr));
		}

		// 입력기가 확정한 글자는 keycode가 0인 KeyPress로 옴
		Bool IsCommitEvent(Display*, XEvent* _event, XPointer _userData)
		{
			const auto* impl = reinterpret_cast<const Window::Impl*>(_userData);
			return _event->type == KeyPress && _event->xkey.keycode == 0 && _event->xkey.window == impl->handle;
		}

		std::string ResetContext(const Window::Impl* _impl)
		{
			std::string pending;
			if (char* text = Xutf8ResetIC(_impl->inputContext))
			{
				pending = text;
				XFree(text);
			}
			return pending;
		}
	}

	std::u32string DecodeUtf8(std::string_view _utf8)
	{
		std::u32string result;
		size_t i = 0;
		while (i < _utf8.size())
		{
			// 첫 바이트의 앞쪽 비트가 전체 길이를 나타냄
			const auto first = static_cast<unsigned char>(_utf8[i]);
			size_t   length    = 0;
			char32_t codepoint = 0;
			if (first < 0x80)
			{
				length    = 1;
				codepoint = first;
			}
			else if ((first & 0xE0) == 0xC0)
			{
				length    = 2;
				codepoint = first & 0x1F;
			}
			else if ((first & 0xF0) == 0xE0)
			{
				length    = 3;
				codepoint = first & 0x0F;
			}
			else if ((first & 0xF8) == 0xF0)
			{
				length    = 4;
				codepoint = first & 0x07;
			}

			// 나머지 바이트는 모두 10xxxxxx
			bool valid = length > 0 && i + length <= _utf8.size();
			for (size_t j = 1; valid && j < length; ++j)
			{
				const auto next = static_cast<unsigned char>(_utf8[i + j]);
				valid     = (next & 0xC0) == 0x80;
				codepoint = (codepoint << 6) | (next & 0x3F);
			}

			if (!valid)
			{
				++i;        // 잘못된 바이트만 건너뛰고 다음 글자부터 다시 읽음
				continue;
			}
			result.push_back(codepoint);
			i += length;
		}
		return result;
	}

	void OpenInputMethod()
	{
		inputMethodLost = false;

		// 어떤 입력기를 쓸지는 XMODIFIERS 환경 변수가 정함 (예: @im=ibus)
		XSetLocaleModifiers("");
		connection.inputMethod = XOpenIM(connection.display, nullptr, nullptr, nullptr);
		if (connection.inputMethod == nullptr)
		{
			// 입력기가 꺼져 있음. Xlib에 들어 있는 기본 입력 방식으로 한글 조합만 빼고 동작
			XSetLocaleModifiers("@im=none");
			connection.inputMethod = XOpenIM(connection.display, nullptr, nullptr, nullptr);
		}

		if (connection.inputMethod != nullptr)
		{
			XIMCallback destroyed = { nullptr, OnInputMethodDestroyed };
			XSetIMValues(connection.inputMethod, XNDestroyCallback, &destroyed, nullptr);
		}
	}

	void CloseInputMethod()
	{
		if (connection.inputMethod != nullptr)
		{
			XCloseIM(connection.inputMethod);
			connection.inputMethod = nullptr;
		}
	}

	void ReopenLostInputMethod()
	{
		// 콜백 안에서 다시 열면 Xlib이 정리하던 것과 꼬이므로 PumpEvents 끝에서 처리
		if (!inputMethodLost)
		{
			return;
		}

		OpenInputMethod();
		for (Window::Impl* impl : connection.windows)
		{
			CreateInputContext(impl);
			SetInputContextFocus(impl, impl == GetFocusedImpl() && impl->owner->IsTextInputActive());
		}
	}

	void CreateInputContext(Window::Impl* _impl)
	{
		_impl->inputContext  = nullptr;
		_impl->tracksPreedit = false;

		XIMStyles* styles = nullptr;
		if (connection.inputMethod == nullptr ||
			XGetIMValues(connection.inputMethod, XNQueryInputStyle, &styles, nullptr) != nullptr || styles == nullptr)
		{
			return;
		}
		const XIMStyle callbacks = FindStyle(*styles, XIMPreeditCallbacks);
		const XIMStyle position  = FindStyle(*styles, XIMPreeditPosition);
		const XIMStyle nothing   = FindStyle(*styles, XIMPreeditNothing);
		XFree(styles);

		if (!_impl->systemImeUI && callbacks != 0)
		{
			_impl->inputContext  = CreateCallbackContext(_impl, callbacks);
			_impl->tracksPreedit = _impl->inputContext != nullptr;
		}
		else if (_impl->systemImeUI && position != 0)
		{
			_impl->inputContext = CreatePositionContext(_impl, position);
		}

		// 원하는 방식이 없으면 표시를 입력기에 모두 맡김
		if (_impl->inputContext == nullptr && nothing != 0)
		{
			_impl->inputContext = XCreateIC(connection.inputMethod,
				XNInputStyle, nothing,
				XNClientWindow, _impl->handle,
				XNFocusWindow, _impl->handle,
				nullptr);
		}
		if (_impl->inputContext == nullptr)
		{
			return;
		}

		// 입력기가 필요로 하는 이벤트도 받도록 추가
		unsigned long filterEvents = 0;
		XGetICValues(_impl->inputContext, XNFilterEvents, &filterEvents, nullptr);
		XWindowAttributes attributes{};
		XGetWindowAttributes(connection.display, _impl->handle, &attributes);
		XSelectInput(connection.display, _impl->handle, attributes.your_event_mask | static_cast<long>(filterEvents));

		UpdateImePosition(_impl);
	}

	void SetInputContextFocus(const Window::Impl* _impl, bool _focused)
	{
		if (_impl->inputContext == nullptr)
		{
			return;
		}

		if (_focused)
		{
			XSetICFocus(_impl->inputContext);
		}
		else
		{
			XUnsetICFocus(_impl->inputContext);
		}
	}

	void UpdateImePosition(Window::Impl* _impl)
	{
		if (_impl->inputContext == nullptr)
		{
			return;
		}

		// 콜백 방식에서는 원래 쓰지 않는 값이지만 후보 창의 위치로 참고하는 입력기가 있음
		XVaNestedList preedit = XVaCreateNestedList(0, XNSpotLocation, &_impl->textSpot, nullptr);
		XSetICValues(_impl->inputContext, XNPreeditAttributes, preedit, nullptr);
		XFree(preedit);
	}

	void ChangePreedit(Window::Impl* _impl, const XIMPreeditDrawCallbackStruct& _change)
	{
		// 바뀐 부분만 옴. chg_first부터 chg_length글자를 text로 바꾸라는 뜻
		std::u32string& preedit = _impl->preedit;
		const size_t first  = std::min(static_cast<size_t>(std::max(_change.chg_first, 0)), preedit.size());
		const size_t length = std::min(static_cast<size_t>(std::max(_change.chg_length, 0)), preedit.size() - first);

		if (_change.text == nullptr)
		{
			preedit.erase(first, length);
		}
		else if (_change.text->string.multi_byte != nullptr)    // 없으면 밑줄 같은 강조만 바뀐 것
		{
			preedit.replace(first, length, ToUtf32(*_change.text));
		}
		SendPreedit(_impl, _change.caret);
	}

	void LookupText(Window::Impl* _impl, XKeyEvent& _event)
	{
		std::u32string text;
		if (_impl->inputContext != nullptr)
		{
			std::string buffer(64, '\0');
			Status status = 0;
			int length = Xutf8LookupString(_impl->inputContext, &_event, buffer.data(), static_cast<int>(buffer.size()), nullptr, &status);
			if (status == XBufferOverflow)
			{
				buffer.resize(static_cast<size_t>(length));
				length = Xutf8LookupString(_impl->inputContext, &_event, buffer.data(), static_cast<int>(buffer.size()), nullptr, &status);
			}
			if (status == XLookupChars || status == XLookupBoth)
			{
				text = DecodeUtf8(std::string_view(buffer.data(), static_cast<size_t>(length)));
			}
		}
		else
		{
			// 입력 방식을 열 수 없는 환경. 서유럽 글자(Latin-1)까지만 받을 수 있음
			char buffer[16];
			const int length = XLookupString(&_event, buffer, sizeof(buffer), nullptr, nullptr);
			for (int i = 0; i < length; ++i)
			{
				text.push_back(static_cast<unsigned char>(buffer[i]));
			}
		}

		// 직접 확정한 뒤에 입력기도 같은 글자를 확정해 보내면 두 번 입력됨
		const bool alreadySent = _event.keycode == 0 && !text.empty() && text == _impl->ignoredCommit;
		_impl->ignoredCommit.clear();
		if (alreadySent)
		{
			return;
		}

		for (const char32_t codepoint : text)
		{
			Internal::PushText(_impl->owner, codepoint);
		}
	}
}

namespace Liminal::Platform
{
	void SetTextInputActive(Window::Impl* _impl, bool _active)
	{
		if (_active)
		{
			X11::SetInputContextFocus(_impl, X11::GetFocusedImpl() == _impl);
			return;
		}

		// 조합 중이던 글자는 취소
		if (_impl->inputContext != nullptr)
		{
			X11::ResetContext(_impl);
		}
		X11::ClearPreedit(_impl);
		X11::SetInputContextFocus(_impl, false);
	}

	void CommitComposition(Window::Impl* _impl)
	{
		if (_impl->inputContext == nullptr || _impl->preedit.empty())
		{
			return;
		}

		// 조합을 끝내면 남은 글자를 반환값으로 주는 입력기, 확정 이벤트로 보내는 입력기, 그냥 버리는 입력기가 있음
		const std::u32string pending  = _impl->preedit;
		const std::u32string returned = X11::DecodeUtf8(X11::ResetContext(_impl));
		_impl->preedit.clear();

		XEvent event;
		bool committed = false;
		while (XCheckIfEvent(X11::connection.display, &event, X11::IsCommitEvent, reinterpret_cast<XPointer>(_impl)))
		{
			X11::LookupText(_impl, event.xkey);
			committed = true;
		}
		if (committed)
		{
			return;
		}

		const std::u32string& text = returned.empty() ? pending : returned;
		for (const char32_t codepoint : text)
		{
			Internal::PushText(_impl->owner, codepoint);
		}
		_impl->ignoredCommit = text;    // 확정 이벤트가 늦게 올 수도 있음
	}

	void SetTextInputRect(Window::Impl* _impl, int32_t _x, int32_t _y, int32_t /*_width*/, int32_t _height)
	{
		// 입력란의 왼쪽 아래. 글자의 기준선을 뜻하는 값이라 창이 입력란을 가리지 않음
		const Extent spot = X11::ToPixels({ _x, _y + _height });
		_impl->textSpot = { static_cast<short>(spot.width), static_cast<short>(spot.height) };
		X11::UpdateImePosition(_impl);
	}
}
