#pragma once
#include <stdexcept>
#define REQUIRE(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)
