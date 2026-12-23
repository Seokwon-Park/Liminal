#include "X11/X11Common.h"

#include <X11/XKBlib.h>
#include <X11/Xresource.h>

#include <poll.h>
#include <time.h>

#include <algorithm>
#include <cassert>
#include <climits>
#include <clocale>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace Liminal::X11
{
	namespace
	{
		bool errorCaught = false;

		int OnError(Display*, XErrorEvent*)
		{
			errorCaught = true;
			return 0;
		}

		void LoadAtoms()
		{
			const auto load = [](const char* _name) { return XInternAtom(connection.display, _name, False); };

			atoms.wmProtocols             = load("WM_PROTOCOLS");
			atoms.wmDeleteWindow          = load("WM_DELETE_WINDOW");
			atoms.wmState                 = load("WM_STATE");
			atoms.netWmPing               = load("_NET_WM_PING");
			atoms.netWmName               = load("_NET_WM_NAME");
			atoms.netWmIconName           = load("_NET_WM_ICON_NAME");
			atoms.netWmState              = load("_NET_WM_STATE");
			atoms.netWmStateAbove         = load("_NET_WM_STATE_ABOVE");
			atoms.netWmStateHidden        = load("_NET_WM_STATE_HIDDEN");
			atoms.netWmStateMaximizedVert = load("_NET_WM_STATE_MAXIMIZED_VERT");
			atoms.netWmStateMaximizedHorz = load("_NET_WM_STATE_MAXIMIZED_HORZ");
			atoms.netWmStateFullscreen    = load("_NET_WM_STATE_FULLSCREEN");
			atoms.netWmStateSkipTaskbar   = load("_NET_WM_STATE_SKIP_TASKBAR");
			atoms.netWmStateSkipPager     = load("_NET_WM_STATE_SKIP_PAGER");
			atoms.netWmWindowType         = load("_NET_WM_WINDOW_TYPE");
			atoms.netWmWindowTypeNormal   = load("_NET_WM_WINDOW_TYPE_NORMAL");
			atoms.netWmWindowTypeUtility  = load("_NET_WM_WINDOW_TYPE_UTILITY");
			atoms.netWmWindowOpacity      = load("_NET_WM_WINDOW_OPACITY");
			atoms.netWmUserTime           = load("_NET_WM_USER_TIME");
			atoms.netWmIcon               = load("_NET_WM_ICON");
			atoms.netActiveWindow         = load("_NET_ACTIVE_WINDOW");
			atoms.netFrameExtents         = load("_NET_FRAME_EXTENTS");
			atoms.netSupportingWmCheck    = load("_NET_SUPPORTING_WM_CHECK");
			atoms.netWorkarea             = load("_NET_WORKAREA");
			atoms.motifWmHints            = load("_MOTIF_WM_HINTS");
			atoms.resourceManager         = load("RESOURCE_MANAGER");
			atoms.utf8String              = load("UTF8_STRING");
			atoms.clipboard               = load("CLIPBOARD");
			atoms.targets                 = load("TARGETS");
			atoms.incr                    = load("INCR");
			atoms.liminalSelection        = load("LIMINAL_SELECTION");
			atoms.uriList                 = load("text/uri-list");
			atoms.xdndAware               = load("XdndAware");
			atoms.xdndEnter               = load("XdndEnter");
			atoms.xdndPosition            = load("XdndPosition");
			atoms.xdndStatus              = load("XdndStatus");
			atoms.xdndLeave               = load("XdndLeave");
			atoms.xdndDrop                = load("XdndDrop");
			atoms.xdndFinished            = load("XdndFinished");
			atoms.xdndSelection           = load("XdndSelection");
			atoms.xdndTypeList            = load("XdndTypeList");
			atoms.xdndActionCopy          = load("XdndActionCopy");
		}

		// 데스크톱 환경이 정해 둔 글꼴 DPI. 96이 100%
		float ReadContentScale()
		{
			// XResourceManagerString은 연결할 때 받아 둔 값이라 설정을 바꿔도 그대로이므로 직접 읽음
			const std::string text = ReadBytes(connection.root, atoms.resourceManager, XA_STRING);
			const XrmDatabase database = XrmGetStringDatabase(text.c_str());
			if (database == nullptr)
			{
				return 1.0f;
			}

			char*    type = nullptr;
			XrmValue value{};
			double   dpi = 0.0;
			if (XrmGetResource(database, "Xft.dpi", "Xft.Dpi", &type, &value) && value.addr != nullptr)
			{
				dpi = std::atof(value.addr);
			}
			XrmDestroyDatabase(database);
			return dpi > 0.0 ? static_cast<float>(dpi / 96.0) : 1.0f;
		}

		// 입력기는 로캘을 보고 글자를 바꿈. 앱이 이미 정해 두었으면 건드리지 않음
		void PrepareLocale()
		{
			const auto isUnset = []
			{
				const char* current = std::setlocale(LC_CTYPE, nullptr);
				return current == nullptr || std::strcmp(current, "C") == 0;
			};

			if (isUnset())
			{
				std::setlocale(LC_CTYPE, "");
			}
			if (isUnset())
			{
				std::setlocale(LC_CTYPE, "C.UTF-8");    // LANG이 비어 있는 환경
			}
		}
	}

	ErrorTrap::ErrorTrap()
	{
		// 앞서 보낸 요청의 오류까지 잡으면 안 되므로 먼저 모두 처리
		XSync(connection.display, False);
		errorCaught = false;
		previous = XSetErrorHandler(OnError);
	}

	ErrorTrap::~ErrorTrap()
	{
		XSync(connection.display, False);
		XSetErrorHandler(previous);
	}

	bool ErrorTrap::Failed() const
	{
		XSync(connection.display, False);
		return errorCaught;
	}

	namespace
	{
		// _read(데이터, 개수)로 넘겨주고 메모리를 정리
		template <typename Function>
		void ReadProperty(::Window _window, Atom _property, Atom _type, int _format, Function _read)
		{
			constexpr long MaxLength = 0x1FFFFFFF;      // 4바이트 단위

			Atom           type      = 0;
			int            format    = 0;
			unsigned long  count     = 0;
			unsigned long  remaining = 0;
			unsigned char* data      = nullptr;
			const int result = XGetWindowProperty(connection.display, _window, _property, 0, MaxLength, False, _type,
				&type, &format, &count, &remaining, &data);
			if (result != Success || data == nullptr)
			{
				return;
			}

			if (format == _format)
			{
				_read(data, static_cast<size_t>(count));
			}
			XFree(data);
		}
	}

	std::vector<long> ReadLongs(::Window _window, Atom _property, Atom _type)
	{
		std::vector<long> values;
		ReadProperty(_window, _property, _type, 32, [&values](const unsigned char* _data, size_t _count)
		{
			// format 32는 이름과 달리 long 배열로 옴 (64비트에서는 8바이트씩)
			values.resize(_count);
			std::memcpy(values.data(), _data, _count * sizeof(long));
		});
		return values;
	}

	std::string ReadBytes(::Window _window, Atom _property, Atom _type)
	{
		std::string bytes;
		ReadProperty(_window, _property, _type, 8, [&bytes](const unsigned char* _data, size_t _count)
		{
			bytes.assign(reinterpret_cast<const char*>(_data), _count);
		});
		return bytes;
	}

	void WriteLongs(::Window _window, Atom _property, Atom _type, const std::vector<long>& _values)
	{
		XChangeProperty(connection.display, _window, _property, _type, 32, PropModeReplace,
			reinterpret_cast<const unsigned char*>(_values.data()), static_cast<int>(_values.size()));
	}

	void WriteBytes(::Window _window, Atom _property, Atom _type, std::string_view _bytes)
	{
		XChangeProperty(connection.display, _window, _property, _type, 8, PropModeReplace,
			reinterpret_cast<const unsigned char*>(_bytes.data()), static_cast<int>(_bytes.size()));
	}

	bool WaitForData(int _milliseconds)
	{
		// X 서버와의 연결은 소켓 하나. 읽을 것이 생기거나 시간이 다 될 때까지 잠듦
		pollfd descriptor = { ConnectionNumber(connection.display), POLLIN, 0 };
		return poll(&descriptor, 1, _milliseconds) > 0;
	}

	bool HasWindowManager()
	{
		// 창 관리자가 자기 창의 번호를 루트 창에 적어 둠. 비정상 종료하면 값만 남으므로 그 창도 확인
		const std::vector<long> check = ReadLongs(connection.root, atoms.netSupportingWmCheck, XA_WINDOW);
		if (check.empty())
		{
			return false;
		}

		const ErrorTrap trap;
		const std::vector<long> self = ReadLongs(static_cast<::Window>(check[0]), atoms.netSupportingWmCheck, XA_WINDOW);
		return !trap.Failed() && self == check;
	}

	void RefreshContentScale()
	{
		const float contentScale = ReadContentScale();
		if (contentScale == connection.contentScale)
		{
			return;
		}

		connection.contentScale = contentScale;
		MarkMonitorsChanged();

		for (Window::Impl* impl : connection.windows)
		{
			// 픽셀 크기는 그대로이고 논리 크기가 바뀜. 창 크기를 바꾸는 것은 사용하는 쪽이 결정
			const Extent logicalSize = ToLogical(impl->pixelSize);
			const bool   changed     = logicalSize != impl->logicalSize;
			impl->logicalSize = logicalSize;
			WriteSizeHints(impl, impl->pixelSize);      // 크기 제한은 논리 단위로 받았음

			Internal::ForgetCursor(impl->owner);    // 논리 좌표의 기준이 바뀜
			Internal::PushContentScale(impl->owner, contentScale);
			if (changed)
			{
				Internal::PushResize(impl->owner, logicalSize);
			}
		}
	}

	Extent ToPixels(Extent _logical)
	{
		return
		{
			static_cast<int32_t>(std::lround(static_cast<float>(_logical.width) * connection.contentScale)),
			static_cast<int32_t>(std::lround(static_cast<float>(_logical.height) * connection.contentScale)),
		};
	}

	Extent ToLogical(Extent _pixels)
	{
		return
		{
			static_cast<int32_t>(std::lround(static_cast<float>(_pixels.width) / connection.contentScale)),
			static_cast<int32_t>(std::lround(static_cast<float>(_pixels.height) / connection.contentScale)),
		};
	}
}

