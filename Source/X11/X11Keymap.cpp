#include "X11/X11Common.h"

namespace Liminal::X11
{
	namespace
	{
		constexpr size_t TableSize = 256;

		// 리눅스 커널의 키 번호(evdev)를 USB HID 값으로 바꾸는 표
		// 번호의 출처: linux/input-event-codes.h (KEY_ESC = 1, KEY_1 = 2, ...)
		constexpr std::array<Key, TableSize> BuildTable()
		{
			std::array<Key, TableSize> table{};     // Key::Unknown으로 채워짐

			table[1]  = Key::Escape;
			table[2]  = Key::D1;
			table[3]  = Key::D2;
			table[4]  = Key::D3;
			table[5]  = Key::D4;
			table[6]  = Key::D5;
			table[7]  = Key::D6;
			table[8]  = Key::D7;
			table[9]  = Key::D8;
			table[10] = Key::D9;
			table[11] = Key::D0;
			table[12] = Key::Minus;
			table[13] = Key::Equal;
			table[14] = Key::Backspace;

			table[15] = Key::Tab;
			table[16] = Key::Q;
			table[17] = Key::W;
			table[18] = Key::E;
			table[19] = Key::R;
			table[20] = Key::T;
			table[21] = Key::Y;
			table[22] = Key::U;
			table[23] = Key::I;
			table[24] = Key::O;
			table[25] = Key::P;
			table[26] = Key::LeftBracket;
			table[27] = Key::RightBracket;
			table[28] = Key::Enter;

			table[29] = Key::LeftControl;
			table[30] = Key::A;
			table[31] = Key::S;
			table[32] = Key::D;
			table[33] = Key::F;
			table[34] = Key::G;
			table[35] = Key::H;
			table[36] = Key::J;
			table[37] = Key::K;
			table[38] = Key::L;
			table[39] = Key::Semicolon;
			table[40] = Key::Apostrophe;
			table[41] = Key::Grave;

			table[42] = Key::LeftShift;
			table[43] = Key::Backslash;
			table[44] = Key::Z;
			table[45] = Key::X;
			table[46] = Key::C;
			table[47] = Key::V;
			table[48] = Key::B;
			table[49] = Key::N;
			table[50] = Key::M;
			table[51] = Key::Comma;
			table[52] = Key::Period;
			table[53] = Key::Slash;
			table[54] = Key::RightShift;

			table[55] = Key::KPMultiply;
			table[56] = Key::LeftAlt;
			table[57] = Key::Space;
			table[58] = Key::CapsLock;

			table[59] = Key::F1;
			table[60] = Key::F2;
			table[61] = Key::F3;
			table[62] = Key::F4;
			table[63] = Key::F5;
			table[64] = Key::F6;
			table[65] = Key::F7;
			table[66] = Key::F8;
			table[67] = Key::F9;
			table[68] = Key::F10;
			table[87] = Key::F11;
			table[88] = Key::F12;

			table[69] = Key::NumLock;
			table[70] = Key::ScrollLock;
			table[71] = Key::KP7;
			table[72] = Key::KP8;
			table[73] = Key::KP9;
			table[74] = Key::KPSubtract;
			table[75] = Key::KP4;
			table[76] = Key::KP5;
			table[77] = Key::KP6;
			table[78] = Key::KPAdd;
			table[79] = Key::KP1;
			table[80] = Key::KP2;
			table[81] = Key::KP3;
			table[82] = Key::KP0;
			table[83] = Key::KPDecimal;
			table[86] = Key::NonUSBackslash;

			table[96]  = Key::KPEnter;
			table[97]  = Key::RightControl;
			table[98]  = Key::KPDivide;
			table[99]  = Key::PrintScreen;
			table[100] = Key::RightAlt;

			table[102] = Key::Home;
			table[103] = Key::Up;
			table[104] = Key::PageUp;
			table[105] = Key::Left;
			table[106] = Key::Right;
			table[107] = Key::End;
			table[108] = Key::Down;
			table[109] = Key::PageDown;
			table[110] = Key::Insert;
			table[111] = Key::Delete;

			table[116] = Key::Power;
			table[117] = Key::KPEqual;
			table[119] = Key::Pause;
			table[122] = Key::Lang1;        // KEY_HANGEUL
			table[123] = Key::Lang2;        // KEY_HANJA
			table[125] = Key::LeftSuper;
			table[126] = Key::RightSuper;
			table[127] = Key::Menu;         // KEY_COMPOSE

			for (size_t i = 0; i < 12; ++i)
			{
				table[183 + i] = static_cast<Key>(static_cast<size_t>(Key::F13) + i);
			}
			return table;
		}

		constexpr std::array<Key, TableSize> table = BuildTable();
	}

	Key KeycodeToKey(uint32_t _keycode)
	{
		// X 서버의 keycode는 커널 번호에 8을 더한 값
		const uint32_t evdev = _keycode - 8;
		return _keycode >= 8 && evdev < TableSize ? table[evdev] : Key::Unknown;
	}

	Modifiers StateToModifiers(uint32_t _state)
	{
		struct MaskPair
		{
			uint32_t  mask;
			Modifiers mod;
		};
		constexpr MaskPair pairs[] =
		{
			{ ShiftMask,   Mod::Shift },
			{ ControlMask, Mod::Control },
			{ Mod1Mask,    Mod::Alt },
			{ Mod4Mask,    Mod::Super },
			{ LockMask,    Mod::CapsLock },
			{ Mod2Mask,    Mod::NumLock },
		};

		Modifiers mods = Mod::None;
		for (const MaskPair& pair : pairs)
		{
			if ((_state & pair.mask) != 0)
			{
				mods |= pair.mod;
			}
		}
		return mods;
	}
}
