#include "TestFramework.h"
#include "Internal.h"

#include <cmath>
#include <vector>

using namespace Liminal;

namespace
{
	// 실제 패드 대신 값을 직접 넣음
	// PollEvents를 부르면 실제 연결 상태로 덮어쓰므로 이벤트는 NextEvent로만 꺼냄
	struct FakeGamepad
	{
		GamepadState raw;

		FakeGamepad()
		{
			Internal::ResetGamepads();
			Internal::ClearEvents();
			raw.connected = true;
		}

		~FakeGamepad()
		{
			Internal::ResetGamepads();
			Internal::ClearEvents();
		}

		GamepadState Send(uint32_t _index = 0)
		{
			Internal::SetGamepad(_index, raw);
			GamepadState state;
			GetGamepadState(_index, state);
			return state;
		}
	};

	bool IsNear(float _a, float _b)
	{
		return std::abs(_a - _b) < 0.001f;
	}
}

TEST(Gamepad, ConnectAndDisconnect)
{
	FakeGamepad pad;
	pad.raw.buttons[static_cast<size_t>(GamepadButton::A)] = true;
	CHECK(pad.Send(2).IsDown(GamepadButton::A));
	pad.Send(2);                // 연결된 채로 값만 오면 이벤트가 없음
	pad.raw = {};
	CHECK(!pad.Send(2).IsDown(GamepadButton::A));

	Event event;
	REQUIRE(NextEvent(event));
	CHECK(event.type == EventType::GamepadConnected && event.gamepad == 2 && event.window == 0);
	REQUIRE(NextEvent(event));
	CHECK(event.type == EventType::GamepadDisconnected && event.gamepad == 2);
	CHECK(!NextEvent(event));

	GamepadState state;
	CHECK(!GetGamepadState(2, state) && !GetGamepadState(MaxGamepads, state));
}

TEST(Gamepad, StickDeadzone)
{
	FakeGamepad pad;
	pad.raw.leftX = 0.15f;
	pad.raw.leftY = -0.15f;
	GamepadState state = pad.Send();
	CHECK(state.leftX == 0.0f && state.leftY == 0.0f);

	// 끝까지 밀면 1, 범위를 막 벗어나면 0에 가까움
	pad.raw.leftX = 0.0f;
	pad.raw.leftY = -1.0f;
	CHECK(IsNear(pad.Send().leftY, -1.0f));
	pad.raw.leftY = -0.25f;
	state = pad.Send();
	CHECK(state.leftY < 0.0f && state.leftY > -0.05f);

	// 방향은 그대로이고 길이는 1을 넘지 않음
	pad.raw.rightX = 1.0f;
	pad.raw.rightY = 0.5f;
	state = pad.Send();
	CHECK(IsNear(state.rightY / state.rightX, 0.5f));
	CHECK(IsNear(std::sqrt(state.rightX * state.rightX + state.rightY * state.rightY), 1.0f));
}

TEST(Gamepad, TriggerDeadzone)
{
	FakeGamepad pad;
	pad.raw.leftTrigger  = 0.1f;
	pad.raw.rightTrigger = 1.0f;
	const GamepadState state = pad.Send();
	CHECK(state.leftTrigger == 0.0f && state.rightTrigger == 1.0f);
}
