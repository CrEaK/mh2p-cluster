/*
 * qnx65_cxx_compat.h - forced include for the C++ files of maneuver_render
 * when built with the QNX 6.5 headers and GCC 4.9 (see Makefile). The QNX
 * math.h defines isfinite as a macro and libstdc++ then offers no
 * std::isfinite; the scene code uses std::isfinite. Provide it.
 *
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
#ifndef MH2P_QNX65_CXX_COMPAT_H
#define MH2P_QNX65_CXX_COMPAT_H
#ifdef __cplusplus
#include <cmath>
#ifdef isfinite
#undef isfinite
#endif
static inline bool isfinite(float x) { return __builtin_isfinite(x); }
static inline bool isfinite(double x) { return __builtin_isfinite(x); }
namespace std {
using ::isfinite;
using ::fmaxf;
using ::fminf;
using ::hypotf;
}
#endif
#endif
