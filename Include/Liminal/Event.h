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
		WindowResize,       // size
		WindowFocus,
		WindowBlur,         // 이 이벤트 전에 눌려 있던 키와 버튼의 Up이 모두 들어옴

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
	};

	// 주의: 아래 union에 들어가는 구조체에는 멤버 기본값을 주지 말 것
	//       (union의 기본 생성자가 삭제되어 Event를 만들 수 없게 됨)
	struct ResizeData
	{
		int32_t width;
		int32_t height;
	};

	struct KeyData
	{
		Key       key;          // 표에 없는 키는 Unknown. scancode로 구분
		uint32_t  scancode;     // OS 고유 값. Liminal이 직접 만든 KeyUp이면 0
		Modifiers mods;
		bool      repeat;       // 누르고 있어서 반복된 KeyDown
		bool      usedByIme;    // IME가 글자 입력에 쓴 KeyDown. 게임 조작에는 그대로 써도 되지만
		                        // 입력란의 Backspace나 Enter 처리는 건너뛰어야 두 번 처리되지 않음
	};

	struct MouseMoveData
	{
		float x;                // 클라이언트 영역 픽셀, 좌상단 원점
		float y;                // 버튼을 누른 채 창 밖으로 나가면 음수나 창보다 큰 값도 가능
	};

	struct MouseButtonData
	{
		MouseButton button;
		Modifiers   mods;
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

	struct Event
	{
		EventType type   = EventType::None;
		WindowID  window = 0;
		double    time   = 0.0;     // 큐에 들어간 시각 (Liminal::GetTime 기준)

		// type에 해당하는 멤버만 유효
		union
		{
			ResizeData      size;
			KeyData         key;
			MouseMoveData   motion;
			MouseButtonData button;
			WheelData       wheel;
			TextData        text;
		};
	};
}
