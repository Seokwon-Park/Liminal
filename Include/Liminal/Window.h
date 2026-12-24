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

	// 위에서 아래로, 한 픽셀에 R, G, B, A 순서로 1바이트씩. 색에 알파를 미리 곱하지 않은 값
	struct IconImage
	{
		int32_t        width;
		int32_t        height;
		const uint8_t* pixels;
	};

	enum class CursorShape : uint8_t
	{
		Arrow,
		IBeam,
		Crosshair,
		Hand,
		ResizeEW,
		ResizeNS,
		ResizeNWSE,
		ResizeNESW,
		ResizeAll,
		NotAllowed,
		Wait,

		Count,
	};

	enum class CursorMode : uint8_t
	{
		Normal,
		Hidden,     // 창 위에서만 숨김. 움직임은 Normal과 같음
		Locked,     // 숨기고 제자리에 고정. 1인칭 카메라나 에디터 뷰포트 회전에 사용
		            // 포커스를 잃으면 잠시 풀렸다가 돌아오면 다시 고정됨
	};

	// 직접 그리는 제목줄에서 커서가 있는 곳의 역할
	enum class WindowArea : uint8_t
	{
		Client,             // 보통 영역. 최소화와 닫기 버튼도 여기에 해당
		Caption,            // 끌면 창이 움직이고, 두 번 누르면 최대화, 오른쪽 버튼은 창 메뉴. 마우스 이벤트는 오지 않음
		MaximizeButton,     // Windows 11의 창 배치 메뉴가 뜸. 마우스 이벤트는 Client와 똑같이 옴
	};

	class Window;

	// 커서가 움직일 때마다 창을 만든 스레드에서 불림. 좌표는 클라이언트 영역, 논리
	using WindowHitTest = WindowArea (*)(const Window& _window, float _x, float _y, void* _userData);

	struct WindowDesc
	{
		static constexpr int32_t DefaultPosition = INT32_MIN;

		const char* title     = "Liminal";  // UTF-8
		int32_t     width     = 1280;       // 클라이언트 영역, 논리 크기
		int32_t     height    = 720;
		bool        resizable = true;
		bool        visible   = true;

		// true:  조합 중인 글자를 OS가 작은 창으로 그려 줌
		// false: OS는 그리지 않음. TextComposition을 받아 입력란에 직접 그려야 함
		// macOS는 조합 중인 글자를 그려 주지 않으므로 항상 false처럼 동작
		// 한자 후보 창은 어느 쪽이든 OS가 그림
		bool        systemImeUI = true;

		// 바깥 테두리의 왼쪽 위, 화면 좌표. 둘 다 지정해야 적용되고, 아니면 OS가 정함
		int32_t     x = DefaultPosition;
		int32_t     y = DefaultPosition;

		// GUI에서 떼어 낸 패널처럼 보조로 쓰는 창을 위한 옵션
		bool        decorated   = true;     // false: 제목줄과 테두리 없음
		bool        taskbar     = true;     // false: 작업 표시줄과 Alt+Tab에 나타나지 않음
		bool        focusOnShow = true;     // false: 창을 띄울 때 포커스를 가져가지 않음
		bool        topmost     = false;    // 항상 다른 창 위에 표시

		// 메인 창 밖으로 꺼낸 패널, 팝업, 툴팁을 위한 옵션
		// 지금은 Windows에서만 동작하고 다른 OS에서는 무시됨
		//
		// owner:     이 창이 딸린 창. 항상 owner보다 앞에 있고, owner를 최소화하면 함께 사라짐
		//            owner보다 먼저 Destroy할 것
		// focusable: false이면 눌러도 포커스를 가져가지 않아 키보드와 IME는 쓰던 창에 그대로 남음
		//            다른 프로그램을 쓰다가 누르면 이 창 대신 owner가 포커스를 얻음
		Window*     owner       = nullptr;
		bool        focusable   = true;

		// true: 제목줄 자리까지 클라이언트 영역이 됨. 제목줄과 버튼은 직접 그리고 SetHitTest로 위치를 알려 줄 것
		// 그림자, 테두리를 끌어 크기 바꾸기, 화면 가장자리에 붙이기는 그대로 동작
		// 지금은 Windows에서만 동작하고 다른 OS에서는 무시됨. HasCustomTitleBar로 확인
		bool        customTitleBar = false;

		// X11 전용. 다른 OS에서는 무시됨
		// OpenGL(GLX)은 창을 만들기 전에 고른 visual로 창을 만들어야 함. 0이면 기본값
		uint32_t    x11VisualId = 0;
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
		// macOS는 OS가 논리 단위의 화면 좌표를 쓰므로 그대로 따름 (DesktopUsesPixels가 false)
		void GetPosition(int32_t& _outX, int32_t& _outY) const;

		// 테두리를 뺀 클라이언트 영역의 왼쪽 위. 최소화 중에는 의미 없는 값
		void GetContentPosition(int32_t& _outX, int32_t& _outY) const;

		// 최소화, 최대화, 전체 화면 상태에서는 무시됨. 먼저 Restore하거나 SetFullscreen(false)를 부를 것
		// X11에서는 요청만 보내고 돌아옴. Get 함수의 값은 PollEvents에서 결과를 받은 뒤에 바뀜 (Minimize, Maximize, Restore, SetFullscreen도 같음)
		// macOS의 Minimize와 Restore도 애니메이션이 끝난 뒤에 바뀔 수 있음
		void SetSize(Extent _size);             // 클라이언트 영역, 논리
		void SetFramebufferSize(Extent _size);  // 클라이언트 영역, 픽셀. 논리 단위의 반올림 오차가 없음
		void SetPosition(int32_t _x, int32_t _y);
		void SetContentPosition(int32_t _x, int32_t _y);

		// 위치와 크기를 한 번에 정함. 따로 부르면 왼쪽이나 위쪽 테두리를 끌 때 반대쪽이 흔들려 보임
		// 배율이 다른 모니터로 옮겨져도 픽셀 크기는 _size 그대로임
		void SetContentRect(int32_t _x, int32_t _y, Extent _size);  // 크기는 픽셀

		// 클라이언트 영역의 최소, 최대 크기 (논리). 0인 값은 제한하지 않음
		// 사용자가 끌 때와 SetSize에 모두 적용되고, 지금 크기가 범위를 벗어나면 바로 맞춤
		void SetSizeLimits(Extent _min, Extent _max);

		void Show();
		void Hide();
		void Focus();       // 다른 프로그램을 쓰는 중이면 OS가 거절하고 작업 표시줄만 깜빡일 수 있음
		                    // WindowDesc::focusable이 false인 창에서는 무시됨
		void Minimize();
		void Maximize();
		void Restore();     // 최대화된 창을 최소화했다면 최대화 상태로 돌아감
		bool IsMinimized() const;   // 최소화 중에는 렌더링을 쉬는 것을 권장
		bool IsMaximized() const;
		bool IsFocused() const;

		// 테두리를 떼고 지금 있는 모니터를 가득 채움. 풀면 원래 위치와 크기, 최대화 상태로 돌아감
		// 전체 화면에서는 IsMaximized가 false이고 Maximize는 무시됨. 최소화 중에는 이 함수가 무시됨
		void SetFullscreen(bool _fullscreen);
		bool IsFullscreen() const;

		// 제목줄과 작업 표시줄의 아이콘. 여러 크기를 주면 알맞은 것을 골라 씀 (16, 32, 48, 256을 권장)
		// 그림은 복사해 두므로 부른 뒤에 지워도 됨. _count가 0이면 기본 아이콘으로 돌아감
		// macOS는 창마다 아이콘을 둘 수 없어 프로그램의 Dock 아이콘이 바뀜
		void SetIcon(const IconImage* _images, size_t _count);

		void SetOpacity(float _opacity);    // 0(투명) ~ 1(불투명)

		// 아래 세 함수는 지금은 Windows에서만 동작하고 다른 OS에서는 아무 일도 하지 않음

		// 포커스는 그대로 두고 맨 앞으로 옮김. owner가 있으면 같은 owner에 딸린 창들 중에서 맨 앞
		// 여러 창의 순서를 정하려면 뒤에 놓을 것부터 차례로 부름
		void BringToFront();

		// true: 마우스가 이 창을 그대로 지나 아래에 있는 창으로 감. 아래 창도 같은 스레드에서 만든 것이어야 함
		void SetMousePassthrough(bool _passthrough);

		// true: 창은 떠 있는 채로 화면에만 보이지 않음. 이동, 크기, 그리기는 그대로 동작
		// 띄우기 전에 가려 두었다가 첫 그림을 화면에 낸 뒤 풀면 빈 창이 번쩍이지 않음
		// 이 함수만 다른 스레드에서 불러도 됨 (렌더 스레드에서 그린 직후에 풀 수 있게)
		void SetCloaked(bool _cloaked);

		// 제목줄을 직접 그려야 하는지. 전체 화면에서도 값은 그대로임
		bool HasCustomTitleBar() const;

		// 직접 그리는 제목줄에서만 불림. 전체 화면과 CursorMode::Locked에서는 모두 Client로 취급
		// nullptr이면 전체가 Client
		void SetHitTest(WindowHitTest _hitTest, void* _userData = nullptr);

		void        SetCursorShape(CursorShape _shape); // 클라이언트 영역에서만 적용
		CursorShape GetCursorShape() const { return cursorShape; }
		void        SetCursorMode(CursorMode _mode);
		CursorMode  GetCursorMode() const { return cursorMode; }

		// 현재 입력 상태. OS를 부르지 않고 이벤트로 갱신해 둔 값을 읽음
		// 주의: 큐에서 꺼낸 시점이 아니라 PollEvents/WaitEvents가 끝난 시점의 상태
		bool IsKeyDown(Key _key) const;
		bool IsMouseButtonDown(MouseButton _button) const;
		void GetCursorPosition(float& _outX, float& _outY) const;

		// 글자 입력. 기본은 켜짐. 켜져 있을 때만 IME가 동작하고 TextInput/TextComposition이 옴
		// 게임 플레이 중에는 끄고, 입력란에 포커스가 있을 때만 켜는 것을 권장
		void StartTextInput();
		void StopTextInput();   // 조합 중이던 글자는 취소됨

		// 조합 중이던 글자를 그대로 확정. TextInput과 빈 TextComposition이 큐에 들어감
		// 마우스 버튼을 누르거나 포커스를 잃을 때는 저절로 확정되므로, 단축키로 저장할 때처럼 직접 끝내야 할 때만 사용
		void CommitComposition();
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
		bool  cursorKnown = false;      // cursorX, cursorY로 이동량을 계산해도 되는지
		CursorShape cursorShape = CursorShape::Arrow;
		CursorMode  cursorMode  = CursorMode::Normal;
		WindowHitTest hitTest = nullptr;
		void* hitTestUserData = nullptr;
		bool  textInputActive = true;
		bool  composing = false;        // 마지막으로 보낸 TextComposition이 빈 문자열이 아니었음
	};
}
