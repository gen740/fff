#pragma once
// Optional source-compatibility include. Enable with -Icompat -Iinclude.
#if defined(FASTFLOAT_ALLOWS_LEADING_PLUS) && !defined(FFF_DEFAULT_PLUS)
#define FFF_DEFAULT_PLUS
#endif
#if defined(FASTFLOAT_SKIP_WHITE_SPACE) && !defined(FFF_DEFAULT_SKIP_SPACE)
#define FFF_DEFAULT_SKIP_SPACE
#endif
#include <fff/fff.h>
namespace fast_float = fff;
