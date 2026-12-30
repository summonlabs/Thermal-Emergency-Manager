// Thermal Emergency Manager -- contract cases.
// Copyright 2026 Summon Software Labs.
// Licensed under the Apache License, Version 2.0 (see LICENSE).

// A refused mutation changes nothing: the live state stays what the journal
// replays to, and the store opens again.

#include "contract/world.hpp"

using namespace temtest;

namespace {

void require_consistent(World& world) {
  TEM_REQUIRE_OK(world.runtime->VerifyReplay());
  world.runtime->Shutdown();
  TEM_REQUIRE_OK(world.open());
  TEM_REQUIRE_OK(world.runtime->VerifyReplay());
}

}  // namespace

TEM_TEST(a_refused_registration_leaves_a_store_that_opens) {
  World world;
  TEM_REQUIRE_OK(world.durable().open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1"}));
  const StateRevision revision = world.token().expected_revision;
  TEM_CHECK_REFUSED(world.runtime->RegisterZone(world.token(), zone_ref("zone-a")),
                    StatusCode::DuplicateElement);
  TEM_CHECK_EQ(revision.value(), world.token().expected_revision.value());
  // The next accepted mutation is what used to seal the damage.
  TEM_REQUIRE_OK(world.runtime->RegisterZone(world.token(), zone_ref("zone-b")));
  require_consistent(world);
}

TEM_TEST(an_answer_for_an_unknown_request_changes_nothing) {
  World world;
  TEM_REQUIRE_OK(world.durable().open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
  world.step(both_probes(), 40'000);
  const StateRevision revision = world.token().expected_revision;
  const auto id = MitigationRequestId::from_value(4711);
  TEM_CHECK_REFUSED(world.runtime->AcknowledgeRequest(world.token(), id, evidence_ref("a"), world.now),
                    StatusCode::RequestNotFound);
  TEM_CHECK_REFUSED(world.runtime->AbandonRequest(world.token(), id, world.now),
                    StatusCode::RequestNotFound);
  TEM_CHECK_EQ(revision.value(), world.token().expected_revision.value());
  world.step(both_probes(), 41'000);
  require_consistent(world);
}

TEM_TEST(a_full_table_refuses_without_a_trace) {
  World world;
  world.options.policy.bounds.max_zones = 1;
  TEM_REQUIRE_OK(world.durable().open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1"}));
  TEM_CHECK_REFUSED(world.runtime->RegisterZone(world.token(), zone_ref("zone-b")),
                    StatusCode::ResourceExhausted);
  TEM_REQUIRE_OK(world.sample("zone-a", "zone-a/p1", 22'000));
  require_consistent(world);
}
