#include "TestFramework.h"
#include "Cocoa/CocoaCommon.h"

using namespace Liminal;

TEST(CocoaKey, Table)
{
	CHECK(Cocoa::KeycodeToKey(0x00) == Key::A);
	CHECK(Cocoa::KeycodeToKey(0x16) == Key::D6 && Cocoa::KeycodeToKey(0x17) == Key::D5);
	CHECK(Cocoa::KeycodeToKey(0x24) == Key::Enter && Cocoa::KeycodeToKey(0x4C) == Key::KPEnter);
	CHECK(Cocoa::KeycodeToKey(0x7E) == Key::Up);
	CHECK(Cocoa::KeycodeToKey(0x3F) == Key::Unknown);       // fn
	CHECK(Cocoa::KeycodeToKey(0xFFFF) == Key::Unknown);

	// 서로 다른 번호가 같은 키가 되면 안 됨
	std::vector<bool> used(static_cast<size_t>(Key::Count));
	for (uint16_t keycode = 0; keycode < 128; ++keycode)
	{
		const Key key = Cocoa::KeycodeToKey(keycode);
		CHECK(key == Key::Unknown || !used[static_cast<size_t>(key)]);
		used[static_cast<size_t>(key)] = true;
	}
}

TEST(CocoaKey, ModifierSides)
{
	constexpr uint64_t Shift = 1u << 17;
	constexpr uint64_t Left  = 0x0002;
	constexpr uint64_t Right = 0x0004;

	CHECK(Cocoa::FlagsToModifiers(Shift | (1u << 20) | (1u << 16)) == (Mod::Shift | Mod::Super | Mod::CapsLock));
	CHECK(Cocoa::IsModifierKey(Key::RightAlt) && !Cocoa::IsModifierKey(Key::CapsLock) && !Cocoa::IsModifierKey(Key::A));

	CHECK(Cocoa::IsModifierDown(Key::LeftShift, Shift | Left, false));
	CHECK(!Cocoa::IsModifierDown(Key::LeftShift, 0, true));

	// 양쪽을 누르고 있다가 왼쪽만 뗀 경우
	CHECK(!Cocoa::IsModifierDown(Key::LeftShift, Shift | Right, true));
	CHECK(Cocoa::IsModifierDown(Key::RightShift, Shift | Right, true));

	// 좌우 구분이 없는 입력
	CHECK(Cocoa::IsModifierDown(Key::LeftShift, Shift, false));
	CHECK(!Cocoa::IsModifierDown(Key::LeftShift, Shift, true));
}
