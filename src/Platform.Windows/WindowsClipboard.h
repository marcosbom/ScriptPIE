#pragma once
#include "Core/Clipboard.h"
#include <windows.h>

namespace pie {
std::shared_ptr<const ClipboardService> windowsClipboardService(HWND owner);
}
