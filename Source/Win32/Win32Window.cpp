#include "Win32/Win32Common.h"

#include <dwmapi.h>     // DWMWA_CLOAK
#include <windowsx.h>   // GET_X_LPARAM, GET_Y_LPARAM
#include <shellapi.h>   // DragQueryFileW

#include <cassert>
#include <utility>

namespace Liminal::Win32
{
	namespace
	{
		using Platform::WindowState;

		Window::Impl* focusedImpl  = nullptr;
		Window::Impl* capturedImpl = nullptr;   // 버튼을 누르고 있어 마우스를 잡아 둔 창

		Extent ToLogical(Extent _pixels, UINT _dpi)
		{
			return
			{
				MulDiv(_pixels.width, USER_DEFAULT_SCREEN_DPI, static_cast<int>(_dpi)),
				MulDiv(_pixels.height, USER_DEFAULT_SCREEN_DPI, static_cast<int>(_dpi)),
			};
		}

		void OnSize(Window::Impl* _impl, WPARAM _wParam, LPARAM _lParam)
		{
			const Window*     owner    = _impl->owner;
			const WindowState previous = _impl->state;

			if (_wParam == SIZE_MINIMIZED)
			{
				// 최소화하면 0x0이 옴. 스왑체인이 0 크기로 만들어지지 않도록 상태만 알림
				_impl->state = WindowState::Minimized;
				if (previous != WindowState::Minimized)
				{
					Internal::PushSimple(owner, EventType::WindowMinimize);
				}
				return;
			}

			const WindowState state     = _wParam == SIZE_MAXIMIZED ? WindowState::Maximized : WindowState::Normal;
			const Extent      pixels    = { LOWORD(_lParam), HIWORD(_lParam) };
			const Extent      logical   = ToLogical(pixels, _impl->dpi);
			const bool pixelsChanged    = pixels != _impl->pixelSize;
			const bool logicalChanged   = logical != _impl->logicalSize;

			// 이벤트를 받은 와처가 크기나 상태를 조회할 수 있으므로 모두 갱신한 뒤에 보냄
			_impl->state       = state;
			_impl->pixelSize   = pixels;
			_impl->logicalSize = logical;

			if (previous != state && previous != WindowState::Normal)
			{
				Internal::PushSimple(owner, EventType::WindowRestore);
			}
			if (previous != state && state == WindowState::Maximized)
			{
				Internal::PushSimple(owner, EventType::WindowMaximize);
			}
			if (logicalChanged)
			{
				Internal::PushResize(owner, logical);
			}
			if (pixelsChanged)
			{
				Internal::PushFramebufferResize(owner, pixels);
			}
		}

		// 전체 화면인 창을 지금 있는 모니터에 맞춤
		void FitToMonitor(const Window::Impl* _impl)
		{
			MONITORINFO info{};
			info.cbSize = sizeof(info);
			GetMonitorInfoW(MonitorFromWindow(_impl->hwnd, MONITOR_DEFAULTTONEAREST), &info);

			const RECT& rect = info.rcMonitor;
			SetWindowPos(_impl->hwnd, nullptr, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
				SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
		}

		// 최대화한 창이 화면을 빈틈없이 덮으면 자동으로 숨긴 작업 표시줄이 올라오지 못함
		// 작업 표시줄이 숨어 있는 쪽을 조금 비워 둠
		void LeaveRoomForHiddenTaskbar(const RECT& _outer, RECT& _client)
		{
			APPBARDATA data{};
			data.cbSize = sizeof(data);
			if ((SHAppBarMessage(ABM_GETSTATE, &data) & ABS_AUTOHIDE) == 0)
			{
				return;
			}

			MONITORINFO monitor{};
			monitor.cbSize = sizeof(monitor);
			GetMonitorInfoW(MonitorFromRect(&_outer, MONITOR_DEFAULTTONEAREST), &monitor);

			const auto hasTaskbar = [&](UINT _edge)
			{
				data.uEdge = _edge;
				data.rc    = monitor.rcMonitor;
				return SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &data) != 0;
			};

			constexpr LONG Room = 2;    // 픽셀
			if (hasTaskbar(ABE_LEFT))
			{
				_client.left += Room;
			}
			if (hasTaskbar(ABE_TOP))
			{
				_client.top += Room;
			}
			if (hasTaskbar(ABE_RIGHT))
			{
				_client.right -= Room;
			}
			if (hasTaskbar(ABE_BOTTOM))
			{
				_client.bottom -= Room;
			}
		}

		// 제목줄을 직접 그리는 창의 클라이언트 영역을 정함
		LRESULT OnNcCalcSize(const Window::Impl* _impl, WPARAM _wParam, LPARAM _lParam)
		{
			// 바깥 테두리가 들어오고, DefWindowProc이 같은 자리에 클라이언트 영역을 써 넣음
			// _wParam이 TRUE이면 NCCALCSIZE_PARAMS지만 첫 멤버가 이 RECT임
			RECT&         client = *reinterpret_cast<RECT*>(_lParam);
			const RECT    outer  = client;
			const LRESULT result = DefWindowProcW(_impl->hwnd, WM_NCCALCSIZE, _wParam, _lParam);
			if (IsIconic(_impl->hwnd))
			{
				return result;
			}

			// 위쪽만 되돌림. 나머지 테두리까지 없애면 그림자와 크기 조절을 직접 만들어야 함
			client.top = outer.top;
			if (IsZoomed(_impl->hwnd))
			{
				// 최대화한 창은 테두리 두께만큼 화면 밖으로 나가 있음
				client.top += client.left - outer.left;
				LeaveRoomForHiddenTaskbar(outer, client);
			}
			return result;
		}

