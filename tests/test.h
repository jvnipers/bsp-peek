#ifndef _INCLUDE_BSPPEEK_TESTS_TEST_H_
#define _INCLUDE_BSPPEEK_TESTS_TEST_H_

#include <cmath>
#include <cstdio>

inline int g_failed = 0;

#define CHECK(cond) \
	do \
	{ \
		if (!(cond)) \
		{ \
			++g_failed; \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

inline bool Near(float a, float b, float eps = 1e-3f)
{
	return std::fabs(a - b) <= eps;
}

#endif
