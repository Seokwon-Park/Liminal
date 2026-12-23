#pragma once

#include <cstddef>
#include <cstdint>

namespace Liminal
{
	// 좌표는 모두 화면 픽셀. 모든 모니터를 이어 붙인 하나의 좌표계를 사용
	// macOS만 크기와 좌표가 모두 논리 단위 (DesktopUsesPixels가 false)
	// Windows와 macOS는 주 모니터의 왼쪽 위가 (0, 0)이고, 그 왼쪽이나 위에 놓인 모니터는 음수 좌표를 가짐
	// X11은 전체 영역의 왼쪽 위가 (0, 0)이라 음수가 없고, 주 모니터가 다른 곳에서 시작할 수 있음
	struct MonitorInfo
	{
		char    name[64];       // UTF-8. Windows에서는 "\\.\DISPLAY1", X11에서는 "HDMI-1", macOS에서는 화면에 보이는 이름

		int32_t x;
		int32_t y;
		int32_t width;
		int32_t height;

		int32_t workX;          // 작업 표시줄 등을 뺀 영역
		int32_t workY;
		int32_t workWidth;
		int32_t workHeight;

		float   contentScale;   // 1.0 = 96 DPI
		bool    primary;
	};

	// 최대 _capacity개까지 채우고 전체 모니터 수를 반환
	// 개수만 필요하면 GetMonitors(nullptr, 0)
	size_t GetMonitors(MonitorInfo* _outMonitors, size_t _capacity);
}
