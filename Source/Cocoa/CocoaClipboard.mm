#include "Cocoa/CocoaCommon.h"

namespace Liminal::Platform
{
	bool SetClipboardText(const char* _text)
	{
		@autoreleasepool
		{
			NSPasteboard* pasteboard = NSPasteboard.generalPasteboard;
			[pasteboard clearContents];
			return [pasteboard setString:Cocoa::ToNSString(_text) forType:NSPasteboardTypeString];
		}
	}

	std::string GetClipboardText()
	{
		@autoreleasepool
		{
			NSString*   text = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString];
			const char* utf8 = text.UTF8String;     // text가 nil이면 nullptr
			return utf8 != nullptr ? utf8 : "";
		}
	}
}
