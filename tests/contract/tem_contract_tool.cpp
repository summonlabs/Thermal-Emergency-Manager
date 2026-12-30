// Thermal Emergency Manager -- contract cases.
// Copyright 2026 Summon Software Labs.
// Licensed under the Apache License, Version 2.0 (see LICENSE).

// The administration tool.

#include "contract/run_program.hpp"
#include "contract/world.hpp"

using namespace temtest;

TEM_TEST(an_inspection_leaves_a_foreign_folder_alone) {
  const Scratch scratch;
  std::filesystem::create_directories(scratch.path() / "notes");
  for (const std::string command : {"inspect", "verify"}) {
    Program program(scratch, PROGRAM_TEMCTL, {command, "--store", scratch.file("notes")},
                    Scratch::utf8(scratch.path()));
    TEM_CHECK_EQ(2, program.finish().code);
    TEM_CHECK(std::filesystem::is_empty(scratch.path() / "notes"));
  }
}
