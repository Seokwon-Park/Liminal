#pragma once

#include <cstddef>
#include <cstdint>

namespace Liminal
{
	// 이름은 Xbox 패드 기준. A는 아래쪽, B는 오른쪽 버튼
	// Xbox(Guide) 버튼은 OS가 사용하므로 없음
	enum class GamepadButton : uint8_t
	{
		A,
		B,
		X,
		Y,
		LeftShoulder,
		RightShoulder,
		Back,
		Start,
		LeftStick,          // 스틱을 누름
		RightStick,
		DPadUp,
		DPadDown,
		DPadLeft,
		DPadRight,

		Count,
	};

	struct GamepadState
	{
		bool connected = false;
		bool buttons[static_cast<size_t>(GamepadButton::Count)]{};

		// -1 ~ 1. 양수: 오른쪽, 위쪽
		// 손을 떼도 정확히 가운데로 돌아오지 않는 만큼은 0으로 만든 값
		float leftX  = 0.0f;
		float leftY  = 0.0f;
		float rightX = 0.0f;
		float rightY = 0.0f;

		// 0 ~ 1. 1이면 끝까지 당김
		float leftTrigger  = 0.0f;
		float rightTrigger = 0.0f;

		bool IsDown(GamepadButton _button) const { return buttons[static_cast<size_t>(_button)]; }
	};

	constexpr uint32_t MaxGamepads = 4;

	// 지금은 Windows의 Xbox 호환 패드(XInput)만 지원. 다른 OS에서는 항상 연결되지 않은 상태
	// 연결되어 있지 않으면 false이고 _outState는 모두 0
	//
	// 값은 PollEvents나 WaitEvents를 부를 때 갱신되므로 한 프레임 안에서는 바뀌지 않음
	// 패드를 조작해도 WaitEvents가 깨어나지는 않으므로 게임 루프에서는 PollEvents를 사용할 것
	// 창에 포커스가 없어도 값이 들어옴. 다른 프로그램을 쓰는 동안 무시하려면 Window::IsFocused를 확인할 것
	bool GetGamepadState(uint32_t _index, GamepadState& _outState);
}
