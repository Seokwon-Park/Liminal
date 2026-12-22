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

		bool operator==(const Extent&) const = default;
	};

	struct WindowDesc
	{
		const char* title     = "Liminal";  // UTF-8
		int32_t     width     = 1280;       // 클라이언트 영역, 논리 크기
		int32_t     height    = 720;
		bool        resizable = true;
		bool        visible   = true;

		// true:  조합 중인 글자를 OS가 작은 창으로 그려 줌
		// false: OS는 그리지 않음. TextComposition을 받아 입력란에 직접 그려야 함
		// 한자 후보 창은 어느 쪽이든 OS가 그림
		bool        systemImeUI = true;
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

		void SetTitle(const char* _title);  // UTF-8

		// 논리 단위는 배율 100%(96 DPI) 기준 길이. 배율 150%에서 논리 100 = 픽셀 150
		// UI 배치와 마우스 좌표는 논리, 스왑체인과 뷰포트는 픽셀을 사용
		// 최소화 중에는 최소화하기 직전의 크기를 돌려줌
		Extent GetSize() const;                 // 클라이언트 영역, 논리
		Extent GetFramebufferSize() const;      // 클라이언트 영역, 픽셀
		float  GetContentScale() const;         // 픽셀 / 논리

		// 창 위치만 화면 픽셀 좌표
		// 모니터마다 배율이 다르면 화면 전체에 통하는 논리 좌표를 정할 수 없음
		void GetPosition(int32_t& _outX, int32_t& _outY) const;

		// 최소화나 최대화 상태에서는 무시됨. 먼저 Restore할 것
		void SetSize(Extent _size);             // 클라이언트 영역, 논리
		void SetPosition(int32_t _x, int32_t _y);

		void Show();
		void Hide();
		void Focus();       // 다른 프로그램을 쓰는 중이면 OS가 거절하고 작업 표시줄만 깜빡일 수 있음
		void Minimize();
		void Maximize();
		void Restore();     // 최대화된 창을 최소화했다면 최대화 상태로 돌아감
		bool IsMinimized() const;   // 최소화 중에는 렌더링을 쉬는 것을 권장
		bool IsMaximized() const;
		bool IsFocused() const;

		// 현재 입력 상태. OS를 부르지 않고 이벤트로 갱신해 둔 값을 읽음
		// 주의: 큐에서 꺼낸 시점이 아니라 PollEvents/WaitEvents가 끝난 시점의 상태
		bool IsKeyDown(Key _key) const;
		bool IsMouseButtonDown(MouseButton _button) const;
		void GetCursorPosition(float& _outX, float& _outY) const;

		// 글자 입력. 기본은 켜짐. 켜져 있을 때만 IME가 동작하고 TextInput/TextComposition이 옴
		// 게임 플레이 중에는 끄고, 입력란에 포커스가 있을 때만 켜는 것을 권장
		void StartTextInput();
		void StopTextInput();   // 조합 중이던 글자는 취소됨
		bool IsTextInputActive() const { return textInputActive; }

		// 입력란의 위치 (클라이언트 영역 논리 좌표). 조합 창과 후보 창이 이 근처에 뜸
		void SetTextInputRect(int32_t _x, int32_t _y, int32_t _width, int32_t _height);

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
		bool  textInputActive = true;
		bool  composing = false;        // 마지막으로 보낸 TextComposition이 빈 문자열이 아니었음
	};
}
