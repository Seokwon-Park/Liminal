#include "Win32/Win32Common.h"

#include <array>

namespace Liminal::Win32
{
	namespace
	{
		// 인덱스 = 스캔코드(8비트) | extended 비트(0x100)
		using Keymap = std::array<Key, 512>;

		constexpr Keymap CreateKeymap()
		{
			Keymap map{};   // 비어 있는 칸은 Key::Unknown(0)

			// 숫자 줄
			map[0x001] = Key::Escape;
			map[0x002] = Key::D1;
			map[0x003] = Key::D2;
			map[0x004] = Key::D3;
			map[0x005] = Key::D4;
			map[0x006] = Key::D5;
			map[0x007] = Key::D6;
			map[0x008] = Key::D7;
			map[0x009] = Key::D8;
			map[0x00A] = Key::D9;
			map[0x00B] = Key::D0;
			map[0x00C] = Key::Minus;
			map[0x00D] = Key::Equal;
			map[0x00E] = Key::Backspace;

			// QWERTY 줄
			map[0x00F] = Key::Tab;
			map[0x010] = Key::Q;
			map[0x011] = Key::W;
			map[0x012] = Key::E;
			map[0x013] = Key::R;
			map[0x014] = Key::T;
			map[0x015] = Key::Y;
			map[0x016] = Key::U;
			map[0x017] = Key::I;
			map[0x018] = Key::O;
			map[0x019] = Key::P;
			map[0x01A] = Key::LeftBracket;
			map[0x01B] = Key::RightBracket;
			map[0x01C] = Key::Enter;

			// ASDF 줄
			map[0x01D] = Key::LeftControl;
			map[0x01E] = Key::A;
			map[0x01F] = Key::S;
			map[0x020] = Key::D;
			map[0x021] = Key::F;
			map[0x022] = Key::G;
			map[0x023] = Key::H;
			map[0x024] = Key::J;
			map[0x025] = Key::K;
			map[0x026] = Key::L;
			map[0x027] = Key::Semicolon;
			map[0x028] = Key::Apostrophe;
			map[0x029] = Key::Grave;

			// ZXCV 줄
			map[0x02A] = Key::LeftShift;
			map[0x02B] = Key::Backslash;
			map[0x02C] = Key::Z;
			map[0x02D] = Key::X;
			map[0x02E] = Key::C;
			map[0x02F] = Key::V;
			map[0x030] = Key::B;
			map[0x031] = Key::N;
			map[0x032] = Key::M;
			map[0x033] = Key::Comma;
			map[0x034] = Key::Period;
			map[0x035] = Key::Slash;
			map[0x036] = Key::RightShift;
			map[0x038] = Key::LeftAlt;
			map[0x039] = Key::Space;
			map[0x03A] = Key::CapsLock;
			map[0x056] = Key::NonUSBackslash;

			// F1 - F24
			map[0x03B] = Key::F1;
			map[0x03C] = Key::F2;
			map[0x03D] = Key::F3;
			map[0x03E] = Key::F4;
			map[0x03F] = Key::F5;
			map[0x040] = Key::F6;
			map[0x041] = Key::F7;
			map[0x042] = Key::F8;
			map[0x043] = Key::F9;
			map[0x044] = Key::F10;
			map[0x057] = Key::F11;
			map[0x058] = Key::F12;
			map[0x064] = Key::F13;
			map[0x065] = Key::F14;
			map[0x066] = Key::F15;
			map[0x067] = Key::F16;
			map[0x068] = Key::F17;
			map[0x069] = Key::F18;
			map[0x06A] = Key::F19;
			map[0x06B] = Key::F20;
			map[0x06C] = Key::F21;
			map[0x06D] = Key::F22;
			map[0x06E] = Key::F23;
			map[0x076] = Key::F24;

			// 키패드
			map[0x037] = Key::KPMultiply;
			map[0x047] = Key::KP7;
			map[0x048] = Key::KP8;
			map[0x049] = Key::KP9;
			map[0x04A] = Key::KPSubtract;
			map[0x04B] = Key::KP4;
			map[0x04C] = Key::KP5;
			map[0x04D] = Key::KP6;
			map[0x04E] = Key::KPAdd;
			map[0x04F] = Key::KP1;
			map[0x050] = Key::KP2;
			map[0x051] = Key::KP3;
			map[0x052] = Key::KP0;
			map[0x053] = Key::KPDecimal;
			map[0x059] = Key::KPEqual;
			map[0x11C] = Key::KPEnter;
			map[0x135] = Key::KPDivide;

			// 스캔코드 0x45는 역사적인 이유로 Pause가 쓰고, NumLock에 extended가 붙음
			map[0x045] = Key::Pause;
			map[0x046] = Key::ScrollLock;
			map[0x145] = Key::NumLock;
			map[0x146] = Key::Pause;        // Ctrl+Pause
			map[0x137] = Key::PrintScreen;
			map[0x054] = Key::PrintScreen;  // Alt+PrintScreen

			// 방향키와 편집 키. extended가 없으면 같은 스캔코드의 키패드 키
			map[0x147] = Key::Home;
			map[0x148] = Key::Up;
			map[0x149] = Key::PageUp;
			map[0x14B] = Key::Left;
			map[0x14D] = Key::Right;
			map[0x14F] = Key::End;
			map[0x150] = Key::Down;
			map[0x151] = Key::PageDown;
			map[0x152] = Key::Insert;
			map[0x153] = Key::Delete;

			// 오른쪽 수정자 키, Win, 메뉴
			map[0x11D] = Key::RightControl;
			map[0x136] = Key::RightShift;   // 한중일 IME를 쓰면 extended가 붙어 올 수 있음
			map[0x138] = Key::RightAlt;
			map[0x15B] = Key::LeftSuper;
			map[0x15C] = Key::RightSuper;
			map[0x15D] = Key::Menu;

			// 한국어 키보드. 드라이버 설정에 따라 값이 다름
			// "한/영 = 오른쪽 Alt"로 설정된 드라이버에서는 RightAlt(0x138)로 옴
			map[0x072] = Key::Lang1;        // 한/영
			map[0x071] = Key::Lang2;        // 한자
			map[0x1F2] = Key::Lang1;
			map[0x1F1] = Key::Lang2;

			return map;
		}

