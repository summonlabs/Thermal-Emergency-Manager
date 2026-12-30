// Thermal Emergency Manager -- contract cases.
// Copyright 2026 Summon Software Labs.
// Licensed under the Apache License, Version 2.0 (see LICENSE).

// Which generation of a store is opened, and what is never overwritten.

#include <cstdlib>
#include <fstream>

#include "contract/world.hpp"
#include "tem/codec.hpp"

using namespace temtest;

namespace {

StoreOpenOptions existing(const World& world) {
  StoreOpenOptions options;
  options.root = world.options.store_root;
  options.create_if_missing = false;
  return options;
}

std::filesystem::path newest_slot(const World& world) {
  const SlotInfo first = inspect_slot(slot_path(world.options.store_root, 0), 1u << 24);
  const SlotInfo second = inspect_slot(slot_path(world.options.store_root, 1), 1u << 24);
  TEM_REQUIRE(first.valid && second.valid);
  return slot_path(world.options.store_root, first.commit < second.commit ? 1 : 0);
}

void fill(World& world) {
  TEM_REQUIRE_OK(world.durable().open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1"}));
}

}  // namespace

TEM_TEST(a_normal_opening_reports_no_fallback) {
  World world;
  fill(world);
  // One commit more each time, so that each slot is the newest once.
  for (int round = 0; round < 2; ++round) {
    world.pass(10);
    TEM_REQUIRE_OK(world.sample("zone-a", "zone-a/p1", 22'000));
    world.runtime->Shutdown();
    {
      auto store = DurableStore::Open(existing(world));
      TEM_REQUIRE_OK(store);
      TEM_CHECK(!store.value()->open_report().previous_generation_recovered);
      TEM_CHECK_EQ(std::string("loaded the latest complete generation"),
                   store.value()->open_report().detail);
    }
    TEM_REQUIRE_OK(world.open());
    world.pass(10);
    TEM_REQUIRE_OK(world.sample("zone-a", "zone-a/p1", 22'000));
  }
}

TEM_TEST(a_slot_of_a_later_version_is_not_replaced) {
  World world;
  fill(world);
  world.runtime->Shutdown();
  const std::string slot = Scratch::utf8(newest_slot(world));
  std::string bytes = file_bytes(slot);
  bytes[8] = 2;
  const std::vector<std::uint8_t> header(bytes.begin(), bytes.begin() + 44);
  const std::uint32_t crc = codec::crc32c(header);
  for (std::size_t index = 0; index < 4; ++index) {
    bytes[44 + index] = static_cast<char>((crc >> (8 * index)) & 0xFFu);
  }
  TEM_REQUIRE(put_bytes(slot, bytes));
  TEM_CHECK_REFUSED(world.open(), StatusCode::StoreVersionUnsupported);
  TEM_CHECK(file_bytes(slot) == bytes);
}

TEM_TEST(looking_for_a_store_leaves_nothing_behind) {
  World world;
  world.durable();
  std::filesystem::create_directories(world.options.store_root);
  TEM_CHECK_REFUSED(DurableStore::Open(existing(world)), StatusCode::StoreNotFound);
  TEM_CHECK(std::filesystem::is_empty(world.options.store_root));
}

#if defined(_WIN32)
TEM_TEST(a_slot_somebody_holds_is_not_taken_for_a_damaged_one) {
  World world;
  fill(world);
  const CommitSequence commit = world.model().commit_sequence;
  world.runtime->Shutdown();
  const std::filesystem::path slot = newest_slot(world);
  const HANDLE held = ::CreateFileW(slot.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
  TEM_REQUIRE(held != INVALID_HANDLE_VALUE);
  {
    const auto answer = DurableStore::Open(existing(world));
    TEM_CHECK_REFUSED(answer, StatusCode::StoreIoError);
  }
  ::CloseHandle(held);
  TEM_REQUIRE_OK(world.open());
  TEM_CHECK_EQ(commit.value() + 1, world.model().commit_sequence.value());
}

TEM_TEST(a_linked_root_is_refused) {
  World world;
  world.durable();
  const std::filesystem::path target = world.scratch.path() / "target";
  std::filesystem::create_directories(target);
  const std::string command = "cmd /c mklink /J \"" + Scratch::utf8(world.options.store_root) +
                              "\" \"" + Scratch::utf8(target) + "\" >nul 2>&1";
  TEM_REQUIRE(std::system(command.c_str()) == 0);
  TEM_CHECK_REFUSED(world.open(), StatusCode::StorePathInvalid);
  TEM_CHECK(std::filesystem::is_empty(target));
}
#endif