		LRESULT OnHitTest(const Window::Impl* _impl, WPARAM _wParam, LPARAM _lParam)
		{
			// 왼쪽, 오른쪽, 아래 테두리는 남아 있으므로 OS가 판단
			const HWND    hwnd   = _impl->hwnd;
			const LRESULT result = DefWindowProcW(hwnd, WM_NCHITTEST, _wParam, _lParam);
			if (result != HTCLIENT)
			{
				return result;
			}

			RECT outer{};
			GetWindowRect(hwnd, &outer);
			POINT point = { GET_X_LPARAM(_lParam), GET_Y_LPARAM(_lParam) };
			const LONG fromTop = point.y - outer.top;
			ScreenToClient(hwnd, &point);

			// 위쪽 테두리는 클라이언트 영역이 되었으므로 왼쪽 테두리와 같은 두께만큼 직접 처리
			POINT origin{};
			ClientToScreen(hwnd, &origin);
			const bool resizable = (GetWindowLongW(hwnd, GWL_STYLE) & WS_THICKFRAME) != 0 && !IsZoomed(hwnd);
			if (resizable && fromTop < origin.x - outer.left)
			{
				return HTTOP;
			}

			const float contentScale = Platform::GetContentScale(_impl);
			switch (Internal::HitTest(*_impl->owner,
				static_cast<float>(point.x) / contentScale, static_cast<float>(point.y) / contentScale))
			{
			case WindowArea::Caption:        return HTCAPTION;
			case WindowArea::MaximizeButton: return HTMAXBUTTON;
			default:                         return HTCLIENT;
			}
		}

		void OnGetMinMaxInfo(const Window::Impl* _impl, MINMAXINFO& _info)
		{
			if (_impl->fullscreen)
			{
				return;
			}

			const SIZE low  = GetOuterSize(_impl, _impl->minSize, _impl->dpi);
			const SIZE high = GetOuterSize(_impl, _impl->maxSize, _impl->dpi);
			if (_impl->minSize.width > 0)
			{
				_info.ptMinTrackSize.x = low.cx;
			}
			if (_impl->minSize.height > 0)
			{
				_info.ptMinTrackSize.y = low.cy;
			}
			if (_impl->maxSize.width > 0)
			{
				_info.ptMaxTrackSize.x = high.cx;
			}
			if (_impl->maxSize.height > 0)
			{
				_info.ptMaxTrackSize.y = high.cy;
			}
		}

		void OnDropFiles(const Window::Impl* _impl, HDROP _drop)
		{
			const UINT count = DragQueryFileW(_drop, 0xFFFFFFFF, nullptr, 0);
			std::vector<std::string> paths;
			for (UINT i = 0; i < count; ++i)
			{
				// 길이에는 끝의 L'\0'이 빠져 있지만 버퍼에는 그 자리가 필요함
				const UINT length = DragQueryFileW(_drop, i, nullptr, 0);
				std::wstring path(static_cast<size_t>(length) + 1, L'\0');
				DragQueryFileW(_drop, i, path.data(), length + 1);
				path.resize(length);
				paths.push_back(WideToUtf8(path));
			}

			POINT point{};
			DragQueryPoint(_drop, &point);
			DragFinish(_drop);

			const float contentScale = Platform::GetContentScale(_impl);
			Internal::PushFileDrop(_impl->owner, std::move(paths),
				static_cast<float>(point.x) / contentScale, static_cast<float>(point.y) / contentScale);
		}

		void OnMove(Window::Impl* _impl)
		{
			// 최소화된 창은 (-32000, -32000)으로 옮겨짐
			// 이때 WM_SIZE보다 먼저 오므로 _impl->state가 아니라 OS에 직접 물어봐야 함
			if (IsIconic(_impl->hwnd))
			{
				return;
			}

			// _lParam은 클라이언트 영역의 위치이므로 바깥 테두리를 다시 구함
			RECT rect{};
			GetWindowRect(_impl->hwnd, &rect);
			if (rect.left == _impl->x && rect.top == _impl->y)
			{
				return;
			}

			_impl->x = rect.left;
			_impl->y = rect.top;

			// 창이 커서를 따라 움직이면 창 안의 좌표는 그대로지만 커서는 실제로 움직인 것
			// 같은 자리라고 이동 이벤트를 버리면 떼어 낸 패널을 끌 때 멈칫거림
			Internal::ForgetCursor(_impl->owner);
			Internal::PushMove(_impl->owner, _impl->x, _impl->y);
		}

		void ApplySuggestedRect(const Window::Impl* _impl, Extent _logicalSize, const RECT& _suggested)
		{
			// 위치는 OS가 추천한 값을 따르고, 크기는 논리 크기가 그대로 유지되도록 직접 계산
			// 마우스로 끌 때는 WM_GETDPISCALEDSIZE 덕분에 추천 크기도 같은 값이지만
			// SetPosition으로 옮길 때는 그 메시지가 오지 않아 추천 크기가 몇 픽셀 어긋남
			SIZE size = { _suggested.right - _suggested.left, _suggested.bottom - _suggested.top };
			if (_impl->state == WindowState::Normal)
			{
				size = GetOuterSize(_impl, _logicalSize, _impl->dpi);
			}
			SetWindowPos(_impl->hwnd, nullptr, _suggested.left, _suggested.top, size.cx, size.cy,
				SWP_NOZORDER | SWP_NOACTIVATE);
		}

		void OnDpiChanged(Window::Impl* _impl, UINT _dpi, const RECT& _suggested)
		{
			const Extent logicalSize = _impl->logicalSize;

			// 아래 SetWindowPos 안에서 WM_SIZE가 바로 오므로 새 DPI를 먼저 저장
			_impl->dpi = _dpi;
			Internal::ForgetCursor(_impl->owner);   // 논리 좌표의 기준이 바뀜
			MarkMonitorsChanged();                  // 배율 설정만 바꿔도 이 메시지가 옴
			Internal::PushContentScale(_impl->owner, Platform::GetContentScale(_impl));

			if (_impl->fullscreen)
			{
				FitToMonitor(_impl);
			}
			else if (!_impl->keepPixelSize)
			{
				ApplySuggestedRect(_impl, logicalSize, _suggested);
			}

			// 최대화나 전체 화면에서 배율만 바뀌면 픽셀 크기가 그대로라 WM_SIZE가 오지 않음
			const Extent logical = ToLogical(_impl->pixelSize, _dpi);
			if (_impl->state != WindowState::Minimized && logical != _impl->logicalSize)
			{
				_impl->logicalSize = logical;
				Internal::PushResize(_impl->owner, logical);
			}

			UpdateImePosition(_impl);
		}

