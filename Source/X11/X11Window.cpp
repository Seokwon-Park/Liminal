#include "X11/X11Common.h"

#include <algorithm>

namespace Liminal::X11
{
	namespace
	{
		using Platform::WindowState;

		Window::Impl* focusedImpl = nullptr;

		// X의 시각은 32비트 밀리초라 약 49일마다 0으로 돌아가므로 차이로 비교
		bool IsNewer(Time _time, Time _reference)
		{
			return static_cast<int32_t>(static_cast<uint32_t>(_time) - static_cast<uint32_t>(_reference)) > 0;
		}

		// 창 관리자에게 하는 요청은 루트 창으로 보냄
		void SendToWindowManager(const Window::Impl* _impl, Atom _message, const std::array<long, 5>& _data)
		{
			XEvent event{};
			event.xclient.type         = ClientMessage;
			event.xclient.window       = _impl->handle;
			event.xclient.message_type = _message;
			event.xclient.format       = 32;
			std::copy(_data.begin(), _data.end(), event.xclient.data.l);
			XSendEvent(connection.display, connection.root, False, SubstructureNotifyMask | SubstructureRedirectMask, &event);
		}

		std::vector<long> ReadStates(const Window::Impl* _impl)
		{
			return ReadLongs(_impl->handle, atoms.netWmState, XA_ATOM);
		}

		bool Contains(const std::vector<long>& _values, Atom _atom)
		{
			return std::find(_values.begin(), _values.end(), static_cast<long>(_atom)) != _values.end();
		}

		// _second는 없으면 0
		void ChangeStates(const Window::Impl* _impl, bool _enabled, Atom _first, Atom _second)
		{
			const long first  = static_cast<long>(_first);
			const long second = static_cast<long>(_second);

			// 이미 띄운 창은 요청만 할 수 있고, 띄우기 전에는 속성을 직접 적어 둠
			if (_impl->shown)
			{
				constexpr long FromApplication = 1;
				SendToWindowManager(_impl, atoms.netWmState, { _enabled ? 1 : 0, first, second, FromApplication, 0 });
				return;
			}

			std::vector<long> states = ReadStates(_impl);
			for (const long state : { first, second })
			{
				std::erase(states, state);
				if (_enabled && state != 0)
				{
					states.push_back(state);
				}
			}
			WriteLongs(_impl->handle, atoms.netWmState, XA_ATOM, states);
		}

		void UpdateState(Window::Impl* _impl)
		{
			// 숨기면 창 관리자가 상태를 지움. 복원된 것이 아니므로 무시
			const std::vector<long> wmState = ReadLongs(_impl->handle, atoms.wmState, atoms.wmState);
			if (!wmState.empty() && wmState[0] == WithdrawnState)
			{
				return;
			}

			const std::vector<long> states = ReadStates(_impl);
			_impl->fullscreen = Contains(states, atoms.netWmStateFullscreen);

			WindowState state = WindowState::Normal;
			if ((!wmState.empty() && wmState[0] == IconicState) || Contains(states, atoms.netWmStateHidden))
			{
				state = WindowState::Minimized;
			}
			else if (!_impl->fullscreen     // 최대화한 창을 전체 화면으로 바꾸면 두 표시가 모두 남음
				&& Contains(states, atoms.netWmStateMaximizedVert) && Contains(states, atoms.netWmStateMaximizedHorz))
			{
				state = WindowState::Maximized;
			}

			const WindowState previous = _impl->state;
			if (state == previous)
			{
				return;
			}
			_impl->state        = state;
			_impl->remapOnUnmap = false;

			if (state == WindowState::Minimized)
			{
				Internal::PushSimple(_impl->owner, EventType::WindowMinimize);
				return;
			}
			if (previous != WindowState::Normal)
			{
				Internal::PushSimple(_impl->owner, EventType::WindowRestore);
			}
			if (state == WindowState::Maximized)
			{
				Internal::PushSimple(_impl->owner, EventType::WindowMaximize);
			}
		}

		// 화면에서의 위치를 읽고, 바뀌었으면 true
		bool ReadPosition(Window::Impl* _impl)
		{
			// 창 관리자는 창을 테두리 창 안으로 옮겨 넣으므로 이벤트의 좌표는 화면 기준이 아닐 수 있음
			int contentX = 0;
			int contentY = 0;
			::Window child = 0;
			XTranslateCoordinates(connection.display, _impl->handle, connection.root, 0, 0, &contentX, &contentY, &child);

			// 테두리 두께는 창 관리자가 왼쪽, 오른쪽, 위, 아래 순서로 적어 둠
			const std::vector<long> frame = ReadLongs(_impl->handle, atoms.netFrameExtents, XA_CARDINAL);
			const bool hasFrame = frame.size() == 4;
			const int  x = contentX - (hasFrame ? static_cast<int>(frame[0]) : 0);
			const int  y = contentY - (hasFrame ? static_cast<int>(frame[2]) : 0);

			const bool changed = x != _impl->x || y != _impl->y;
			_impl->contentX = contentX;
			_impl->contentY = contentY;
			_impl->x = x;
			_impl->y = y;
			return changed;
		}

