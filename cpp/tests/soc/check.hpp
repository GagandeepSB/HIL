#pragma once
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <typeinfo>
#ifndef _WIN32
#include <cxxabi.h>
#endif

#define REQUIRE(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

namespace soc_test {
// Report a failed assertion the way the production mains do: demangled
// exception type plus what() on stderr, exit 1 -- no abort, no core dump.
// The type prefix is part of the mutation-audit contract
// (tools/soc_mutation_audit.py checks stderr for std::runtime_error
// and for the failing condition text).
inline int report(const std::exception& error) {
    std::string name;
#ifndef _WIN32
    int status = 0;
    std::unique_ptr<char, decltype(&std::free)> demangled(
        abi::__cxa_demangle(typeid(error).name(), nullptr, nullptr, &status), &std::free);
    name = demangled ? demangled.get() : typeid(error).name();
#else
    name = typeid(error).name();
#endif
    std::cerr << name << ": " << error.what() << '\n';
    return 1;
}
} // namespace soc_test
