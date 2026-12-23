#include "Cocoa/CocoaCommon.h"

#include <array>

namespace Liminal::Cocoa
{
	namespace
	{
		constexpr size_t TableSize = 128;

		// 맥의 키 번호를 USB HID 값으로 바꾸는 표
		// 번호의 출처: Carbon의 HIToolbox/Events.h (kVK_ANSI_A = 0x00, kVK_ANSI_S = 0x01, ...)
		constexpr std::array<Key, TableSize> BuildTable()
		{
			std::array<Key, TableSize> table{};     // Key::Unknown으로 채워짐

			table[0x00] = Key::A;
			table[0x01] = Key::S;
			table[0x02] = Key::D;
			table[0x03] = Key::F;
			table[0x04] = Key::H;
			table[0x05] = Key::G;
			table[0x06] = Key::Z;
			table[0x07] = Key::X;
			table[0x08] = Key::C;
			table[0x09] = Key::V;
			table[0x0A] = Key::NonUSBackslash;
			table[0x0B] = Key::B;
			table[0x0C] = Key::Q;
			table[0x0D] = Key::W;
			table[0x0E] = Key::E;
			table[0x0F] = Key::R;
			table[0x10] = Key::Y;
			table[0x11] = Key::T;

			table[0x12] = Key::D1;
			table[0x13] = Key::D2;
			table[0x14] = Key::D3;
			table[0x15] = Key::D4;
			table[0x16] = Key::D6;
			table[0x17] = Key::D5;
			table[0x18] = Key::Equal;
			table[0x19] = Key::D9;
			table[0x1A] = Key::D7;
			table[0x1B] = Key::Minus;
			table[0x1C] = Key::D8;
			table[0x1D] = Key::D0;

			table[0x1E] = Key::RightBracket;
			table[0x1F] = Key::O;
			table[0x20] = Key::U;
			table[0x21] = Key::LeftBracket;
			table[0x22] = Key::I;
			table[0x23] = Key::P;
			table[0x24] = Key::Enter;
			table[0x25] = Key::L;
			table[0x26] = Key::J;
			table[0x27] = Key::Apostrophe;
			table[0x28] = Key::K;
			table[0x29] = Key::Semicolon;
			table[0x2A] = Key::Backslash;
			table[0x2B] = Key::Comma;
			table[0x2C] = Key::Slash;
			table[0x2D] = Key::N;
			table[0x2E] = Key::M;
			table[0x2F] = Key::Period;
			table[0x30] = Key::Tab;
			table[0x31] = Key::Space;
			table[0x32] = Key::Grave;
			table[0x33] = Key::Backspace;
			table[0x35] = Key::Escape;

			table[0x36] = Key::RightSuper;      // Command
			table[0x37] = Key::LeftSuper;
			table[0x38] = Key::LeftShift;
			table[0x39] = Key::CapsLock;
			table[0x3A] = Key::LeftAlt;         // Option
			table[0x3B] = Key::LeftControl;
			table[0x3C] = Key::RightShift;
			table[0x3D] = Key::RightAlt;
			table[0x3E] = Key::RightControl;

			table[0x41] = Key::KPDecimal;
			table[0x43] = Key::KPMultiply;
			table[0x45] = Key::KPAdd;
			table[0x47] = Key::NumLock;         // Clear
			table[0x4B] = Key::KPDivide;
			table[0x4C] = Key::KPEnter;
			table[0x4E] = Key::KPSubtract;
			table[0x51] = Key::KPEqual;
			table[0x52] = Key::KP0;
			table[0x53] = Key::KP1;
			table[0x54] = Key::KP2;
			table[0x55] = Key::KP3;
			table[0x56] = Key::KP4;
			table[0x57] = Key::KP5;
			table[0x58] = Key::KP6;
			table[0x59] = Key::KP7;
			table[0x5B] = Key::KP8;
			table[0x5C] = Key::KP9;

			table[0x7A] = Key::F1;
			table[0x78] = Key::F2;
			table[0x63] = Key::F3;
			table[0x76] = Key::F4;
			table[0x60] = Key::F5;
			table[0x61] = Key::F6;
			table[0x62] = Key::F7;
			table[0x64] = Key::F8;
			table[0x65] = Key::F9;
			table[0x6D] = Key::F10;
			table[0x67] = Key::F11;
			table[0x6F] = Key::F12;
			table[0x69] = Key::F13;
			table[0x6B] = Key::F14;
			table[0x71] = Key::F15;
			table[0x6A] = Key::F16;
			table[0x40] = Key::F17;
			table[0x4F] = Key::F18;
			table[0x50] = Key::F19;
			table[0x5A] = Key::F20;

			table[0x6E] = Key::Menu;
			table[0x72] = Key::Insert;          // Help
			table[0x73] = Key::Home;
			table[0x74] = Key::PageUp;
			table[0x75] = Key::Delete;
			table[0x77] = Key::End;
			table[0x79] = Key::PageDown;
			table[0x7B] = Key::Left;
			table[0x7C] = Key::Right;
			table[0x7D] = Key::Down;
			table[0x7E] = Key::Up;

			table[0x66] = Key::Lang2;           // 일본어 키보드의 英数
			table[0x68] = Key::Lang1;           // 일본어 키보드의 かな
			return table;
		}
		constexpr std::array<Key, TableSize> table = BuildTable();