		void UpdatePosition(Window::Impl* _impl)
		{
			if (ReadPosition(_impl))
			{
				// 창이 커서를 따라 움직이면 창 안의 좌표는 그대로지만 커서는 실제로 움직인 것
				Internal::ForgetCursor(_impl->owner);
				Internal::PushMove(_impl->owner, _impl->x, _impl->y);
			}
		}

		void OnConfigure(Window::Impl* _impl, const XConfigureEvent& _event)
		{
			const Extent pixels         = { _event.width, _event.height };
			const Extent logical        = ToLogical(pixels);
			const bool   pixelsChanged  = pixels != _impl->pixelSize;
			const bool   logicalChanged = logical != _impl->logicalSize;

			// 이벤트를 받은 와처가 크기를 조회할 수 있으므로 모두 갱신한 뒤에 보냄
			_impl->pixelSize   = pixels;
			_impl->logicalSize = logical;

			if (!_impl->fullscreen && !_impl->fullscreenRequested)
			{
				_impl->normalSize = pixels;
			}
			if (logicalChanged)
			{
				Internal::PushResize(_impl->owner, logical);
			}
			if (pixelsChanged)
			{
				Internal::PushFramebufferResize(_impl->owner, pixels);
			}
			UpdatePosition(_impl);
		}

		void OnClientMessage(const Window::Impl* _impl, const XEvent& _event)
		{
			if (HandleDropMessage(_impl, _event.xclient) || _event.xclient.message_type != atoms.wmProtocols)
			{
				return;
			}

			const Atom protocol = static_cast<Atom>(_event.xclient.data.l[0]);
			if (protocol == atoms.wmDeleteWindow)
			{
				// 닫기 버튼. 이벤트만 보내고 결정은 사용하는 쪽에 맡김
				Internal::PushSimple(_impl->owner, EventType::WindowClose);
			}
			else if (protocol == atoms.netWmPing)
			{
				// 창 관리자가 살아 있는지 물어봄. 그대로 돌려보내지 않으면 "응답 없음"으로 표시됨
				XEvent reply = _event;
				reply.xclient.window = connection.root;
				XSendEvent(connection.display, connection.root, False, SubstructureNotifyMask | SubstructureRedirectMask, &reply);
			}
		}

		// 창을 나갔는지 알림. 버튼을 누른 채 밖으로 끄는 동안에는 뗄 때까지 미룸
		void UpdateHover(Window::Impl* _impl)
		{
			if (_impl->cursorInside == _impl->cursorReported)
			{
				return;
			}

			if (_impl->cursorInside)
			{
				_impl->cursorReported = true;
				Internal::PushSimple(_impl->owner, EventType::MouseEnter);
			}
			else if (!Internal::AnyMouseButtonDown(_impl->owner))
			{
				_impl->cursorReported = false;
				Internal::ForgetCursor(_impl->owner);
				Internal::PushSimple(_impl->owner, EventType::MouseLeave);
			}
		}

		void OnFocusOut(Window::Impl* _impl)
		{
			if (focusedImpl != _impl)
			{
				return;
			}

			_impl->owner->CommitComposition();
			SetInputContextFocus(_impl, false);

			// 누른 채로 포커스를 잃으면 Up이 오지 않으므로 직접 모두 뗌 (Alt+Tab 등)
			Internal::ReleaseAllKeys(_impl->owner);
			Internal::ReleaseAllMouseButtons(_impl->owner);
			UpdateHover(_impl);

			focusedImpl = nullptr;
			UpdateCursorLock();     // 다른 프로그램으로 간 커서를 붙잡고 있으면 안 됨
			Internal::PushSimple(_impl->owner, EventType::WindowBlur);
		}

		void OnFocusIn(Window::Impl* _impl)
		{
			if (focusedImpl == _impl)
			{
				return;
			}

			if (focusedImpl != nullptr)
			{
				OnFocusOut(focusedImpl);
			}
			focusedImpl = _impl;
			SetInputContextFocus(_impl, _impl->owner->IsTextInputActive());
			Internal::PushSimple(_impl->owner, EventType::WindowFocus);
		}