		void OnKey(Window::Impl* _impl, WPARAM _wParam, LPARAM _lParam)
		{
			const WORD flags  = HIWORD(_lParam);
			const bool down   = (flags & KF_UP) == 0;
			const bool repeat = down && (flags & KF_REPEAT) != 0;

			// 한글 입력 상태에서 IME가 쓰는 키는 가상 키 코드가 VK_PROCESSKEY로 가려져 옴
			// 스캔코드는 그대로이므로 KeyDown을 보낼 수 있음. 한글 상태에서도 WASD가 동작해야 함
			const bool usedByIme  = _wParam == VK_PROCESSKEY;
			const UINT virtualKey = usedByIme ? ImmGetVirtualKey(_impl->hwnd) : static_cast<UINT>(_wParam);

			// 가상 키 코드(wParam)는 키보드 배열을 따르므로 물리 위치인 스캔코드를 사용
			uint32_t scancode = flags & (KF_EXTENDED | 0xFF);
			if ((scancode & 0xFF) == 0)
			{
				// 매크로 프로그램 등이 스캔코드 없이 보낸 입력
				scancode = VirtualKeyToScancode(virtualKey) | (flags & KF_EXTENDED);
			}

			const KeyData data = { ScancodeToKey(scancode), scancode, GetModifiers(), repeat, usedByIme };

			// PrintScreen은 KeyUp만 오므로 KeyDown을 만들어 줌
			if (virtualKey == VK_SNAPSHOT && !down)
			{
				Internal::PushKey(_impl->owner, data, true);
			}

			Internal::PushKey(_impl->owner, data, down);
		}

		void OnMouseButton(Window::Impl* _impl, MouseButton _button, bool _down)
		{
			// 누른 곳으로 입력란이 바뀌기 전에 조합하던 글자가 원래 입력란에 들어가야 함
			if (_down)
			{
				_impl->owner->CommitComposition();

				// 포커스를 가져가지 않는 창을 누르면 조합은 포커스를 가진 다른 창에서 하고 있음
				if (focusedImpl != nullptr && focusedImpl != _impl)
				{
					focusedImpl->owner->CommitComposition();
				}
			}

			// 첫 버튼을 누를 때 마우스를 잡아 둠. 창 밖으로 끌어도 이벤트가 계속 옴
			if (_down && !Internal::AnyMouseButtonDown(_impl->owner))
			{
				SetCapture(_impl->hwnd);
				capturedImpl = _impl;
			}

			Internal::PushMouseButton(_impl->owner, _button, GetModifiers(), _down);

			if (!_down && !Internal::AnyMouseButtonDown(_impl->owner) && GetCapture() == _impl->hwnd)
			{
				ReleaseCapture();
			}
		}

		// _tracking은 TME_LEAVE. 최대화 버튼처럼 클라이언트가 아닌 곳이면 TME_NONCLIENT도 더함
		void OnMouseMove(Window::Impl* _impl, POINT _point, DWORD _tracking)
		{
			if (_impl->cursorTracking != _tracking)
			{
				// 이 요청을 해 두어야 커서가 나갈 때 WM_MOUSELEAVE나 WM_NCMOUSELEAVE가 한 번 옴
				TRACKMOUSEEVENT track{};
				track.cbSize    = sizeof(track);
				track.dwFlags   = _tracking;
				track.hwndTrack = _impl->hwnd;
				TrackMouseEvent(&track);

				const bool entered = _impl->cursorTracking == 0;
				_impl->cursorTracking = _tracking;
				if (entered)
				{
					Internal::PushSimple(_impl->owner, EventType::MouseEnter);
				}
			}

			// Locked에서는 WM_INPUT으로 이동량만 받음
			if (_impl->owner->GetCursorMode() == CursorMode::Locked)
			{
				return;
			}

			// 메시지의 좌표는 픽셀이므로 논리 좌표로 변환
			const float contentScale = Platform::GetContentScale(_impl);
			Internal::PushMouseMove(_impl->owner,
				static_cast<float>(_point.x) / contentScale,
				static_cast<float>(_point.y) / contentScale);
		}

		void OnMouseLeave(Window::Impl* _impl, DWORD _tracking)
		{
			// 제목줄과 최대화 버튼을 오가면 떠난 쪽의 메시지가 늦게 올 수 있음
			if (_impl->cursorTracking != _tracking)
			{
				return;
			}

			_impl->cursorTracking = 0;
			Internal::ForgetCursor(_impl->owner);
			Internal::PushSimple(_impl->owner, EventType::MouseLeave);
		}

		// 포커스를 가져가지 않는 창을 눌렀음. 다른 프로그램을 쓰던 중이면 키보드가 돌아와야 할 owner를 앞으로 가져옴
		void ActivateOwner(HWND _hwnd)
		{
			const HWND owner = GetWindow(_hwnd, GW_OWNER);
			if (owner != nullptr && owner != GetForegroundWindow() && IsWindowEnabled(owner))
			{
				SetForegroundWindow(owner);
			}
		}

		// _hwnd에 딸린 Liminal 창이 남아 있는지. IME가 만드는 창도 딸린 창이므로 클래스를 확인
		[[maybe_unused]] bool OwnsWindows(HWND _hwnd)
		{
			struct Search
			{
				HWND owner;
				bool found;
			};
			Search search = { _hwnd, false };
			EnumThreadWindows(GetCurrentThreadId(), [](HWND _candidate, LPARAM _data) -> BOOL
			{
				auto& target = *reinterpret_cast<Search*>(_data);
				target.found = GetWindow(_candidate, GW_OWNER) == target.owner
					&& GetClassWord(_candidate, GCW_ATOM) == GetClassWord(target.owner, GCW_ATOM);
				return !target.found;
			}, reinterpret_cast<LPARAM>(&search));
			return search.found;
		}

