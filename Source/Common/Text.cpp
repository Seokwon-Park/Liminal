#include "Internal.h"

#include <algorithm>
#include <cstring>

namespace Liminal::Internal
{
	// 코드포인트 크기에 따라 1~4바이트
	// 첫 바이트의 앞쪽 비트가 전체 길이를 나타내고, 나머지 바이트는 모두 10xxxxxx
	size_t EncodeUtf8(char32_t _codepoint, char (&_out)[4])
	{
		const auto continuation = [](char32_t _bits) { return static_cast<char>(0x80 | (_bits & 0x3F)); };

		if (_codepoint < 0x80)
		{
			_out[0] = static_cast<char>(_codepoint);
			return 1;
		}
		if (_codepoint < 0x800)
		{
			_out[0] = static_cast<char>(0xC0 | (_codepoint >> 6));
			_out[1] = continuation(_codepoint);
			return 2;
		}
		if (_codepoint < 0x10000)
		{
			// UTF-16 서로게이트용으로 예약된 값. 글자가 아님
			if (_codepoint >= 0xD800 && _codepoint <= 0xDFFF)
			{
				return 0;
			}

			_out[0] = static_cast<char>(0xE0 | (_codepoint >> 12));
			_out[1] = continuation(_codepoint >> 6);
			_out[2] = continuation(_codepoint);
			return 3;
		}
		if (_codepoint <= 0x10FFFF)
		{
			_out[0] = static_cast<char>(0xF0 | (_codepoint >> 18));
			_out[1] = continuation(_codepoint >> 12);
			_out[2] = continuation(_codepoint >> 6);
			_out[3] = continuation(_codepoint);
			return 4;
		}
		return 0;
	}

	void PushText(const Window* _window, char32_t _codepoint)
	{
		// Backspace, Tab, Enter, Esc와 Ctrl+글자도 제어 문자로 들어옴. 이런 키는 KeyDown으로 처리해야 함
		const bool isControl = _codepoint < 0x20 || (_codepoint >= 0x7F && _codepoint < 0xA0);
		if (!_window->IsTextInputActive() || isControl)
		{
			return;
		}

		char encoded[4];
		const size_t length = EncodeUtf8(_codepoint, encoded);
		if (length == 0)
		{
			return;
		}

		Event event{};
		event.type   = EventType::TextInput;
		event.window = _window->GetID();
		event.text   = {};
		event.text.codepoint = _codepoint;
		std::memcpy(event.text.utf8, encoded, length);
		PushEvent(event);
	}

	void PushComposition(Window* _window, const char32_t* _text, size_t _length, int32_t _cursor)
	{
		if (!_window->IsTextInputActive())
		{
			return;
		}

		// 조합이 끝났다는 알림은 OS가 여러 번 보낼 수 있으므로 한 번만 전달
		bool& composing = WindowAccess::Composing(*_window);
		if (_length == 0 && !composing)
		{
			return;
		}
		composing = _length > 0;

		Event event{};
		event.type   = EventType::TextComposition;
		event.window = _window->GetID();
		event.text   = {};

		size_t  usedBytes = 0;
		int32_t usedChars = 0;
		for (size_t i = 0; i < _length; ++i)
		{
			char encoded[4];
			const size_t length = EncodeUtf8(_text[i], encoded);

			// 마지막 한 칸은 '\0' 자리
			if (usedBytes + length > sizeof(event.text.utf8) - 1)
			{
				break;
			}

			std::memcpy(event.text.utf8 + usedBytes, encoded, length);
			usedBytes += length;
			++usedChars;
		}

		event.text.cursor = std::clamp(_cursor, 0, usedChars);
		PushEvent(event);
	}
}