		void OnFocusChange(Window::Impl* _impl, const XFocusChangeEvent& _event)
		{
			// 창 관리자가 단축키나 창 끌기 때문에 키보드를 잠깐 가져감. 포커스는 그대로지만
			// 그동안 뗀 키의 KeyRelease가 오지 않으므로 미리 뗌
			if (_event.mode == NotifyGrab || _event.mode == NotifyUngrab)
			{
				Internal::ReleaseAllKeys(_impl->owner);
				return;
			}

			// 우리 창이 아니라 그 안쪽 창이나 커서 아래의 창에 관한 알림
			if (_event.detail == NotifyInferior || _event.detail == NotifyPointer)
			{
				return;
			}

			if (_event.type == FocusIn)
			{
				OnFocusIn(_impl);
			}
			else
			{
				OnFocusOut(_impl);
			}
		}

		// X의 state는 이벤트 직전의 상태라 방금 누른 수정자 키가 빠져 있음. Win32와 같아지도록 반영
		Modifiers GetKeyModifiers(const Window* _window, const XKeyEvent& _event, Key _key, bool _down)
		{
			struct ModifierKeys
			{
				Key       left;
				Key       right;
				Modifiers mod;
			};
			constexpr ModifierKeys table[] =
			{
				{ Key::LeftShift,   Key::RightShift,   Mod::Shift },
				{ Key::LeftControl, Key::RightControl, Mod::Control },
				{ Key::LeftAlt,     Key::RightAlt,     Mod::Alt },
				{ Key::LeftSuper,   Key::RightSuper,   Mod::Super },
			};

			Modifiers mods = StateToModifiers(_event.state);
			for (const ModifierKeys& keys : table)
			{
				if (_key != keys.left && _key != keys.right)
				{
					continue;
				}

				const Key other = _key == keys.left ? keys.right : keys.left;
				if (_down)
				{
					mods = static_cast<Modifiers>(mods | keys.mod);
				}
				else if (!_window->IsKeyDown(other))
				{
					mods = static_cast<Modifiers>(mods & ~keys.mod);
				}
			}
			return mods;
		}

		void OnKeyPress(Window::Impl* _impl, const XKeyEvent& _event, const KeyData& _data, bool _filtered)
		{
			// 입력기는 받은 키를 일단 모두 가져갔다가, 쓰지 않은 키만 잠시 뒤에 같은 시각으로 돌려보냄
			Time& pressTime = _impl->keyPressTimes[_event.keycode & 0xFF];
			bool& usedByIme = _impl->keyUsedByIme[_event.keycode & 0xFF];
			const bool returned = _event.time != CurrentTime && pressTime != 0 && !IsNewer(_event.time, pressTime);

			if (_filtered)
			{
				// 가져간 키를 정말 쓰는지는 알 수 없음. 조합 중이면 쓴다고 보고 바로 알림
				// 조합 중인지 모르는 방식이면 Backspace가 두 번 처리될 수 있으므로 돌아온 키만 알림
				if (!_impl->tracksPreedit || returned)
				{
					return;
				}
			}
			else if (returned && !usedByIme)
			{
				return;     // 가져갈 때 이미 알렸음
			}

			pressTime = _event.time;
			usedByIme = _filtered && !_impl->preedit.empty();

			KeyData data = _data;
			data.usedByIme = usedByIme;
			Internal::PushKey(_impl->owner, data, true);

			// 돌아오기 전에 이미 뗀 키. KeyRelease는 지나갔으므로 여기서 마저 뗌
			const Time releaseTime = _impl->keyReleaseTimes[_event.keycode & 0xFF];
			if (_event.time != CurrentTime && releaseTime != 0 && IsNewer(releaseTime, _event.time))
			{
				data.usedByIme = false;
				Internal::PushKey(_impl->owner, data, false);
			}
		}

		void OnKeyRelease(Window::Impl* _impl, const XKeyEvent& _event, const KeyData& _data)
		{
			// 입력기가 돌려보낸 것이면 이미 처리했음
			Time& releaseTime = _impl->keyReleaseTimes[_event.keycode & 0xFF];
			if (_event.time != CurrentTime && _event.time == releaseTime)
			{
				return;
			}
			releaseTime = _event.time;
			Internal::PushKey(_impl->owner, _data, false);
		}

		void OnKey(Window::Impl* _impl, XKeyEvent& _event, bool _filtered)
		{
			const bool down = _event.type == KeyPress;

			// keycode 0은 입력기가 확정한 글자를 전하려고 만든 가짜 이벤트. 누른 키가 아님
			if (_event.keycode != 0)
			{
				const Key     key  = KeycodeToKey(_event.keycode);
				const KeyData data = { key, _event.keycode, GetKeyModifiers(_impl->owner, _event, key, down), false, false };
				if (down)
				{
					OnKeyPress(_impl, _event, data, _filtered);
				}
				else
				{
					OnKeyRelease(_impl, _event, data);
				}
			}

			if (down && !_filtered && _impl->owner->IsTextInputActive())
			{
				LookupText(_impl, _event);
			}
		}

