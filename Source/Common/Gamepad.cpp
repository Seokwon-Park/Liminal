#include "Internal.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Liminal
{
	namespace
	{
		// 가운데로 보는 범위. XInput.h가 권장하는 값 (7849 / 32767, 8689 / 32767, 30 / 255)
		constexpr float LeftStickDeadzone  = 0.24f;
		constexpr float RightStickDeadzone = 0.265f;
		constexpr float TriggerDeadzone    = 0.12f;

		constexpr double ConnectionCheckInterval = 1.0;     // 초

		std::array<GamepadState, MaxGamepads> gamepads;
		double nextConnectionCheck = 0.0;

		// _deadzone부터 1까지를 0부터 1까지로 늘림. 경계를 넘는 순간 값이 튀지 않음
		float RemoveDeadzone(float _value, float _deadzone)
		{
			return std::clamp((_value - _deadzone) / (1.0f - _deadzone), 0.0f, 1.0f);
		}

		// 축마다 따로 자르면 대각선으로 밀 때 방향이 틀어지므로 가운데에서의 거리로 계산
		void RemoveStickDeadzone(float& _x, float& _y, float _deadzone)
		{
			const float length = std::sqrt(_x * _x + _y * _y);
			const float scale  = length > 0.0f ? RemoveDeadzone(length, _deadzone) / length : 0.0f;
			_x *= scale;
			_y *= scale;
		}
	}

	bool GetGamepadState(uint32_t _index, GamepadState& _outState)
	{
		_outState = _index < MaxGamepads ? gamepads[_index] : GamepadState{};
		return _outState.connected;
	}

	namespace Internal
	{
		void SetGamepad(uint32_t _index, GamepadState _state)
		{
			RemoveStickDeadzone(_state.leftX, _state.leftY, LeftStickDeadzone);
			RemoveStickDeadzone(_state.rightX, _state.rightY, RightStickDeadzone);
			_state.leftTrigger  = RemoveDeadzone(_state.leftTrigger, TriggerDeadzone);
			_state.rightTrigger = RemoveDeadzone(_state.rightTrigger, TriggerDeadzone);

			// 이벤트를 받은 와처가 상태를 조회할 수 있으므로 먼저 갱신
			const bool changed = _state.connected != gamepads[_index].connected;
			gamepads[_index] = _state;
			if (changed)
			{
				Event event{};
				event.type    = _state.connected ? EventType::GamepadConnected : EventType::GamepadDisconnected;
				event.gamepad = _index;
				PushEvent(event);
			}
		}

		void UpdateGamepads()
		{
			// 비어 있는 자리를 묻는 것은 연결된 패드를 읽는 것보다 느리므로 가끔만 확인
			const double now = GetTime();
			const bool checkConnection = now >= nextConnectionCheck;
			if (checkConnection)
			{
				nextConnectionCheck = now + ConnectionCheckInterval;
			}

			for (uint32_t i = 0; i < MaxGamepads; ++i)
			{
				if (gamepads[i].connected || checkConnection)
				{
					SetGamepad(i, Platform::ReadGamepad(i));
				}
			}
		}

		void ResetGamepads()
		{
			gamepads = {};
			nextConnectionCheck = 0.0;
		}
	}
}
