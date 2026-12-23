#include "X11/X11Common.h"

#include <X11/extensions/Xrandr.h>

#include <algorithm>
#include <cstring>

namespace Liminal::X11
{
	namespace
	{
		bool monitorsChanged = false;
		bool hasMonitorList  = false;   // XRRGetMonitors는 XRandR 1.5부터

		struct Area
		{
			int32_t left;
			int32_t top;
			int32_t right;
			int32_t bottom;
		};

		void FillMonitor(MonitorInfo& _out, const char* _name, const Area& _area, bool _primary)
		{
			_out = {};
			std::memcpy(_out.name, _name, std::min(std::strlen(_name), sizeof(_out.name) - 1));

			// 창 관리자는 모든 모니터를 합친 작업 영역 하나만 알려 주므로 모니터와 겹치는 부분을 사용
			Area work = _area;
			const std::vector<long> workarea = ReadLongs(connection.root, atoms.netWorkarea, XA_CARDINAL);
			if (workarea.size() >= 4)
			{
				const Area overlap =
				{
					std::max(_area.left, static_cast<int32_t>(workarea[0])),
					std::max(_area.top, static_cast<int32_t>(workarea[1])),
					std::min(_area.right, static_cast<int32_t>(workarea[0] + workarea[2])),
					std::min(_area.bottom, static_cast<int32_t>(workarea[1] + workarea[3])),
				};
				if (overlap.left < overlap.right && overlap.top < overlap.bottom)
				{
					work = overlap;
				}
			}

			_out.x            = _area.left;
			_out.y            = _area.top;
			_out.width        = _area.right - _area.left;
			_out.height       = _area.bottom - _area.top;
			_out.workX        = work.left;
			_out.workY        = work.top;
			_out.workWidth    = work.right - work.left;
			_out.workHeight   = work.bottom - work.top;
			_out.contentScale = connection.contentScale;
			_out.primary      = _primary;
		}
	}

	void InitMonitors()
	{
		monitorsChanged = false;
		hasMonitorList  = false;

		int errorBase = 0;
		int major     = 0;
		int minor     = 0;
		if (!XRRQueryExtension(connection.display, &connection.randrEvent, &errorBase) ||
			!XRRQueryVersion(connection.display, &major, &minor))
		{
			connection.randrEvent = -1;
			return;
		}

		hasMonitorList = major > 1 || (major == 1 && minor >= 5);
		XRRSelectInput(connection.display, connection.root,
			RRScreenChangeNotifyMask | RRCrtcChangeNotifyMask | RROutputChangeNotifyMask);
	}

	bool HandleMonitorEvent(XEvent& _event)
	{
		if (connection.randrEvent < 0 ||
			(_event.type != connection.randrEvent + RRScreenChangeNotify && _event.type != connection.randrEvent + RRNotify))
		{
			return false;
		}

		XRRUpdateConfiguration(&_event);    // Xlib이 기억하는 화면 크기를 갱신
		MarkMonitorsChanged();
		return true;
	}

	void MarkMonitorsChanged()
	{
		monitorsChanged = true;
	}

	void FlushMonitorsChanged()
	{
		if (monitorsChanged)
		{
			monitorsChanged = false;
			Internal::PushMonitorsChanged();
		}
	}
}

namespace Liminal::Platform
{
	size_t GetMonitors(MonitorInfo* _outMonitors, size_t _capacity)
	{
		Display*     display  = X11::connection.display;
		const size_t capacity = _outMonitors != nullptr ? _capacity : 0;

		int count = 0;
		XRRMonitorInfo* monitors = X11::hasMonitorList ? XRRGetMonitors(display, X11::connection.root, True, &count) : nullptr;
		if (monitors == nullptr || count <= 0)
		{
			if (monitors != nullptr)
			{
				XRRFreeMonitors(monitors);
			}

			// 목록을 얻을 수 없으면 화면 전체를 모니터 하나로 취급
			if (capacity > 0)
			{
				const int screen = X11::connection.screen;
				X11::FillMonitor(_outMonitors[0], "Screen", { 0, 0, DisplayWidth(display, screen), DisplayHeight(display, screen) }, true);
			}
			return 1;
		}

		// 주 모니터를 정하지 않은 환경이 많음. 그때는 첫 번째를 주 모니터로 취급
		int primary = 0;
		for (int i = 0; i < count; ++i)
		{
			if (monitors[i].primary)
			{
				primary = i;
				break;
			}
		}

		for (int i = 0; i < count && static_cast<size_t>(i) < capacity; ++i)
		{
			const XRRMonitorInfo& monitor = monitors[i];
			char* name = XGetAtomName(display, monitor.name);
			X11::FillMonitor(_outMonitors[i], name != nullptr ? name : "Unknown",
				{ monitor.x, monitor.y, monitor.x + monitor.width, monitor.y + monitor.height }, i == primary);
			if (name != nullptr)
			{
				XFree(name);
			}
		}

		XRRFreeMonitors(monitors);
		return static_cast<size_t>(count);
	}

	bool DesktopUsesPixels()
	{
		return true;
	}
}
