#pragma once
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
inline int GFail = 0, GPass = 0;
#define CHECK(Cond, ...) do { if (Cond) { ++GPass; } else { ++GFail; std::printf("  FAIL %s:%d  ", __FILE_NAME__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
inline std::string ReadAll(const std::string& P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
#define TEST_MAIN_END std::printf("%d passed, %d failed\n", GPass, GFail); return GFail ? 1 : 0
