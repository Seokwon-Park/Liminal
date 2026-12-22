#pragma once

#include <cstdint>

namespace Liminal
{
	// 물리 키 위치. 값은 USB HID Usage Page 0x07 (Keyboard/Keypad)
	// 키보드 배열이 달라도 같은 자리의 키는 같은 값. 이름은 미국 배열 기준
	enum class Key : uint16_t
	{
		Unknown = 0,

		A = 0x04, B, C, D, E, F, G, H, I, J, K, L, M,
		N, O, P, Q, R, S, T, U, V, W, X, Y, Z,                              // Z = 0x1D

		D1 = 0x1E, D2, D3, D4, D5, D6, D7, D8, D9, D0,                      // D0 = 0x27

		Enter = 0x28, Escape, Backspace, Tab, Space,                        // Space = 0x2C
		Minus = 0x2D, Equal, LeftBracket, RightBracket, Backslash,
		NonUSHash, Semicolon, Apostrophe, Grave, Comma, Period, Slash,      // Slash = 0x38
		CapsLock = 0x39,

		F1 = 0x3A, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,           // F12 = 0x45

		PrintScreen = 0x46, ScrollLock, Pause, Insert, Home, PageUp,
		Delete, End, PageDown, Right, Left, Down, Up,                       // Up = 0x52

		NumLock = 0x53, KPDivide, KPMultiply, KPSubtract, KPAdd, KPEnter,
		KP1, KP2, KP3, KP4, KP5, KP6, KP7, KP8, KP9, KP0, KPDecimal,        // KPDecimal = 0x63

		NonUSBackslash = 0x64, Menu, Power, KPEqual,                        // KPEqual = 0x67
		F13 = 0x68, F14, F15, F16, F17, F18, F19, F20, F21, F22, F23, F24,  // F24 = 0x73

		Lang1 = 0x90,   // 한/영
		Lang2 = 0x91,   // 한자

		LeftControl = 0xE0, LeftShift, LeftAlt, LeftSuper,
		RightControl, RightShift, RightAlt, RightSuper,                     // RightSuper = 0xE7

		Count,
	};

	enum class MouseButton : uint8_t
	{
		Left,
		Right,
		Middle,
		X1,     // 뒤로
		X2,     // 앞으로

		Count,
	};

	// Mod 값을 비트 OR로 조합
	using Modifiers = uint8_t;
	namespace Mod
	{
		enum : Modifiers
		{
			None     = 0,
			Shift    = 1 << 0,
			Control  = 1 << 1,
			Alt      = 1 << 2,
			Super    = 1 << 3,
			CapsLock = 1 << 4,  // 눌림이 아니라 켜짐 상태
			NumLock  = 1 << 5,  // 눌림이 아니라 켜짐 상태
		};
	}
}