		// 제목줄을 오른쪽 버튼으로 눌렀을 때 뜨는 창 메뉴 (이동, 크기 조정, 닫기)
		void ShowWindowMenu(const Window::Impl* _impl, POINT _screen)
		{
			const HWND  hwnd  = _impl->hwnd;
			const HMENU menu  = GetSystemMenu(hwnd, FALSE);
			const LONG  style = GetWindowLongW(hwnd, GWL_STYLE);
			const bool  zoomed = IsZoomed(hwnd) != FALSE;

			// 지금 할 수 없는 항목은 흐리게 표시
			const auto enable = [menu](UINT _command, bool _enabled)
			{
				EnableMenuItem(menu, _command, static_cast<UINT>(MF_BYCOMMAND | (_enabled ? MF_ENABLED : MF_GRAYED)));
			};
			enable(SC_RESTORE,  zoomed);
			enable(SC_MOVE,     !zoomed);
			enable(SC_SIZE,     !zoomed && (style & WS_THICKFRAME) != 0);
			enable(SC_MINIMIZE, (style & WS_MINIMIZEBOX) != 0);
			enable(SC_MAXIMIZE, !zoomed && (style & WS_MAXIMIZEBOX) != 0);

			const BOOL command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, _screen.x, _screen.y, 0, hwnd, nullptr);
			if (command != 0)
			{
				PostMessageW(hwnd, WM_SYSCOMMAND, static_cast<WPARAM>(command), 0);
			}
		}

		// 직접 그린 최대화 버튼은 OS에게는 클라이언트 영역이 아님
		// 사용하는 쪽에서 다른 버튼과 똑같이 다룰 수 있도록 보통 마우스 이벤트로 바꿈
		bool HandleTitleBarMouse(Window::Impl* _impl, UINT _message, WPARAM _wParam, LPARAM _lParam)
		{
			constexpr DWORD Tracking = TME_LEAVE | TME_NONCLIENT;
			if (_message == WM_NCMOUSELEAVE)
			{
				OnMouseLeave(_impl, Tracking);
				return false;
			}

			// 제목줄을 직접 그리는 창에서는 DefWindowProc이 창 메뉴를 열어 주지 않음
			// 누름을 넘기면 뗄 때까지 돌아오지 않고 WM_NCRBUTTONUP도 오지 않으므로 함께 막음
			if (_wParam == HTCAPTION && (_message == WM_NCRBUTTONDOWN || _message == WM_NCRBUTTONDBLCLK))
			{
				return true;
			}
			if (_wParam == HTCAPTION && _message == WM_NCRBUTTONUP)
			{
				ShowWindowMenu(_impl, { GET_X_LPARAM(_lParam), GET_Y_LPARAM(_lParam) });
				return true;
			}

			if (_message != WM_NCMOUSEMOVE && _message != WM_NCLBUTTONDOWN && _message != WM_NCLBUTTONDBLCLK)
			{
				return false;
			}
			if (_wParam != HTMAXBUTTON)
			{
				OnMouseLeave(_impl, Tracking);      // 버튼에서 제목줄로 옮겨 감
				return false;
			}

			if (_message == WM_NCMOUSEMOVE)
			{
				POINT point = { GET_X_LPARAM(_lParam), GET_Y_LPARAM(_lParam) };
				ScreenToClient(_impl->hwnd, &point);
				OnMouseMove(_impl, point, Tracking);
			}
			else
			{
				// 마우스를 잡아 두므로 떼는 것은 WM_LBUTTONUP으로 옴
				OnMouseButton(_impl, MouseButton::Left, true);
			}
			return true;
		}

		float GetWheelSteps(WPARAM _wParam)
		{
			return static_cast<float>(GET_WHEEL_DELTA_WPARAM(_wParam)) / static_cast<float>(WHEEL_DELTA);
		}