		void OnButton(Window::Impl* _impl, const XButtonEvent& _event)
		{
			const bool down = _event.type == ButtonPress;

			// 버튼을 누르고 있는 동안에는 X 서버가 마우스를 잡아 줌. 창 밖으로 끌어도 이벤트가 계속 옴
			const auto push = [&](MouseButton _button)
			{
				// 누른 곳으로 입력란이 바뀌기 전에 조합하던 글자가 원래 입력란에 들어가야 함
				if (down)
				{
					_impl->owner->CommitComposition();
				}
				Internal::PushMouseButton(_impl->owner, _button, StateToModifiers(_event.state), down);
				UpdateHover(_impl);
			};

			// 휠도 버튼으로 옴. 한 칸마다 누름과 뗌이 같이 오므로 누름만 사용
			const auto wheel = [&](float _dx, float _dy)
			{
				if (down)
				{
					Internal::PushWheel(_impl->owner, _dx, _dy, false);
				}
			};

			switch (_event.button)
			{
			case 1: push(MouseButton::Left);   break;
			case 2: push(MouseButton::Middle); break;
			case 3: push(MouseButton::Right);  break;
			case 4: wheel(0.0f, 1.0f);         break;
			case 5: wheel(0.0f, -1.0f);        break;
			case 6: wheel(-1.0f, 0.0f);        break;
			case 7: wheel(1.0f, 0.0f);         break;
			case 8: push(MouseButton::X1);     break;
			case 9: push(MouseButton::X2);     break;
			default: break;
			}
		}

		void MoveCursor(const Window::Impl* _impl, int _x, int _y)
		{
			// Locked에서는 XI_RawMotion으로 이동량만 받음
			if (_impl->owner->GetCursorMode() != CursorMode::Locked)
			{
				Internal::PushMouseMove(_impl->owner,
					static_cast<float>(_x) / connection.contentScale,
					static_cast<float>(_y) / connection.contentScale);
			}
		}

		void OnCrossing(Window::Impl* _impl, const XCrossingEvent& _event)
		{
			_impl->cursorInside = _event.type == EnterNotify;
			UpdateHover(_impl);
			if (_impl->cursorInside)
			{
				MoveCursor(_impl, _event.x, _event.y);
			}
		}

		// 창 관리자는 최소화되었다고 먼저 표시하고 그 뒤에 창을 내림
		// 그 사이에는 창이 아직 떠 있어 XMapWindow가 무시되므로, 창이 내려간 뒤에 한 번 더 요청
		void MapWindow(Window::Impl* _impl)
		{
			_impl->shown        = true;
			_impl->remapOnUnmap = _impl->state == WindowState::Minimized;
			XMapWindow(connection.display, _impl->handle);
		}

		void OnUnmap(Window::Impl* _impl)
		{
			if (_impl->remapOnUnmap)
			{
				_impl->remapOnUnmap = false;
				XMapWindow(connection.display, _impl->handle);
				XFlush(connection.display);
			}
		}

		void OnProperty(Window::Impl* _impl, const XPropertyEvent& _event)
		{
			if (_event.atom == atoms.wmState || _event.atom == atoms.netWmState)
			{
				UpdateState(_impl);
			}
			else if (_event.atom == atoms.netFrameExtents)
			{
				UpdatePosition(_impl);
			}
		}

		void OnRootProperty(const XPropertyEvent& _event)
		{
			if (_event.atom == atoms.resourceManager)
			{
				RefreshContentScale();
			}
			else if (_event.atom == atoms.netWorkarea)
			{
				MarkMonitorsChanged();
			}
		}

		void OnGenericEvent(XGenericEventCookie& _cookie)
		{
			// 내용이 커서 따로 받아 와야 함
			if (_cookie.extension != connection.xinputOpcode || !XGetEventData(connection.display, &_cookie))
			{
				return;
			}
			if (_cookie.evtype == XI_RawMotion)
			{
				OnRawMotion(*static_cast<const XIRawEvent*>(_cookie.data));
			}
			XFreeEventData(connection.display, &_cookie);
		}
	}

	Window::Impl* FindImpl(::Window _window)
	{
		XPointer data = nullptr;
		if (XFindContext(connection.display, _window, connection.implContext, &data) != 0)
		{
			return nullptr;
		}
		return reinterpret_cast<Window::Impl*>(data);
	}

	Window::Impl* GetFocusedImpl()
	{
		return focusedImpl;
	}