		constexpr Keymap keymap = CreateKeymap();
	}

	Key ScancodeToKey(uint32_t _scancode)
	{
		return _scancode < keymap.size() ? keymap[_scancode] : Key::Unknown;
	}

	uint32_t VirtualKeyToScancode(UINT _virtualKey)
	{
		// MapVirtualKeyW가 extended를 빠뜨리거나 0을 돌려주는 키는 직접 지정
		switch (_virtualKey)
		{
		case VK_HOME:     return 0x147;
		case VK_UP:       return 0x148;
		case VK_PRIOR:    return 0x149;
		case VK_LEFT:     return 0x14B;
		case VK_RIGHT:    return 0x14D;
		case VK_END:      return 0x14F;
		case VK_DOWN:     return 0x150;
		case VK_NEXT:     return 0x151;
		case VK_INSERT:   return 0x152;
		case VK_DELETE:   return 0x153;
		case VK_NUMLOCK:  return 0x145;
		case VK_PAUSE:    return 0x045;
		case VK_RCONTROL: return 0x11D;
		case VK_RMENU:    return 0x138;
		default:          break;
		}

		// 상위 바이트의 0xE0 접두를 extended 비트로 바꿈
		const UINT mapped = MapVirtualKeyW(_virtualKey, MAPVK_VK_TO_VSC_EX);
		return (mapped & 0xFF) | ((mapped & 0xFF00) == 0xE000 ? KF_EXTENDED : 0);
	}

	Modifiers GetModifiers()
	{
		// GetKeyState: 최상위 비트 = 눌림, 최하위 비트 = 켜짐(토글)
		const auto isDown    = [](int _virtualKey) { return (GetKeyState(_virtualKey) & 0x8000) != 0; };
		const auto isToggled = [](int _virtualKey) { return (GetKeyState(_virtualKey) & 0x0001) != 0; };

		Modifiers mods = Mod::None;
		if (isDown(VK_SHIFT))                    { mods |= Mod::Shift; }
		if (isDown(VK_CONTROL))                  { mods |= Mod::Control; }
		if (isDown(VK_MENU))                     { mods |= Mod::Alt; }
		if (isDown(VK_LWIN) || isDown(VK_RWIN))  { mods |= Mod::Super; }
		if (isToggled(VK_CAPITAL))               { mods |= Mod::CapsLock; }
		if (isToggled(VK_NUMLOCK))               { mods |= Mod::NumLock; }
		return mods;
	}
}