		MouseButton GetXButton(WPARAM _wParam)
		{
			return GET_XBUTTON_WPARAM(_wParam) == XBUTTON1 ? MouseButton::X1 : MouseButton::X2;
		}
	}

	Extent ToPixels(Extent _logical, UINT _dpi)
	{
		return
		{
			MulDiv(_logical.width, static_cast<int>(_dpi), USER_DEFAULT_SCREEN_DPI),
			MulDiv(_logical.height, static_cast<int>(_dpi), USER_DEFAULT_SCREEN_DPI),
		};
	}

	RECT GetOuterRect(const Window::Impl* _impl, const RECT& _client, UINT _dpi)
	{
		RECT rect = _client;
		AdjustWindowRectExForDpi(&rect,
			static_cast<DWORD>(GetWindowLongW(_impl->hwnd, GWL_STYLE)), FALSE,
			static_cast<DWORD>(GetWindowLongW(_impl->hwnd, GWL_EXSTYLE)), _dpi);
		if (_impl->customTitleBar)
		{
			rect.top = _client.top;     // OnNcCalcSize와 짝
		}
		return rect;
	}

	// 클라이언트 영역이 _logicalSize가 되는 바깥 크기(픽셀)
	SIZE GetOuterSize(const Window::Impl* _impl, Extent _logicalSize, UINT _dpi)
	{
		const Extent pixels = ToPixels(_logicalSize, _dpi);
		const RECT   rect   = GetOuterRect(_impl, { 0, 0, pixels.width, pixels.height }, _dpi);
		return { rect.right - rect.left, rect.bottom - rect.top };
	}

	// 이벤트를 보내지 않고 현재 크기와 위치를 읽어 둠
	void ReadGeometry(Window::Impl* _impl)
	{
		RECT client{};
		GetClientRect(_impl->hwnd, &client);
		_impl->pixelSize   = { client.right, client.bottom };
		_impl->logicalSize = ToLogical(_impl->pixelSize, _impl->dpi);

		RECT outer{};
		GetWindowRect(_impl->hwnd, &outer);
		_impl->x = outer.left;
		_impl->y = outer.top;
	}

	Window::Impl* GetFocusedImpl()
	{
		return focusedImpl;
	}

	LRESULT CALLBACK WindowProc(HWND _hwnd, UINT _message, WPARAM _wParam, LPARAM _lParam)
	{
		// CreateWindowExW의 마지막 인자(impl)가 여기로 들어옴. 이후 메시지에서 꺼낼 수 있게 HWND에 저장
		if (_message == WM_NCCREATE)
		{
			const auto* createStruct = reinterpret_cast<const CREATESTRUCTW*>(_lParam);
			auto* newImpl = static_cast<Window::Impl*>(createStruct->lpCreateParams);
			newImpl->hwnd = _hwnd;
			SetWindowLongPtrW(_hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(newImpl));
			return DefWindowProcW(_hwnd, _message, _wParam, _lParam);
		}

		auto* impl = reinterpret_cast<Window::Impl*>(GetWindowLongPtrW(_hwnd, GWLP_USERDATA));
		if (impl == nullptr)
		{
			// WM_NCCREATE보다 먼저 오는 메시지(WM_GETMINMAXINFO)이거나 창을 파괴하는 중
			return DefWindowProcW(_hwnd, _message, _wParam, _lParam);
		}

		if (impl->customTitleBar && _message == WM_NCCALCSIZE)
		{
			return OnNcCalcSize(impl, _wParam, _lParam);
		}
		if (impl->creating)
		{
			return DefWindowProcW(_hwnd, _message, _wParam, _lParam);
		}
		if (impl->mousePassthrough && _message == WM_NCHITTEST)
		{
			return HTTRANSPARENT;
		}
		if (impl->customTitleBar && _message == WM_NCHITTEST)
		{
			return OnHitTest(impl, _wParam, _lParam);
		}
		if (impl->customTitleBar && HandleTitleBarMouse(impl, _message, _wParam, _lParam))
		{
			return 0;
		}

		if (HandleImeMessage(impl, _message, _lParam))
		{
			return 0;
		}

		switch (_message)
		{
		case WM_CLOSE:
			// DefWindowProc에 넘기면 창이 바로 파괴됨. 이벤트만 보내고 결정은 사용하는 쪽에 맡김
			Internal::PushSimple(impl->owner, EventType::WindowClose);
			return 0;

		case WM_SIZE:
			OnSize(impl, _wParam, _lParam);
			return 0;

		case WM_MOVE:
			OnMove(impl);
			return 0;

		case WM_GETMINMAXINFO:
			OnGetMinMaxInfo(impl, *reinterpret_cast<MINMAXINFO*>(_lParam));
			return 0;

		case WM_DROPFILES:
			OnDropFiles(impl, reinterpret_cast<HDROP>(_wParam));
			return 0;

		case WM_GETDPISCALEDSIZE:
			// 배율이 다른 모니터로 끌어 갈 때 새 바깥 크기를 물어봄
			// 기본 동작은 바깥 크기를 배율대로 늘리는데, 테두리 두께는 배율에 정확히 비례하지 않아
			// 모니터를 오갈 때마다 창 크기가 조금씩 어긋남
			if (impl->state != WindowState::Normal || impl->fullscreen)
			{
				break;
			}
			*reinterpret_cast<SIZE*>(_lParam) = GetOuterSize(impl, impl->logicalSize, static_cast<UINT>(_wParam));
			return TRUE;

		case WM_DPICHANGED:
			OnDpiChanged(impl, HIWORD(_wParam), *reinterpret_cast<const RECT*>(_lParam));
			return 0;

		case WM_MOUSEACTIVATE:
			if (impl->focusable)
			{
				break;
			}
			ActivateOwner(_hwnd);
			return MA_NOACTIVATE;

		case WM_SETFOCUS:
			focusedImpl = impl;
			Internal::PushSimple(impl->owner, EventType::WindowFocus);
			return 0;

		case WM_KILLFOCUS:
			impl->owner->CommitComposition();

			// 누른 채로 포커스를 잃으면 Up이 오지 않으므로 직접 모두 뗌 (Alt+Tab 등)
			Internal::ReleaseAllKeys(impl->owner);
			Internal::ReleaseAllMouseButtons(impl->owner);
			if (GetCapture() == _hwnd)
			{
				ReleaseCapture();
			}
			else if (capturedImpl != nullptr && !capturedImpl->focusable)
			{
				// 포커스가 없던 창은 WM_KILLFOCUS를 받지 못하므로 여기서 놓음. WM_CAPTURECHANGED로 이어짐
				ReleaseCapture();
			}
			if (focusedImpl == impl)
			{
				focusedImpl = nullptr;
			}
			UpdateCursorLock();     // 다른 프로그램으로 간 커서를 붙잡고 있으면 안 됨
			Internal::PushSimple(impl->owner, EventType::WindowBlur);
			return 0;

		case WM_ENTERMENULOOP:
			// 제목줄 메뉴가 열려 있는 동안에는 메뉴가 키를 모두 가져감
			Internal::ReleaseAllKeys(impl->owner);
			break;

		case WM_ERASEBKGND:
			// 배경은 렌더러가 그림. OS가 지우면 크기를 바꿀 때 깜빡임
			return 1;

		case WM_DISPLAYCHANGE:
			MarkMonitorsChanged();
			if (impl->fullscreen && impl->state != WindowState::Minimized)
			{
				FitToMonitor(impl);     // 해상도가 바뀌어도 화면을 채워야 함
			}
			break;

		case WM_SETTINGCHANGE:
			if (_wParam == SPI_SETWORKAREA)
			{
				MarkMonitorsChanged();
			}
			break;

		case WM_SETCURSOR:
			// 커서가 움직일 때마다 어떤 모양으로 할지 물어봄
			// 테두리 위에서는 크기 조절 화살표가 나와야 하므로 DefWindowProc에 맡김
			if (LOWORD(_lParam) == HTCLIENT)
			{
				ApplyCursor(impl);
				return TRUE;
			}
			break;

		case WM_INPUT:
			OnRawInput(impl, _lParam);
			break;      // DefWindowProc이 입력 버퍼를 정리함

		// 키보드. SYS 계열은 Alt를 누른 상태이거나 F10
		case WM_KEYDOWN:
		case WM_SYSKEYDOWN:
		case WM_KEYUP:
		case WM_SYSKEYUP:
			OnKey(impl, _wParam, _lParam);
			break;      // DefWindowProc으로 넘겨야 Alt+F4가 동작

		// 글자. 한글 확정 글자는 HandleImeMessage에서 처리
		case WM_CHAR:
			PushUtf16(impl, static_cast<wchar_t>(_wParam));
			return 0;

		case WM_SYSCHAR:
			// Alt+글자. DefWindowProc에 넘기면 메뉴 단축키를 찾다가 실패음이 남
			return 0;

		case WM_UNICHAR:
			// 일부 입력기가 코드포인트를 직접 보냄. UNICODE_NOCHAR는 지원하는지 묻는 것
			if (_wParam == UNICODE_NOCHAR)
			{
				return TRUE;
			}
			Internal::PushText(impl->owner, static_cast<char32_t>(_wParam));
			return 0;

		case WM_SYSCOMMAND:
			// Alt나 F10만 눌렀다 떼면 메뉴 모드로 들어가 다음 키를 삼키므로 막음
			// Alt+Space(창 메뉴)도 함께 막힘. 하위 4비트는 OS가 내부적으로 사용
			if ((_wParam & 0xFFF0) == SC_KEYMENU)
			{
				return 0;
			}
			break;

		// 마우스
		case WM_LBUTTONDOWN: OnMouseButton(impl, MouseButton::Left, true);    return 0;
		case WM_LBUTTONUP:   OnMouseButton(impl, MouseButton::Left, false);   return 0;
		case WM_RBUTTONDOWN: OnMouseButton(impl, MouseButton::Right, true);   return 0;
		case WM_RBUTTONUP:   OnMouseButton(impl, MouseButton::Right, false);  return 0;
		case WM_MBUTTONDOWN: OnMouseButton(impl, MouseButton::Middle, true);  return 0;
		case WM_MBUTTONUP:   OnMouseButton(impl, MouseButton::Middle, false); return 0;

		// X 버튼은 처리했으면 TRUE를 반환하는 것이 규칙
		case WM_XBUTTONDOWN: OnMouseButton(impl, GetXButton(_wParam), true);  return TRUE;
		case WM_XBUTTONUP:   OnMouseButton(impl, GetXButton(_wParam), false); return TRUE;

		case WM_CAPTURECHANGED:
			// 다른 창이 마우스를 가져가면 Up이 오지 않으므로 직접 뗌
			if (reinterpret_cast<HWND>(_lParam) != _hwnd)
			{
				if (capturedImpl == impl)
				{
					capturedImpl = nullptr;
				}
				Internal::ReleaseAllMouseButtons(impl->owner);
			}
			return 0;

		case WM_MOUSEMOVE:
			// 창 밖으로 끄는 동안 좌표가 음수일 수 있으므로 LOWORD를 쓰면 안 됨
			OnMouseMove(impl, { GET_X_LPARAM(_lParam), GET_Y_LPARAM(_lParam) }, TME_LEAVE);
			return 0;

		case WM_MOUSELEAVE:
			OnMouseLeave(impl, TME_LEAVE);
			return 0;

		case WM_MOUSEWHEEL:
			Internal::PushWheel(impl->owner, 0.0f, GetWheelSteps(_wParam), false);
			return 0;

		case WM_MOUSEHWHEEL:
			Internal::PushWheel(impl->owner, GetWheelSteps(_wParam), 0.0f, false);
			return 0;
		}

		return DefWindowProcW(_hwnd, _message, _wParam, _lParam);
	}

	// 파괴 중에 오는 메시지와 보정 코드가 곧 지워질 impl을 건드리지 않도록 떼어 냄
	void DetachImpl(Window::Impl* _impl)
	{
		SetWindowLongPtrW(_impl->hwnd, GWLP_USERDATA, 0);
		if (focusedImpl == _impl)
		{
			focusedImpl = nullptr;
		}
		if (capturedImpl == _impl)
		{
			capturedImpl = nullptr;
		}
		UpdateCursorLock();
	}
}