	// 창 관리자가 창을 놓거나 크기를 바꿀 때 지키는 조건
	void WriteSizeHints(const Window::Impl* _impl, Extent _pixels)
	{
		XSizeHints* hints = XAllocSizeHints();
		if (hints == nullptr)
		{
			return;
		}

		hints->flags       = PWinGravity;
		hints->win_gravity = _impl->gravity;
		if (_impl->hasPosition)
		{
			hints->flags |= USPosition;     // 사용자가 정한 위치로 취급되어 그대로 따름
		}

		// 제한이 남아 있으면 전체 화면을 거절하는 창 관리자가 있음
		if (!_impl->fullscreenRequested)
		{
			constexpr int32_t MaxWindowSize = 32767;    // X11에서 만들 수 있는 가장 큰 창

			const Extent low  = _impl->resizable ? ToPixels(_impl->minSize) : _pixels;
			const Extent high = _impl->resizable ? ToPixels(_impl->maxSize) : _pixels;
			if (low.width > 0 || low.height > 0)
			{
				hints->flags     |= PMinSize;
				hints->min_width  = std::max(low.width, 1);
				hints->min_height = std::max(low.height, 1);
			}
			if (high.width > 0 || high.height > 0)
			{
				hints->flags     |= PMaxSize;
				hints->max_width  = high.width > 0 ? high.width : MaxWindowSize;
				hints->max_height = high.height > 0 ? high.height : MaxWindowSize;
			}
		}
		XSetWMNormalHints(connection.display, _impl->handle, hints);
		XFree(hints);
	}

	void Dispatch(XEvent& _event)
	{
		// 이 종류에는 창 번호가 들어 있지 않으므로 아래 코드보다 먼저 처리
		if (_event.type == GenericEvent)
		{
			OnGenericEvent(_event.xcookie);
			return;
		}

		Window::Impl* impl = FindImpl(_event.xany.window);

		if (impl != nullptr && (_event.type == KeyPress || _event.type == KeyRelease))
		{
			// 입력기에 먼저 보여 줌. 글자 입력을 껐으면 거치지 않고 바로 처리
			const bool filtered = impl->owner->IsTextInputActive() && XFilterEvent(&_event, NoneValue);
			OnKey(impl, _event.xkey, filtered);
			return;
		}

		// 입력기와 주고받는 메시지는 Xlib이 처리
		if (XFilterEvent(&_event, NoneValue) || HandleMonitorEvent(_event))
		{
			return;
		}

		switch (_event.type)
		{
		case SelectionRequest: OnSelectionRequest(_event.xselectionrequest); return;
		case SelectionClear:   OnSelectionClear(_event.xselectionclear);     return;
		case MappingNotify:    XRefreshKeyboardMapping(&_event.xmapping);    return;   // 키보드 배열이 바뀜
		default: break;
		}

		if (_event.type == PropertyNotify && _event.xproperty.window == connection.root)
		{
			OnRootProperty(_event.xproperty);
			return;
		}

		if (impl == nullptr)
		{
			return;     // 이미 지운 창에 남아 있던 이벤트
		}

		switch (_event.type)
		{
		case ClientMessage:   OnClientMessage(impl, _event);           break;
		case SelectionNotify: OnDropData(impl, _event.xselection);     break;
		case UnmapNotify:     OnUnmap(impl);                           break;
		case ConfigureNotify: OnConfigure(impl, _event.xconfigure);    break;
		case PropertyNotify:  OnProperty(impl, _event.xproperty);      break;
		case FocusIn:
		case FocusOut:        OnFocusChange(impl, _event.xfocus);      break;
		case ButtonPress:
		case ButtonRelease:   OnButton(impl, _event.xbutton);          break;
		case MotionNotify:    MoveCursor(impl, _event.xmotion.x, _event.xmotion.y); break;
		case EnterNotify:
		case LeaveNotify:     OnCrossing(impl, _event.xcrossing);      break;
		default: break;
		}
	}

	namespace
	{
		// _gravity에 따라 좌표의 뜻이 달라짐
		// NorthWestGravity: 바깥 테두리의 왼쪽 위, StaticGravity: 클라이언트 영역의 왼쪽 위
		void MoveWindow(Window::Impl* _impl, int32_t _x, int32_t _y, int _gravity)
		{
			_impl->gravity     = _gravity;
			_impl->hasPosition = true;
			WriteSizeHints(_impl, _impl->pixelSize);
			XMoveWindow(connection.display, _impl->handle, _x, _y);
		}

