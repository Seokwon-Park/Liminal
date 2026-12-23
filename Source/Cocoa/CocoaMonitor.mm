#include "Cocoa/CocoaCommon.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Liminal::Cocoa
{
	namespace
	{
		bool monitorsChanged = false;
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

	CGFloat FlipY(CGFloat _y)
	{
		return CGDisplayBounds(CGMainDisplayID()).size.height - _y;
	}
}

namespace Liminal::Platform
{
	size_t GetMonitors(MonitorInfo* _outMonitors, size_t _capacity)
	{
		@autoreleasepool
		{
			NSArray<NSScreen*>* screens = NSScreen.screens;
			const size_t count = _outMonitors != nullptr ? std::min<size_t>(screens.count, _capacity) : 0;
			for (size_t i = 0; i < count; ++i)
			{
				NSScreen*    screen  = screens[i];
				const NSRect frame   = screen.frame;
				const NSRect visible = screen.visibleFrame;     // 메뉴 막대와 Dock을 뺀 영역

				MonitorInfo& monitor = _outMonitors[i];
				monitor = {};

				const std::string name = screen.localizedName.UTF8String;
				std::memcpy(monitor.name, name.data(), std::min(name.size(), sizeof(monitor.name) - 1));

				monitor.x            = static_cast<int32_t>(std::lround(NSMinX(frame)));
				monitor.y            = static_cast<int32_t>(std::lround(Cocoa::FlipY(NSMaxY(frame))));
				monitor.width        = static_cast<int32_t>(std::lround(frame.size.width));
				monitor.height       = static_cast<int32_t>(std::lround(frame.size.height));
				monitor.workX        = static_cast<int32_t>(std::lround(NSMinX(visible)));
				monitor.workY        = static_cast<int32_t>(std::lround(Cocoa::FlipY(NSMaxY(visible))));
				monitor.workWidth    = static_cast<int32_t>(std::lround(visible.size.width));
				monitor.workHeight   = static_cast<int32_t>(std::lround(visible.size.height));
				monitor.contentScale = static_cast<float>(screen.backingScaleFactor);
				monitor.primary      = i == 0;      // 첫 번째가 메뉴 막대가 있는 주 모니터
			}
			return screens.count;
		}
	}
}
