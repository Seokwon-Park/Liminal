#include "X11/X11Common.h"

// X11의 클립보드는 내용을 보관하지 않고 "주인"인 창만 기억함
// 붙여 넣는 쪽이 요청할 때마다 주인이 직접 보내 주므로, 복사한 프로그램이 꺼지면 내용도 사라짐
namespace Liminal::X11
{
	namespace
	{
		std::string ownedText;      // 주인인 동안 보내 줄 내용

		// 다른 프로그램이 응답하지 않아도 멈춰 있지 않도록 최대 1초만 기다림
		// helper 창으로 온 이벤트만 꺼내므로 나머지 이벤트는 순서대로 남아 있음
		template <typename Predicate>
		bool WaitForHelperEvent(XEvent& _outEvent, Predicate _accept)
		{
			struct Query
			{
				Predicate& accept;
			};
			Query query = { _accept };
			const auto matches = [](Display*, XEvent* _event, XPointer _userData) -> Bool
			{
				return _event->xany.window == connection.helper && reinterpret_cast<Query*>(_userData)->accept(*_event);
			};

			const uint64_t deadline = Platform::GetTimerValue() + Platform::GetTimerFrequency();
			while (!XCheckIfEvent(connection.display, &_outEvent, matches, reinterpret_cast<XPointer>(&query)))
			{
				if (Platform::GetTimerValue() >= deadline)
				{
					return false;
				}
				WaitForData(10);
			}
			return true;
		}

		bool IsNewSelectionData(const XEvent& _event)
		{
			return _event.type == PropertyNotify
				&& _event.xproperty.atom == atoms.liminalSelection
				&& _event.xproperty.state == PropertyNewValue;
		}

		std::string TakeSelectionData()
		{
			std::string bytes = ReadBytes(connection.helper, atoms.liminalSelection, AnyPropertyType);
			XDeleteProperty(connection.display, connection.helper, atoms.liminalSelection);
			return bytes;
		}

		// 큰 내용은 여러 조각으로 나눠 옴. 속성을 지우면 다음 조각을 써 주고, 빈 조각이 오면 끝
		std::string ReceiveInPieces()
		{
			XEvent event;

			// 시작을 알리는 속성 때문에 생긴 이벤트를 조각으로 착각하지 않도록 먼저 비움
			XSync(connection.display, False);
			while (XCheckTypedWindowEvent(connection.display, connection.helper, PropertyNotify, &event))
			{
			}
			XDeleteProperty(connection.display, connection.helper, atoms.liminalSelection);

			std::string text;
			while (WaitForHelperEvent(event, IsNewSelectionData))
			{
				const std::string piece = TakeSelectionData();
				if (piece.empty())
				{
					return text;
				}
				text += piece;
			}
			return {};      // 도중에 끊기면 잘린 글 대신 빈 문자열
		}
	}

	bool InitClipboard()
	{
		// InputOnly: 화면에 그리지 않고 이벤트만 받는 창
		XSetWindowAttributes attributes{};
		attributes.event_mask = PropertyChangeMask;
		connection.helper = XCreateWindow(connection.display, connection.root, 0, 0, 1, 1, 0, 0,
			InputOnly, CopyFromParent, CWEventMask, &attributes);
		return connection.helper != 0;
	}

	void ShutdownClipboard()
	{
		XDestroyWindow(connection.display, connection.helper);
		connection.helper = 0;
		ownedText.clear();
	}

	void OnSelectionRequest(const XSelectionRequestEvent& _event)
	{
		// 요청한 창의 속성에 내용을 써 주고, 다 되었다고 알림
		XEvent reply{};
		reply.xselection.type      = SelectionNotify;
		reply.xselection.requestor = _event.requestor;
		reply.xselection.selection = _event.selection;
		reply.xselection.target    = _event.target;
		reply.xselection.time      = _event.time;
		reply.xselection.property  = NoneValue;     // 줄 수 없다는 뜻

		const Atom property = _event.property != NoneValue ? _event.property : _event.target;

		// 요청한 창이 이미 사라졌거나 내용이 서버의 한도보다 크면 오류가 남
		const ErrorTrap trap;
		if (_event.target == atoms.targets)
		{
			WriteLongs(_event.requestor, property, XA_ATOM,
			{
				static_cast<long>(atoms.targets),
				static_cast<long>(atoms.utf8String),
				static_cast<long>(XA_STRING),
			});
			reply.xselection.property = property;
		}
		else if (_event.target == atoms.utf8String || _event.target == XA_STRING)
		{
			WriteBytes(_event.requestor, property, _event.target, ownedText);
			reply.xselection.property = property;
		}

		if (trap.Failed())
		{
			reply.xselection.property = NoneValue;
		}
		XSendEvent(connection.display, _event.requestor, False, NoEventMask, &reply);
	}

	void OnSelectionClear(const XSelectionClearEvent& _event)
	{
		// 다른 프로그램이 복사해서 주인이 바뀜
		if (_event.selection == atoms.clipboard)
		{
			ownedText.clear();
		}
	}
}

namespace Liminal::Platform
{
	bool SetClipboardText(const char* _text)
	{
		Display* display = X11::connection.display;

		X11::ownedText = _text != nullptr ? _text : "";
		XSetSelectionOwner(display, X11::atoms.clipboard, X11::connection.helper, CurrentTime);
		return XGetSelectionOwner(display, X11::atoms.clipboard) == X11::connection.helper;
	}

	std::string GetClipboardText()
	{
		Display* display = X11::connection.display;

		const ::Window owner = XGetSelectionOwner(display, X11::atoms.clipboard);
		if (owner == X11::connection.helper)
		{
			return X11::ownedText;
		}
		if (owner == 0)
		{
			return {};
		}

		// UTF-8로 바꿔 helper 창의 속성에 써 달라고 요청
		XDeleteProperty(display, X11::connection.helper, X11::atoms.liminalSelection);
		XConvertSelection(display, X11::atoms.clipboard, X11::atoms.utf8String, X11::atoms.liminalSelection,
			X11::connection.helper, CurrentTime);

		XEvent event;
		const auto isReply = [](const XEvent& _event) { return _event.type == SelectionNotify; };
		if (!X11::WaitForHelperEvent(event, isReply) || event.xselection.property == X11::NoneValue)
		{
			return {};
		}

		if (!X11::ReadLongs(X11::connection.helper, X11::atoms.liminalSelection, X11::atoms.incr).empty())
		{
			return X11::ReceiveInPieces();
		}
		return X11::TakeSelectionData();
	}
}
