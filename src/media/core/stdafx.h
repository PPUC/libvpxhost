#pragma once

// Stands in for VPX's precompiled header when libvpxhost compiles VPX's
// src/media/MediaPlayer.cpp from the vpinball checkout: only what that file
// uses of it, the standard library and plog (PLOGE). This folder comes first on
// the include path of vpxhost::media, so "core/stdafx.h" finds this file.

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <deque>
#include <format>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <plog/Log.h>