namespace Liminal::Platform
{
	Window::Impl* CreateWindowImpl(Window* _owner, const WindowDesc& _desc)
	{
		DWORD style = _desc.decorated ? WS_OVERLAPPEDWINDOW : WS_POPUP;
		if (_desc.decorated && !_desc.resizable)
		{
			style &= ~static_cast<DWORD>(WS_THICKFRAME | WS_MAXIMIZEBOX);
		}

		// WS_EX_TOOLWINDOW: 작업 표시줄과 Alt+Tab에 나타나지 않음
		DWORD exStyle = _desc.taskbar ? WS_EX_APPWINDOW : WS_EX_TOOLWINDOW;
		if (_desc.topmost)
		{
			exStyle |= WS_EX_TOPMOST;
		}
		if (!_desc.focusable)
		{
			exStyle |= WS_EX_NOACTIVATE;    // 앞의 창이 닫힐 때 OS가 이 창으로 포커스를 넘기지 않음
		}

		const std::wstring title = Win32::Utf8ToWide(_desc.title);

		auto* impl  = new Window::Impl();
		impl->owner = _owner;
		impl->systemImeUI = _desc.systemImeUI;
		impl->focusOnShow = _desc.focusOnShow && _desc.focusable;
		impl->focusable   = _desc.focusable;
		impl->customTitleBar = _desc.customTitleBar && _desc.decorated;
		impl->cursor      = LoadCursorW(nullptr, IDC_ARROW);

		const HWND owner = _desc.owner != nullptr ? static_cast<HWND>(_desc.owner->GetNativeHandle().win32.hwnd) : nullptr;
		const bool hasPosition = _desc.x != WindowDesc::DefaultPosition && _desc.y != WindowDesc::DefaultPosition;

		const HWND hwnd = CreateWindowExW(
			exStyle, Win32::WindowClassName, title.c_str(), style,
			hasPosition ? _desc.x : CW_USEDEFAULT,
			hasPosition ? _desc.y : CW_USEDEFAULT,
			0, 0,       // 크기는 아래에서 정함
			owner, nullptr, GetModuleHandleW(nullptr),
			impl);      // WM_NCCREATE의 lpCreateParams로 전달됨

		if (hwnd == nullptr)
		{
			delete impl;
			return nullptr;
		}

		// 어느 모니터에 놓이는지는 만든 뒤에 알 수 있으므로 그 모니터의 배율로 크기를 정함
		// 두 모니터에 걸치면 크기를 바꾼 뒤에 배율이 달라질 수 있어 한 번 더 확인
		for (int i = 0; i < 2; ++i)
		{
			const UINT dpi   = GetDpiForWindow(hwnd);
			const SIZE outer = Win32::GetOuterSize(impl, { _desc.width, _desc.height }, dpi);
			SetWindowPos(hwnd, nullptr, 0, 0, outer.cx, outer.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
			if (GetDpiForWindow(hwnd) == dpi)
			{
				break;
			}
		}
		impl->dpi      = GetDpiForWindow(hwnd);
		impl->creating = false;
		Win32::ReadGeometry(impl);
		DragAcceptFiles(hwnd, TRUE);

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

		// OS가 딸린 창까지 함께 파괴하므로 그 Window 객체는 없는 창을 가리키게 됨
		assert(!Win32::OwnsWindows(_impl->hwnd) && "owner보다 딸린 창을 먼저 Destroy해야 함");

		Win32::DetachImpl(_impl);
		DestroyWindow(_impl->hwnd);
		Win32::DestroyIcons(_impl);
		delete _impl;
	}

	NativeHandle GetNativeHandle(const Window::Impl* _impl)
	{
		NativeHandle handle{};
		handle.type  = NativeHandleType::Win32;
		handle.win32 = { _impl->hwnd, GetModuleHandleW(nullptr) };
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

	float GetContentScale(const Window::Impl* _impl)
	{
		return static_cast<float>(_impl->dpi) / static_cast<float>(USER_DEFAULT_SCREEN_DPI);
	}

	void SetWindowSize(Window::Impl* _impl, Extent _size)
	{
		SetFramebufferSize(_impl, Win32::ToPixels(_size, _impl->dpi));
	}

	void SetFramebufferSize(Window::Impl* _impl, Extent _size)
	{
		const Extent size = Internal::ClampSize(_size,
			Win32::ToPixels(_impl->minSize, _impl->dpi), Win32::ToPixels(_impl->maxSize, _impl->dpi));
		const RECT outer = Win32::GetOuterRect(_impl, { 0, 0, size.width, size.height }, _impl->dpi);
		SetWindowPos(_impl->hwnd, nullptr, 0, 0, outer.right - outer.left, outer.bottom - outer.top,
			SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	void GetWindowPosition(const Window::Impl* _impl, int32_t& _outX, int32_t& _outY)
	{
		_outX = _impl->x;
		_outY = _impl->y;
	}

	void SetWindowPosition(Window::Impl* _impl, int32_t _x, int32_t _y)
	{
		SetWindowPos(_impl->hwnd, nullptr, _x, _y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	void GetContentPosition(const Window::Impl* _impl, int32_t& _outX, int32_t& _outY)
	{
		POINT origin{};
		ClientToScreen(_impl->hwnd, &origin);
		_outX = origin.x;
		_outY = origin.y;
	}

	void SetContentPosition(Window::Impl* _impl, int32_t _x, int32_t _y)
	{
		const RECT outer = Win32::GetOuterRect(_impl, { _x, _y, _x, _y }, _impl->dpi);
		SetWindowPosition(_impl, outer.left, outer.top);
	}

	void SetContentRect(Window::Impl* _impl, int32_t _x, int32_t _y, Extent _size)
	{
		// 배율이 다른 모니터로 옮기면 SetWindowPos 안에서 WM_DPICHANGED가 옴
		// 테두리 두께와 크기 제한도 배율을 따르므로 그때는 새 배율로 한 번 더 맞춤
		_impl->keepPixelSize = true;
		for (UINT dpi = 0, tries = 0; dpi != _impl->dpi && tries < 2; ++tries)
		{
			dpi = _impl->dpi;
			const Extent size = Internal::ClampSize(_size, Win32::ToPixels(_impl->minSize, dpi), Win32::ToPixels(_impl->maxSize, dpi));
			const RECT outer = Win32::GetOuterRect(_impl, { _x, _y, _x + size.width, _y + size.height }, dpi);
			SetWindowPos(_impl->hwnd, nullptr, outer.left, outer.top, outer.right - outer.left, outer.bottom - outer.top,
				SWP_NOZORDER | SWP_NOACTIVATE);
		}
		_impl->keepPixelSize = false;
	}

	bool DesktopUsesPixels()
	{
		return true;
	}

	WindowState GetWindowState(const Window::Impl* _impl)
	{
		// 다른 프로그램이 최소화하면(Win+D 등) WM_SIZE가 오기 전에 창이 먼저 화면 밖으로 옮겨짐
		// 되살릴 때는 반대로 위치가 늦게 돌아오므로 state도 함께 봐야 함
		return IsIconic(_impl->hwnd) ? WindowState::Minimized : _impl->state;
	}

	bool IsWindowFocused(const Window::Impl* _impl)
	{
		return Win32::GetFocusedImpl() == _impl;
	}

	void ApplyWindowCommand(Window::Impl* _impl, WindowCommand _command)
	{
		switch (_command)
		{
		case WindowCommand::Show:     ShowWindow(_impl->hwnd, _impl->focusOnShow ? SW_SHOW : SW_SHOWNA); break;
		case WindowCommand::Hide:     ShowWindow(_impl->hwnd, SW_HIDE);     break;
		case WindowCommand::Focus:
			if (_impl->focusable)
			{
				SetForegroundWindow(_impl->hwnd);
			}
			break;
		case WindowCommand::Minimize: ShowWindow(_impl->hwnd, SW_MINIMIZE); break;
		case WindowCommand::Maximize: ShowWindow(_impl->hwnd, SW_MAXIMIZE); break;
		case WindowCommand::Restore:  ShowWindow(_impl->hwnd, SW_RESTORE);  break;
		}
	}

	void SetSizeLimits(Window::Impl* _impl, Extent _min, Extent _max)
	{
		_impl->minSize = _min;
		_impl->maxSize = _max;
	}

	void SetWindowFullscreen(Window::Impl* _impl, bool _fullscreen)
	{
		if (_impl->fullscreen == _fullscreen)
		{
			return;
		}

		const HWND hwnd = _impl->hwnd;
		if (_fullscreen)
		{
			_impl->savedStyle = static_cast<DWORD>(GetWindowLongW(hwnd, GWL_STYLE));
			_impl->savedSize  = _impl->logicalSize;
			_impl->savedPlacement.length = sizeof(WINDOWPLACEMENT);
			GetWindowPlacement(hwnd, &_impl->savedPlacement);
			GetWindowRect(hwnd, &_impl->savedRect);

			// 최대화 표시도 함께 뗌. 남아 있으면 OS가 최대화된 창으로 다룸
			const DWORD style = (_impl->savedStyle & ~static_cast<DWORD>(WS_OVERLAPPEDWINDOW | WS_MAXIMIZE)) | WS_POPUP;
			_impl->fullscreen = true;
			SetWindowLongW(hwnd, GWL_STYLE, static_cast<LONG>(style));
			Win32::FitToMonitor(_impl);
			return;
		}

		// 전체 화면인 동안 창을 숨기거나 띄웠을 수 있으므로 보이는지는 지금 상태를 따름
		const DWORD visible = static_cast<DWORD>(GetWindowLongW(hwnd, GWL_STYLE)) & WS_VISIBLE;
		const bool  wasMaximized = (_impl->savedStyle & WS_MAXIMIZE) != 0;
		const DWORD style = (_impl->savedStyle & ~static_cast<DWORD>(WS_MAXIMIZE | WS_VISIBLE)) | visible;
		const RECT& rect  = wasMaximized ? _impl->savedPlacement.rcNormalPosition : _impl->savedRect;

		_impl->fullscreen = false;
		SetWindowLongW(hwnd, GWL_STYLE, static_cast<LONG>(style));
		if (wasMaximized && visible != 0)
		{
			SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
				SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
			SetWindowPlacement(hwnd, &_impl->savedPlacement);
			return;
		}

		SetWindowPos(hwnd, nullptr, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
			SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

		// 전체 화면인 동안 배율이 다른 모니터로 옮겨졌으면 저장한 픽셀 크기가 맞지 않음
		if (!wasMaximized && _impl->logicalSize != _impl->savedSize)
		{
			SetWindowSize(_impl, _impl->savedSize);
		}
	}

	bool IsWindowFullscreen(const Window::Impl* _impl)
	{
		return _impl->fullscreen;
	}

	bool HasCustomTitleBar(const Window::Impl* _impl)
	{
		return _impl->customTitleBar;
	}

	void SetWindowTitle(Window::Impl* _impl, const char* _title)
	{
		SetWindowTextW(_impl->hwnd, Win32::Utf8ToWide(_title).c_str());
	}

	void SetWindowOpacity(Window::Impl* _impl, float _opacity)
	{
		// 완전히 불투명하면 WS_EX_LAYERED를 끔. 켜 두면 합성 비용이 더 듦
		const LONG style   = GetWindowLongW(_impl->hwnd, GWL_EXSTYLE);
		const bool layered = _opacity < 1.0f;
		SetWindowLongW(_impl->hwnd, GWL_EXSTYLE, layered ? style | WS_EX_LAYERED : style & ~WS_EX_LAYERED);
		if (layered)
		{
			SetLayeredWindowAttributes(_impl->hwnd, 0, static_cast<BYTE>(_opacity * 255.0f + 0.5f), LWA_ALPHA);
		}
	}

	void BringWindowToFront(Window::Impl* _impl)
	{
		// 딸린 창을 옮길 때 owner까지 앞으로 나오면 쓰던 다른 프로그램을 가림
		// owner를 옮길 때는 반대로 딸린 창이 함께 나와야 계속 owner보다 앞에 있음
		const UINT keepOwner = GetWindow(_impl->hwnd, GW_OWNER) != nullptr ? SWP_NOOWNERZORDER : 0;
		SetWindowPos(_impl->hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | keepOwner);
	}

	void SetMousePassthrough(Window::Impl* _impl, bool _passthrough)
	{
		_impl->mousePassthrough = _passthrough;
	}

	void SetWindowCloaked(const Window::Impl* _impl, bool _cloaked)
	{
		// ShowWindow와 달리 창을 만든 스레드를 기다리지 않으므로 렌더 스레드에서 불러도 멈추지 않음
		const BOOL cloaked = _cloaked;
		DwmSetWindowAttribute(_impl->hwnd, DWMWA_CLOAK, &cloaked, sizeof(cloaked));
	}

	void SetTextInputActive(Window::Impl* _impl, bool _active)
	{
		Win32::SetImeEnabled(_impl, _active);
	}

	void CommitComposition(Window::Impl* _impl)
	{
		Win32::FinishComposition(_impl, CPS_COMPLETE);
	}

	void SetTextInputRect(Window::Impl* _impl, int32_t _x, int32_t _y, int32_t _width, int32_t _height)
	{
		_impl->textInputRect = { _x, _y, _x + _width, _y + _height };
		Win32::UpdateImePosition(_impl);
	}
}
