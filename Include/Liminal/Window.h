#pragma once

#include "Liminal/Event.h"
#include "Liminal/Keys.h"
#include "Liminal/NativeHandle.h"

#include <array>
#include <cstddef>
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

		// 현재 입력 상태. OS를 부르지 않고 이벤트로 갱신해 둔 값을 읽음
		// 주의: 큐에서 꺼낸 시점이 아니라 PollEvents/WaitEvents가 끝난 시점의 상태
		bool IsKeyDown(Key _key) const;
		bool IsMouseButtonDown(MouseButton _button) const;
		void GetCursorPosition(float& _outX, float& _outY) const;

		void  SetUserPointer(void* _pointer) { userPointer = _pointer; }
		void* GetUserPointer() const { return userPointer; }

	private:
		friend struct WindowAccess;     // Source/Internal.h. 공통 계층만 입력 상태를 바꿈

		Window() = default;
		~Window() = default;

		Impl*    impl = nullptr;
		WindowID id = 0;
		void*    userPointer = nullptr;

		std::array<bool, static_cast<size_t>(Key::Count)>         keys{};
		std::array<bool, static_cast<size_t>(MouseButton::Count)> buttons{};
		float cursorX = 0.0f;
		float cursorY = 0.0f;
	};
}
