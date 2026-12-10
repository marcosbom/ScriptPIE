#pragma once
#include "Core/Hid.h"
namespace pie { HidServices windowsHidServices();std::shared_ptr<HidConnection> openWindowsHid(const HidConfig&,Location); }
