#pragma once

#include <cstdint>

// OS 창 핸들. 렌더러가 스왑체인이나 서피스를 만들 때 사용
// 공개 헤더에 windows.h 등이 새지 않도록 void*로 전달
namespace Liminal
{
	enum class NativeHandleType : uint8_t
	{
		None,
		Win32,
		Cocoa,
		X11,
		Wayland,
	};

	struct Win32Handle   { void* hwnd;     void* hinstance; };
	struct CocoaHandle   { void* nsWindow; void* nsView; };
	struct X11Handle     { void* display;  unsigned long window; };
	struct WaylandHandle { void* display;  void* surface; };

	struct NativeHandle
	{
		NativeHandleType type = NativeHandleType::None;

		// type에 해당하는 멤버만 유효
		union
		{
			Win32Handle   win32;
			CocoaHandle   cocoa;
			X11Handle     x11;
			WaylandHandle wayland;
		};
	};
}
