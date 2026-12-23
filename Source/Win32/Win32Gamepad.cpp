#include "Win32/Win32Common.h"

#include <algorithm>

namespace Liminal::Win32
{
	namespace
	{
		float ToAxis(SHORT _value)
		{
			return std::max(static_cast<float>(_value) / 32767.0f, -1.0f);     // 최솟값은 -32768
		}
	}

	GamepadState ToGamepadState(const XINPUT_GAMEPAD& _gamepad)
	{
		struct ButtonBit
		{
			GamepadButton button;
			WORD          bit;
		};
		constexpr ButtonBit bits[] =
		{
			{ GamepadButton::A,             XINPUT_GAMEPAD_A },
			{ GamepadButton::B,             XINPUT_GAMEPAD_B },
			{ GamepadButton::X,             XINPUT_GAMEPAD_X },
			{ GamepadButton::Y,             XINPUT_GAMEPAD_Y },
			{ GamepadButton::LeftShoulder,  XINPUT_GAMEPAD_LEFT_SHOULDER },
			{ GamepadButton::RightShoulder, XINPUT_GAMEPAD_RIGHT_SHOULDER },
			{ GamepadButton::Back,          XINPUT_GAMEPAD_BACK },
			{ GamepadButton::Start,         XINPUT_GAMEPAD_START },
			{ GamepadButton::LeftStick,     XINPUT_GAMEPAD_LEFT_THUMB },
			{ GamepadButton::RightStick,    XINPUT_GAMEPAD_RIGHT_THUMB },
			{ GamepadButton::DPadUp,        XINPUT_GAMEPAD_DPAD_UP },
			{ GamepadButton::DPadDown,      XINPUT_GAMEPAD_DPAD_DOWN },
			{ GamepadButton::DPadLeft,      XINPUT_GAMEPAD_DPAD_LEFT },
			{ GamepadButton::DPadRight,     XINPUT_GAMEPAD_DPAD_RIGHT },
		};

		GamepadState state;
		state.connected = true;
		for (const ButtonBit& entry : bits)
		{
			state.buttons[static_cast<size_t>(entry.button)] = (_gamepad.wButtons & entry.bit) != 0;
		}

		state.leftX        = ToAxis(_gamepad.sThumbLX);
		state.leftY        = ToAxis(_gamepad.sThumbLY);
		state.rightX       = ToAxis(_gamepad.sThumbRX);
		state.rightY       = ToAxis(_gamepad.sThumbRY);
		state.leftTrigger  = static_cast<float>(_gamepad.bLeftTrigger) / 255.0f;
		state.rightTrigger = static_cast<float>(_gamepad.bRightTrigger) / 255.0f;
		return state;
	}
}

namespace Liminal::Platform
{
	static_assert(MaxGamepads == XUSER_MAX_COUNT);

	GamepadState ReadGamepad(uint32_t _index)
	{
		XINPUT_STATE state{};
		if (XInputGetState(_index, &state) != ERROR_SUCCESS)
		{
			return {};
		}
		return Win32::ToGamepadState(state.Gamepad);
	}
}