namespace Liminal::Platform
{
	bool Init()
	{
		X11::PrepareLocale();

		// 렌더 스레드가 화면을 바꾸면서 같은 연결을 쓸 수 있으므로 다른 X 함수보다 먼저 호출
		XInitThreads();

		X11::Connection& connection = X11::connection;
		connection.display = XOpenDisplay(nullptr);     // DISPLAY 환경 변수가 가리키는 서버
		if (connection.display == nullptr)
		{
			return false;
		}

		connection.screen      = DefaultScreen(connection.display);
		connection.root        = RootWindow(connection.display, connection.screen);
		connection.implContext = XUniqueContext();

		X11::LoadAtoms();
		if (!X11::InitClipboard())
		{
			XCloseDisplay(connection.display);
			connection = {};
			return false;
		}

		XrmInitialize();
		connection.contentScale = X11::ReadContentScale();

		// 키를 누르고 있으면 기본으로는 Release와 Press가 번갈아 옴
		// 이 설정을 켜면 Press만 반복되어 진짜로 뗀 것과 구분됨
		XkbSetDetectableAutoRepeat(connection.display, True, nullptr);

		// 배율 설정과 작업 영역은 루트 창의 속성
		XSelectInput(connection.display, connection.root, PropertyChangeMask);

		X11::InitMonitors();
		X11::InitCursor();
		X11::OpenInputMethod();
		return true;
	}

