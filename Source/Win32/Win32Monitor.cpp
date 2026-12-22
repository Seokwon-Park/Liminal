#include "Win32/Win32Common.h"

#include <shellscalingapi.h>    // GetDpiForMonitor

#include <algorithm>
#include <cstring>

namespace Liminal::Win32
{
	namespace
	{
		bool monitorsChanged = false;

		struct MonitorQuery
		{
			MonitorInfo* monitors;
			size_t       capacity;
			size_t       count;
		};

		BOOL CALLBACK OnMonitor(HMONITOR _monitor, HDC, LPRECT, LPARAM _userData)
		{
			auto& query = *reinterpret_cast<MonitorQuery*>(_userData);
			const size_t index = query.count++;     // 자리가 없어도 전체 수는 셈
			if (index >= query.capacity)
			{
				return TRUE;
			}

			MONITORINFOEXW info{};
			info.cbSize = sizeof(info);
			GetMonitorInfoW(_monitor, &info);

			UINT dpiX = USER_DEFAULT_SCREEN_DPI;
			UINT dpiY = USER_DEFAULT_SCREEN_DPI;
			GetDpiForMonitor(_monitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY);

			MonitorInfo& monitor = query.monitors[index];
			monitor = {};

			const std::string name = WideToUtf8(info.szDevice);
			std::memcpy(monitor.name, name.data(), std::min(name.size(), sizeof(monitor.name) - 1));

			monitor.x            = info.rcMonitor.left;
			monitor.y            = info.rcMonitor.top;
			monitor.width        = info.rcMonitor.right - info.rcMonitor.left;
			monitor.height       = info.rcMonitor.bottom - info.rcMonitor.top;
			monitor.workX        = info.rcWork.left;
			monitor.workY        = info.rcWork.top;
			monitor.workWidth    = info.rcWork.right - info.rcWork.left;
			monitor.workHeight   = info.rcWork.bottom - info.rcWork.top;
			monitor.contentScale = static_cast<float>(dpiX) / static_cast<float>(USER_DEFAULT_SCREEN_DPI);
			monitor.primary      = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
			return TRUE;
		}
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
		Win32::MonitorQuery query = { _outMonitors, _outMonitors != nullptr ? _capacity : 0, 0 };
		EnumDisplayMonitors(nullptr, nullptr, Win32::OnMonitor, reinterpret_cast<LPARAM>(&query));
		return query.count;
	}
}
