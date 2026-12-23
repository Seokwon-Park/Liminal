#include "X11/X11Common.h"

#include <algorithm>
#include <utility>

// 프로그램끼리 창 메시지로 주고받는 약속(XDND)
//   끄는 쪽: Enter → Position(움직일 때마다) → Drop 또는 Leave
//   받는 쪽: Position마다 Status로 답하고, Drop이 오면 클립보드처럼 내용을 받은 뒤 Finished
namespace Liminal::X11
{
	namespace
	{
		constexpr long Version = 5;

		struct DropState
		{
			const Window::Impl* target = nullptr;   // 파일이 올라와 있는 창
			::Window source   = 0;                  // 끄는 프로그램의 창
			bool     hasFiles = false;
			bool     waiting  = false;              // 내용을 달라고 요청하고 기다리는 중
			int      rootX    = 0;                  // 마지막 위치, 화면 픽셀
			int      rootY    = 0;
		};
		DropState drop;

		void Reply(Atom _message, const std::array<long, 5>& _data)
		{
			XEvent event{};
			event.xclient.type         = ClientMessage;
			event.xclient.window       = drop.source;
			event.xclient.message_type = _message;
			event.xclient.format       = 32;
			std::copy(_data.begin(), _data.end(), event.xclient.data.l);

			const ErrorTrap trap;       // 끌던 프로그램이 사라졌을 수 있음
			XSendEvent(connection.display, drop.source, False, NoEventMask, &event);
		}

		void Finish(bool _accepted)
		{
			Reply(atoms.xdndFinished,
			{
				static_cast<long>(drop.target->handle),
				_accepted ? 1 : 0,
				_accepted ? static_cast<long>(atoms.xdndActionCopy) : 0,
				0, 0,
			});
			drop = {};
		}

		void OnEnter(const Window::Impl* _impl, const XClientMessageEvent& _event)
		{
			drop = {};
			drop.target = _impl;
			drop.source = static_cast<::Window>(_event.data.l[0]);

			// 형식이 세 개 이하면 메시지에 바로 들어 있고, 더 많으면 창의 속성에 적어 둠
			std::vector<long> types(_event.data.l + 2, _event.data.l + 5);
			if ((_event.data.l[1] & 1) != 0)
			{
				const ErrorTrap trap;
				types = ReadLongs(drop.source, atoms.xdndTypeList, XA_ATOM);
			}
			drop.hasFiles = std::find(types.begin(), types.end(), static_cast<long>(atoms.uriList)) != types.end();
		}

		void OnPosition(const XClientMessageEvent& _event)
		{
			// 16비트 두 개로 묶여 옴
			drop.rootX = static_cast<int16_t>((_event.data.l[2] >> 16) & 0xFFFF);
			drop.rootY = static_cast<int16_t>(_event.data.l[2] & 0xFFFF);

			// 답하지 않으면 끄는 쪽이 놓을 수 없는 곳으로 봄
			Reply(atoms.xdndStatus,
			{
				static_cast<long>(drop.target->handle),
				drop.hasFiles ? 1 : 0,
				0, 0,
				drop.hasFiles ? static_cast<long>(atoms.xdndActionCopy) : 0,
			});
		}

		void OnDrop(const XClientMessageEvent& _event)
		{
			if (!drop.hasFiles)
			{
				Finish(false);
				return;
			}

			// 내용은 SelectionNotify가 온 뒤 OnDropData에서 읽음
			drop.waiting = true;
			XConvertSelection(connection.display, atoms.xdndSelection, atoms.uriList, atoms.liminalSelection,
				drop.target->handle, static_cast<Time>(_event.data.l[2]));
		}

		int HexDigit(char _character)
		{
			if (_character >= '0' && _character <= '9')
			{
				return _character - '0';
			}
			if (_character >= 'a' && _character <= 'f')
			{
				return _character - 'a' + 10;
			}
			if (_character >= 'A' && _character <= 'F')
			{
				return _character - 'A' + 10;
			}
			return -1;
		}

		// 한글이나 공백은 %EA%B0%80처럼 바이트마다 %와 16진수 두 자리로 적혀 있음
		std::string DecodePercent(std::string_view _text)
		{
			std::string result;
			for (size_t i = 0; i < _text.size(); ++i)
			{
				if (_text[i] == '%' && i + 2 < _text.size() && HexDigit(_text[i + 1]) >= 0 && HexDigit(_text[i + 2]) >= 0)
				{
					result.push_back(static_cast<char>(HexDigit(_text[i + 1]) * 16 + HexDigit(_text[i + 2])));
					i += 2;
				}
				else
				{
					result.push_back(_text[i]);
				}
			}
			return result;
		}
	}

	void EnableDrop(const Window::Impl* _impl)
	{
		WriteLongs(_impl->handle, atoms.xdndAware, XA_ATOM, { Version });
	}

	void ForgetDrop(const Window::Impl* _impl)
	{
		if (drop.target == _impl)
		{
			drop = {};
		}
	}

	bool HandleDropMessage(const Window::Impl* _impl, const XClientMessageEvent& _event)
	{
		const Atom message = _event.message_type;
		if (message == atoms.xdndEnter)
		{
			OnEnter(_impl, _event);
			return true;
		}
		if (message != atoms.xdndPosition && message != atoms.xdndDrop && message != atoms.xdndLeave)
		{
			return false;
		}

		// Enter를 받지 않은 메시지이거나 이미 끝난 끌기
		if (drop.target != _impl || drop.source != static_cast<::Window>(_event.data.l[0]))
		{
			return true;
		}

		if (message == atoms.xdndPosition)
		{
			OnPosition(_event);
		}
		else if (message == atoms.xdndDrop)
		{
			OnDrop(_event);
		}
		else
		{
			drop = {};
		}
		return true;
	}

	void OnDropData(const Window::Impl* _impl, const XSelectionEvent& _event)
	{
		if (_event.selection != atoms.xdndSelection || drop.target != _impl || !drop.waiting)
		{
			return;
		}

		std::vector<std::string> paths;
		if (_event.property != NoneValue)
		{
			paths = ParseUriList(ReadBytes(_impl->handle, atoms.liminalSelection, atoms.uriList));
			XDeleteProperty(connection.display, _impl->handle, atoms.liminalSelection);
		}

		const bool  accepted = !paths.empty();
		const float x = static_cast<float>(drop.rootX - _impl->contentX) / connection.contentScale;
		const float y = static_cast<float>(drop.rootY - _impl->contentY) / connection.contentScale;
		Finish(accepted);
		Internal::PushFileDrop(_impl->owner, std::move(paths), x, y);
	}

	std::vector<std::string> ParseUriList(std::string_view _text)
	{
		// 한 줄에 하나씩, "file://컴퓨터이름/경로" 형식. 컴퓨터 이름은 보통 비어 있고, #으로 시작하면 주석
		constexpr std::string_view Scheme = "file://";

		std::vector<std::string> paths;
		while (!_text.empty())
		{
			const size_t end = std::min(_text.find_first_of("\r\n"), _text.size());
			std::string_view line = _text.substr(0, end);
			_text.remove_prefix(std::min(end + 1, _text.size()));

			if (!line.starts_with(Scheme))
			{
				continue;
			}
			line.remove_prefix(Scheme.size());

			const size_t root = line.find('/');
			if (root != std::string_view::npos)
			{
				paths.push_back(DecodePercent(line.substr(root)));
			}
		}
		return paths;
	}
}