	void Shutdown()
	{
		assert(X11::connection.windows.empty() && "Shutdown 전에 모든 Window를 Destroy해야 함");

		X11::CloseInputMethod();
		X11::ShutdownCursor();
		X11::ShutdownClipboard();
		XCloseDisplay(X11::connection.display);
		X11::connection = {};
	}

	void PumpEvents(double _timeoutSeconds)
	{
		Display* display = X11::connection.display;

		// XPending은 쌓아 둔 요청을 보내고, 이미 읽어 둔 이벤트도 세어 줌. 확인하지 않고 잠들면 그 이벤트를 놓침
		if (_timeoutSeconds != 0.0 && XPending(display) == 0)
		{
			const double milliseconds = std::ceil(_timeoutSeconds * 1000.0);
			X11::WaitForData(_timeoutSeconds < 0.0 ? -1 : static_cast<int>(std::min(milliseconds, static_cast<double>(INT_MAX))));
		}

		while (XPending(display) > 0)
		{
			XEvent event;
			XNextEvent(display, &event);
			X11::Dispatch(event);
		}

		X11::ReopenLostInputMethod();
		X11::FlushMonitorsChanged();
		X11::UpdateCursorLock();
		XFlush(display);
	}

	uint64_t GetTimerValue()
	{
		timespec value{};
		clock_gettime(CLOCK_MONOTONIC, &value);
		return static_cast<uint64_t>(value.tv_sec) * GetTimerFrequency() + static_cast<uint64_t>(value.tv_nsec);
	}

	uint64_t GetTimerFrequency()
	{
		return 1'000'000'000;   // 나노초
	}

	GamepadState ReadGamepad(uint32_t)
	{
		return {};      // 아직 구현하지 않음
	}
}