		void WriteInitialProperties(const Window::Impl* _impl, const WindowDesc& _desc)
		{
			Display* display = connection.display;

			// 닫기 버튼과 응답 확인을 메시지로 받겠다고 등록. 안 하면 창 관리자가 연결을 끊어 버림
			Atom protocols[] = { atoms.wmDeleteWindow, atoms.netWmPing };
			XSetWMProtocols(display, _impl->handle, protocols, static_cast<int>(std::size(protocols)));

			// 작업 표시줄에서 같은 프로그램의 창을 묶는 이름
			std::string className = _desc.title != nullptr && _desc.title[0] != '\0' ? _desc.title : "Liminal";
			XClassHint classHint{};
			classHint.res_name  = className.data();
			classHint.res_class = className.data();
			XSetClassHint(display, _impl->handle, &classHint);

			XWMHints wmHints{};
			wmHints.flags         = StateHint | InputHint;
			wmHints.initial_state = NormalState;
			wmHints.input         = True;       // 키보드 포커스를 받음
			XSetWMHints(display, _impl->handle, &wmHints);

			if (!_desc.decorated)
			{
				// 옛 툴킷 Motif의 힌트지만 지금도 창 관리자들이 "테두리 없음"으로 읽음
				constexpr long HasDecorations = 1 << 1;
				WriteLongs(_impl->handle, atoms.motifWmHints, atoms.motifWmHints, { HasDecorations, 0, 0, 0, 0 });
			}

			const Atom type = _desc.taskbar ? atoms.netWmWindowTypeNormal : atoms.netWmWindowTypeUtility;
			WriteLongs(_impl->handle, atoms.netWmWindowType, XA_ATOM, { static_cast<long>(type) });

			std::vector<long> states;
			if (!_desc.taskbar)
			{
				states.push_back(static_cast<long>(atoms.netWmStateSkipTaskbar));
				states.push_back(static_cast<long>(atoms.netWmStateSkipPager));
			}
			if (_desc.topmost)
			{
				states.push_back(static_cast<long>(atoms.netWmStateAbove));
			}
			WriteLongs(_impl->handle, atoms.netWmState, XA_ATOM, states);

			if (!_desc.focusOnShow)
			{
				// 마지막 입력 시각이 0이면 띄울 때 포커스를 주지 않는 약속
				WriteLongs(_impl->handle, atoms.netWmUserTime, XA_CARDINAL, { 0 });
			}
		}

		// 0이면 기본 visual. 지정한 visual을 찾지 못하면 false
		bool FindVisual(uint32_t _visualId, Visual*& _outVisual, int& _outDepth)
		{
			if (_visualId == 0)
			{
				_outVisual = DefaultVisual(connection.display, connection.screen);
				_outDepth  = DefaultDepth(connection.display, connection.screen);
				return true;
			}

			XVisualInfo wanted{};
			wanted.visualid = _visualId;
			wanted.screen   = connection.screen;
			int count = 0;
			XVisualInfo* info = XGetVisualInfo(connection.display, VisualIDMask | VisualScreenMask, &wanted, &count);
			if (info == nullptr)
			{
				return false;
			}
			_outVisual = info->visual;
			_outDepth  = info->depth;
			XFree(info);
			return true;
		}
	}
}

namespace Liminal::Platform
{
	Window::Impl* CreateWindowImpl(Window* _owner, const WindowDesc& _desc)
	{
		X11::Connection& connection = X11::connection;

		Visual* visual = nullptr;
		int     depth  = 0;
		if (!X11::FindVisual(_desc.x11VisualId, visual, depth))
		{
			return nullptr;
		}

		auto* impl = new Window::Impl();
		impl->owner       = _owner;
		impl->resizable   = _desc.resizable;
		impl->focusOnShow = _desc.focusOnShow;
		impl->systemImeUI = _desc.systemImeUI;
		impl->hasPosition = _desc.x != WindowDesc::DefaultPosition && _desc.y != WindowDesc::DefaultPosition;

		// X 서버는 크기가 0인 창을 만들지 못함
		const Extent requested = X11::ToPixels({ _desc.width, _desc.height });
		impl->pixelSize   = { std::max(requested.width, 1), std::max(requested.height, 1) };
		impl->normalSize  = impl->pixelSize;
		impl->logicalSize = X11::ToLogical(impl->pixelSize);
		impl->colormap    = XCreateColormap(connection.display, connection.root, visual, AllocNone);

		// background_pixmap을 비워 두어 서버가 배경을 칠하지 않게 함. 배경은 렌더러가 그림
		XSetWindowAttributes attributes{};
		attributes.colormap   = impl->colormap;
		attributes.event_mask = KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask
			| EnterWindowMask | LeaveWindowMask | FocusChangeMask | StructureNotifyMask | PropertyChangeMask;

		impl->handle = XCreateWindow(connection.display, connection.root,
			impl->hasPosition ? _desc.x : 0,
			impl->hasPosition ? _desc.y : 0,
			static_cast<unsigned int>(impl->pixelSize.width), static_cast<unsigned int>(impl->pixelSize.height),
			0, depth, InputOutput, visual,
			CWBackPixmap | CWBorderPixel | CWColormap | CWEventMask, &attributes);
		XSaveContext(connection.display, impl->handle, connection.implContext, reinterpret_cast<XPointer>(impl));
		connection.windows.push_back(impl);

		X11::WriteInitialProperties(impl, _desc);
		X11::WriteSizeHints(impl, impl->pixelSize);
		SetWindowTitle(impl, _desc.title);
		SetCursorShape(impl, CursorShape::Arrow);
		X11::CreateInputContext(impl);
		X11::EnableDrop(impl);
		X11::ReadPosition(impl);

		if (_desc.visible)
		{
			ApplyWindowCommand(impl, WindowCommand::Show);
		}
		return impl;
	}

