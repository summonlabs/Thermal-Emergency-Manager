// Thermal Emergency Manager -- contract cases.
// Copyright 2026 Summon Software Labs.
// Licensed under the Apache License, Version 2.0 (see LICENSE).

// Runs the cases of one contract program. "--case <name>" runs that case alone.

#include <string>
#include <vector>

#include "framework.hpp"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

int main(int argc, char** argv) {
#if defined(_WIN32)
  ::SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
  std::string filter;
  if (argc == 3 && std::string(argv[1]) == "--case") {
    filter = std::string("--filter=") + argv[2];
  }
  std::vector<char*> arguments{argv[0]};
  if (!filter.empty()) {
    arguments.push_back(filter.data());
  }
  return ::temtest::run_all(static_cast<int>(arguments.size()), arguments.data());
}
