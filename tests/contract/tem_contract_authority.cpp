// Thermal Emergency Manager -- contract cases.
// Copyright 2026 Summon Software Labs.
// Licensed under the Apache License, Version 2.0 (see LICENSE).

// Who may open a store, under which policy, and what is recorded about it.

#include "contract/world.hpp"

using namespace temtest;

TEM_TEST(a_rollover_is_recorded_as_one) {
  World world;
  TEM_REQUIRE_OK(world.durable().open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1"}));
  world.runtime->Shutdown();
  world.options.epoch = ControlEpoch::from_value(2);
  world.options.incarnation = ControllerIncarnation::from_value(7);
  TEM_REQUIRE_OK(world.open());
  world.runtime->Shutdown();
  StoreOpenOptions options;
  options.root = world.options.store_root;
  options.create_if_missing = false;
  auto store = DurableStore::Open(options);
  TEM_REQUIRE_OK(store);
  const JournalEntry& last = store.value()->snapshot().journal.back();
  TEM_REQUIRE(last.kind == JournalKind::StoreRecovered);
  const auto& recovered = std::get<StoreRecoveredPayload>(last.payload);
  TEM_CHECK(recovered.rollover);
  TEM_CHECK_EQ(std::uint64_t{1}, recovered.previous_epoch.value());
  TEM_CHECK_EQ(std::uint64_t{1}, recovered.previous_incarnation.value());
}

TEM_TEST(an_interrupted_creation_is_completed) {
  World world;
  world.durable();
  {
    // The first of the two commits that create a store; then the process died.
    StoreOpenOptions options;
    options.root = world.options.store_root;
    TEM_REQUIRE_OK(DurableStore::Open(options));
  }
  world.options.policy.generation = PolicyGeneration::from_value(3);
  world.options.policy.recovery_dwell = Duration::from_seconds(90);
  TEM_REQUIRE_OK(world.open());
  TEM_CHECK(!world.model().recovered_from_store);
  TEM_CHECK_EQ(std::uint64_t{3}, world.model().policy.generation.value());
}

TEM_TEST(a_policy_below_the_recorded_state_is_not_adopted) {
  World world;
  TEM_REQUIRE_OK(world.durable().open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1"}));
  TEM_REQUIRE_OK(world.facility("zone-b", {"zone-b/p1"}));
  world.runtime->Shutdown();
  RuntimeOptions before = world.options;
  world.options.adopt_policy_changes = true;
  world.options.policy.bounds.max_zones = 1;
  TEM_CHECK_REFUSED(world.open(), StatusCode::BoundsExceeded);
  world.options = before;
  TEM_REQUIRE_OK(world.open());
  TEM_CHECK_EQ(std::size_t{2}, world.model().zones.size());
}
