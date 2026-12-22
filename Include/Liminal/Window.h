#pragma once

#include "Liminal/Event.h"
#include "Liminal/NativeHandle.h"

#include <cstdint>

namespace Liminal
{
	struct Extent
	{
		int32_t width  = 0;
		int32_t height = 0;
	};

	struct WindowDesc
	{
		const char* title     = "Liminal";  // UTF-8
		int32_t     width     = 1280;       // 클라이언트 영역, 96 DPI 기준 논리 크기
		int32_t     height    = 720;
		bool        resizable = true;
		bool        visible   = true;
	};

	// 생성자가 private이므로 Create/Destroy로만 만들고 지움
	// => Window 객체가 있으면 OS 창도 반드시 있음
	class Window
	{
	public:
		struct Impl;    // OS 폴더마다 다르게 정의

		static Window* Create(const WindowDesc& _desc);     // 실패하면 nullptr
		static void    Destroy(Window* _window);            // nullptr이면 무시

		Window(const Window&) = delete;
		Window& operator=(const Window&) = delete;

		WindowID     GetID() const { return id; }
		NativeHandle GetNativeHandle() const;
		Extent       GetSize() const;       // 클라이언트 영역의 실제 픽셀 크기

		void SetTitle(const char* _title);  // UTF-8

		void  SetUserPointer(void* _pointer) { userPointer = _pointer; }
		void* GetUserPointer() const { return userPointer; }

	private:
		Window() = default;
		~Window() = default;

		Impl*    impl = nullptr;
		WindowID id = 0;
		void*    userPointer = nullptr;
	};
}