		// NSEventModifierFlags의 값. 왼쪽과 오른쪽 키를 합친 상태
		constexpr uint64_t FlagCapsLock = 1u << 16;
		constexpr uint64_t FlagShift    = 1u << 17;
		constexpr uint64_t FlagControl  = 1u << 18;
		constexpr uint64_t FlagOption   = 1u << 19;
		constexpr uint64_t FlagCommand  = 1u << 20;

		struct ModifierBits
		{
			uint64_t shared;    // 어느 쪽이든 눌려 있으면 켜짐
			uint64_t left;      // 아래 16비트에는 키마다 따로 있음 (IOKit의 IOLLEvent.h, NX_DEVICELSHIFTKEYMASK 등)
			uint64_t right;
		};

		// 수정자 키가 아니면 shared가 0
		ModifierBits GetModifierBits(Key _key)
		{
			switch (_key)
			{
			case Key::LeftShift:
			case Key::RightShift:   return { FlagShift, 0x0002, 0x0004 };
			case Key::LeftControl:
			case Key::RightControl: return { FlagControl, 0x0001, 0x2000 };
			case Key::LeftAlt:
			case Key::RightAlt:     return { FlagOption, 0x0020, 0x0040 };
			case Key::LeftSuper:
			case Key::RightSuper:   return { FlagCommand, 0x0008, 0x0010 };
			default:                return {};
			}
		}
	}

	Key KeycodeToKey(uint16_t _keycode)
	{
		return _keycode < TableSize ? table[_keycode] : Key::Unknown;
	}

	Modifiers FlagsToModifiers(uint64_t _flags)
	{
		Modifiers mods = Mod::None;
		if ((_flags & FlagShift) != 0)
		{
			mods |= Mod::Shift;
		}
		if ((_flags & FlagControl) != 0)
		{
			mods |= Mod::Control;
		}
		if ((_flags & FlagOption) != 0)
		{
			mods |= Mod::Alt;
		}
		if ((_flags & FlagCommand) != 0)
		{
			mods |= Mod::Super;
		}
		if ((_flags & FlagCapsLock) != 0)
		{
			mods |= Mod::CapsLock;
		}
		return mods;
	}

	bool IsModifierKey(Key _key)
	{
		return GetModifierBits(_key).shared != 0;
	}

	bool IsModifierDown(Key _key, uint64_t _flags, bool _wasDown)
	{
		const ModifierBits bits = GetModifierBits(_key);
		if ((_flags & bits.shared) == 0)
		{
			return false;
		}

		// 원격 제어 프로그램 등이 만든 입력에는 좌우 구분이 없을 수 있음. 바뀌었다는 것만 알 수 있으므로 뒤집음
		if ((_flags & (bits.left | bits.right)) == 0)
		{
			return !_wasDown;
		}

		const bool isLeft = _key == Key::LeftShift || _key == Key::LeftControl || _key == Key::LeftAlt || _key == Key::LeftSuper;
		return (_flags & (isLeft ? bits.left : bits.right)) != 0;
	}
}
