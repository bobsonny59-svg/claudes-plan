#pragma once

#include <cstdio>
#include <cstdlib>

inline int s_checks = 0;
#define CHECK(what) do { s_checks++; if (!(what)) { std::printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #what); std::exit(1); } } while (0)