	void DestroyWindowImpl(Window::Impl* _impl)
	{
		if (_impl == nullptr)
		{
			return;
		}

		X11::Connection& connection = X11::connection;
		if (X11::focusedImpl == _impl)
		{
			X11::focusedImpl = nullptr;
		}
		X11::UpdateCursorLock();
		X11::ForgetDrop(_impl);

		if (_impl->inputContext != nullptr)
		{
			XDestroyIC(_impl->inputContext);
		}
		std::erase(connection.windows, _impl);
		XDeleteContext(connection.display, _impl->handle, connection.implContext);
		XDestroyWindow(connection.display, _impl->handle);
		XFreeColormap(connection.display, _impl->colormap);
		XFlush(connection.display);
		delete _impl;
	}

	NativeHandle GetNativeHandle(const Window::Impl* _impl)
	{
		NativeHandle handle{};
		handle.type = NativeHandleType::X11;
		handle.x11  = { X11::connection.display, _impl->handle };
		return handle;
	}

	Extent GetWindowSize(const Window::Impl* _impl)
	{
		return _impl->logicalSize;
	}

	Extent GetFramebufferSize(const Window::Impl* _impl)
	{
		return _impl->pixelSize;
	}

	float GetContentScale(const Window::Impl*)
	{
		return X11::connection.contentScale;
	}

	void SetWindowSize(Window::Impl* _impl, Extent _size)
	{
		SetFramebufferSize(_impl, X11::ToPixels(_size));
	}

	void SetFramebufferSize(Window::Impl* _impl, Extent _size)
	{
		const Extent limited = Internal::ClampSize(_size, X11::ToPixels(_impl->minSize), X11::ToPixels(_impl->maxSize));
		const Extent size    = { std::max(limited.width, 1), std::max(limited.height, 1) };
		X11::WriteSizeHints(_impl, size);       // 크기를 고정한 창은 허용 범위부터 바꿔야 함
		XResizeWindow(X11::connection.display, _impl->handle, static_cast<unsigned int>(size.width), static_cast<unsigned int>(size.height));
		XFlush(X11::connection.display);
	}

	void GetWindowPosition(const Window::Impl* _impl, int32_t& _outX, int32_t& _outY)
	{
		_outX = _impl->x;
		_outY = _impl->y;
	}

	void SetWindowPosition(Window::Impl* _impl, int32_t _x, int32_t _y)
	{
		X11::MoveWindow(_impl, _x, _y, NorthWestGravity);
		XFlush(X11::connection.display);
	}

	void GetContentPosition(const Window::Impl* _impl, int32_t& _outX, int32_t& _outY)
	{
		_outX = _impl->contentX;
		_outY = _impl->contentY;
	}

	void SetContentPosition(Window::Impl* _impl, int32_t _x, int32_t _y)
	{
		X11::MoveWindow(_impl, _x, _y, StaticGravity);
		XFlush(X11::connection.display);
	}

	void SetContentRect(Window::Impl* _impl, int32_t _x, int32_t _y, Extent _size)
	{
		SetFramebufferSize(_impl, _size);
		SetContentPosition(_impl, _x, _y);
	}

	WindowState GetWindowState(const Window::Impl* _impl)
	{
		return _impl->state;
	}

	bool IsWindowFocused(const Window::Impl* _impl)
	{
		return X11::GetFocusedImpl() == _impl;
	}

	void ApplyWindowCommand(Window::Impl* _impl, WindowCommand _command)
	{
		Display* display = X11::connection.display;
		switch (_command)
		{
		case WindowCommand::Show:
			X11::MapWindow(_impl);
			break;

		case WindowCommand::Hide:
			// 최소화된 창도 숨기려면 창 관리자에게 따로 알려야 함. 이 함수가 둘 다 처리
			_impl->shown        = false;
			_impl->remapOnUnmap = false;
			XWithdrawWindow(display, _impl->handle, X11::connection.screen);
			break;

		case WindowCommand::Focus:
			if (X11::HasWindowManager())
			{
				constexpr long FromApplication = 1;
				X11::SendToWindowManager(_impl, X11::atoms.netActiveWindow, { FromApplication, CurrentTime, 0, 0, 0 });
			}
			else
			{
				const X11::ErrorTrap trap;      // 아직 화면에 없는 창이면 오류
				XRaiseWindow(display, _impl->handle);
				XSetInputFocus(display, _impl->handle, RevertToParent, CurrentTime);
			}
			break;

		case WindowCommand::Minimize:
			_impl->remapOnUnmap = false;
			XIconifyWindow(display, _impl->handle, X11::connection.screen);
			break;

		case WindowCommand::Maximize:
		case WindowCommand::Restore:
			// 최소화된 창을 되살릴 때는 최대화 상태를 그대로 둠
			if (_impl->state != WindowState::Minimized || _command == WindowCommand::Maximize)
			{
				X11::ChangeStates(_impl, _command == WindowCommand::Maximize,
					X11::atoms.netWmStateMaximizedVert, X11::atoms.netWmStateMaximizedHorz);
			}
			X11::MapWindow(_impl);
			break;
		}
		XFlush(display);
	}

