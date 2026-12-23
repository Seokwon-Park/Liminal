#pragma once

#include "Liminal/Keys.h"

#include <cstdint>

namespace Liminal
{
	// 포인터 대신 숫자로 창을 구분. 창이 파괴된 뒤 큐에 남은 이벤트도 안전하게 비교 가능
	// 0은 "창 없음"
	using WindowID = uint32_t;

	enum class EventType : uint8_t
	{
		None,

		WindowClose,        // 닫기 요청. 실제로 닫을지는 사용하는 쪽이 결정
		WindowResize,       // size. 논리 크기
		FramebufferResize,  // size. 픽셀 크기. 스왑체인은 이쪽을 따라야 함
		WindowMove,         // position
		ContentScaleChange, // contentScale. 배율이 다른 모니터로 옮기거나 Windows 배율 설정을 바꿈
		WindowMinimize,     // 최소화 중에는 크기 이벤트가 오지 않음 (0x0이 전달되지 않음)
		WindowMaximize,
		WindowRestore,      // 최소화나 최대화가 풀림. 최대화 창을 되살리면 WindowMaximize가 이어서 옴
		WindowFocus,
		WindowBlur,         // 이 이벤트 전에 눌려 있던 키와 버튼의 Up이 모두 들어옴

		MonitorsChanged,    // window = 0. 모니터 구성, 해상도, 배율, 작업 영역이 바뀌었을 수 있음
		                    // GetMonitors로 다시 읽을 것. 창이 하나도 없으면 오지 않음

		KeyDown,            // key
		KeyUp,              // key

		MouseMove,          // motion
		MouseButtonDown,    // button
		MouseButtonUp,      // button
		MouseWheel,         // wheel
		MouseEnter,
		MouseLeave,

		TextInput,          // text. 확정된 글자 하나
		TextComposition,    // text. IME가 조합 중인 문자열 전체. 빈 문자열이면 조합이 끝남

		FileDrop,           // drop. 다른 프로그램에서 파일을 끌어다 놓음. 경로는 Liminal::GetDroppedFile로 읽음

		GamepadConnected,   // gamepad. window = 0. 이미 꽂혀 있던 패드도 처음 PollEvents에서 한 번 옴
		GamepadDisconnected,// gamepad. window = 0. 버튼과 스틱은 모두 뗀 상태가 됨
	};

	// 주의: 아래 union에 들어가는 구조체에는 멤버 기본값을 주지 말 것
	//       (union의 기본 생성자가 삭제되어 Event를 만들 수 없게 됨)
	struct ResizeData
	{
		int32_t width;
		int32_t height;
	};

	struct PositionData
	{
		int32_t x;              // 창 바깥 테두리의 왼쪽 위. 화면 픽셀 좌표
		int32_t y;
	};

	struct KeyData
	{
		Key       key;          // 표에 없는 키는 Unknown. scancode로 구분
		uint32_t  scancode;     // OS 고유 값. Liminal이 직접 만든 KeyUp이면 0
		Modifiers mods;
		bool      repeat;       // 누르고 있어서 반복된 KeyDown
		bool      usedByIme;    // IME가 글자 입력에 쓴 KeyDown. 게임 조작에는 그대로 써도 되지만
		                        // 입력란의 Backspace나 Enter 처리는 건너뛰어야 두 번 처리되지 않음
		                        // X11에서 systemImeUI가 true인 창은 IME가 쓴 키의 KeyDown이 오지 않음
	};

	struct MouseMoveData
	{
		float x;                // 클라이언트 영역 논리 좌표, 좌상단 원점. 픽셀은 GetContentScale을 곱함
		float y;                // 버튼을 누른 채 창 밖으로 나가면 음수나 창보다 큰 값도 가능

		float dx;               // 직전 MouseMove 이후 이동량. 커서가 창에 막 들어왔으면 0
		float dy;               // CursorMode::Locked에서는 x, y가 그대로이고 dx, dy만 옴
		                        // 이때는 마우스 장치가 보낸 값 그대로라 논리 단위가 아님. 감도를 곱해서 사용
		                        // macOS에서는 OS의 포인터 가속이 적용된 값
	};

	struct MouseButtonData
	{
		MouseButton button;
		Modifiers   mods;
		bool        canceled;   // 포커스나 마우스 캡처를 잃어 Liminal이 대신 만든 MouseButtonUp
		                        // 사용자가 뗀 것이 아니므로 클릭으로 처리하지 말 것
	};

	struct WheelData
	{
		float dx;               // 양수: 오른쪽
		float dy;               // 양수: 위쪽 (휠을 앞으로 굴림)
		bool  precise;          // 트랙패드처럼 픽셀 단위로 오는 입력
	};

	struct TextData
	{
		char32_t codepoint;     // TextInput: 입력된 글자
		int32_t  cursor;        // TextComposition: 조합 문자열 안의 커서 위치 (글자 단위)
		char     utf8[64];      // 둘 다: '\0'으로 끝나는 UTF-8. 조합 문자열이 길면 글자 경계에서 잘림
	};

	struct FileDropData
	{
		uint32_t count;         // 파일과 폴더의 수
		float    x;             // 놓은 자리. 클라이언트 영역 논리 좌표
		float    y;
	};

	struct Event
	{
		EventType type   = EventType::None;
		WindowID  window = 0;
		double    time   = 0.0;     // 큐에 들어간 시각 (Liminal::GetTime 기준)

		// type에 해당하는 멤버만 유효
		union
		{
			ResizeData      size;
			PositionData    position;
			float           contentScale;   // 픽셀 / 논리. 1.0 = 96 DPI
			KeyData         key;
			MouseMoveData   motion;
			MouseButtonData button;
			WheelData       wheel;
			TextData        text;
			FileDropData    drop;
			uint32_t        gamepad;        // 패드 번호. GetGamepadState에 넘기는 값
		};
	};
}