	void SetSizeLimits(Window::Impl* _impl, Extent _min, Extent _max)
	{
		_impl->minSize = _min;
		_impl->maxSize = _max;
		X11::WriteSizeHints(_impl, _impl->pixelSize);
	}

	void SetWindowFullscreen(Window::Impl* _impl, bool _fullscreen)
	{
		// 원래 위치와 크기는 창 관리자가 기억했다가 되돌림
		_impl->fullscreenRequested = _fullscreen;
		X11::WriteSizeHints(_impl, _impl->normalSize);
		X11::ChangeStates(_impl, _fullscreen, X11::atoms.netWmStateFullscreen, 0);
		if (!_impl->shown)
		{
			_impl->fullscreen = _fullscreen;    // 아직 띄우지 않은 창은 알림이 오지 않음
		}
		XFlush(X11::connection.display);
	}

	bool IsWindowFullscreen(const Window::Impl* _impl)
	{
		return _impl->fullscreen;
	}

	// 아직 지원하지 않음. OS의 제목줄을 그대로 사용
	// TODO: 딸린 창 기능은 아직 Windows에만 있음 (WindowDesc::owner, focusable도 마찬가지)
	void BringWindowToFront(Window::Impl*)
	{
	}

	void SetMousePassthrough(Window::Impl*, bool)
	{
	}

	void SetWindowCloaked(const Window::Impl*, bool)
	{
	}

	bool HasCustomTitleBar(const Window::Impl*)
	{
		return false;
	}

	void SetWindowIcon(Window::Impl* _impl, const IconImage* _images, size_t _count)
	{
		// 너비, 높이, 픽셀(ARGB)을 그림마다 이어 붙인 배열
		std::vector<long> values;
		for (size_t i = 0; i < _count; ++i)
		{
			const IconImage& image = _images[i];
			if (image.width <= 0 || image.height <= 0 || image.pixels == nullptr)
			{
				continue;
			}

			values.push_back(image.width);
			values.push_back(image.height);
			const size_t pixelCount = static_cast<size_t>(image.width) * static_cast<size_t>(image.height);
			for (size_t j = 0; j < pixelCount; ++j)
			{
				const uint8_t* pixel = image.pixels + j * 4;
				const uint32_t argb  = (static_cast<uint32_t>(pixel[3]) << 24) | (static_cast<uint32_t>(pixel[0]) << 16)
					| (static_cast<uint32_t>(pixel[1]) << 8) | pixel[2];
				values.push_back(static_cast<long>(argb));
			}
		}

		if (values.empty())
		{
			XDeleteProperty(X11::connection.display, _impl->handle, X11::atoms.netWmIcon);
		}
		else
		{
			const X11::ErrorTrap trap;      // 그림이 서버의 한도보다 크면 오류. 이때는 아이콘이 바뀌지 않음
			X11::WriteLongs(_impl->handle, X11::atoms.netWmIcon, XA_CARDINAL, values);
		}
		XFlush(X11::connection.display);
	}

	void SetWindowTitle(Window::Impl* _impl, const char* _title)
	{
		const char* title = _title != nullptr ? _title : "";

		// 옛 창 관리자가 읽는 이름과 요즘 창 관리자가 읽는 UTF-8 이름을 모두 적음
		Xutf8SetWMProperties(X11::connection.display, _impl->handle, title, title, nullptr, 0, nullptr, nullptr, nullptr);
		X11::WriteBytes(_impl->handle, X11::atoms.netWmName, X11::atoms.utf8String, title);
		X11::WriteBytes(_impl->handle, X11::atoms.netWmIconName, X11::atoms.utf8String, title);
		XFlush(X11::connection.display);
	}

	void SetWindowOpacity(Window::Impl* _impl, float _opacity)
	{
		// 화면을 합성하는 프로그램(컴포지터)이 읽는 값. 없는 환경에서는 효과 없음
		if (_opacity < 1.0f)
		{
			const auto value = static_cast<uint32_t>(static_cast<double>(_opacity) * 0xFFFFFFFFu + 0.5);
			X11::WriteLongs(_impl->handle, X11::atoms.netWmWindowOpacity, XA_CARDINAL, { static_cast<long>(value) });
		}
		else
		{
			XDeleteProperty(X11::connection.display, _impl->handle, X11::atoms.netWmWindowOpacity);
		}
		XFlush(X11::connection.display);
	}
}
