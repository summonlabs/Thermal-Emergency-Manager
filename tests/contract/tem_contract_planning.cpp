// Thermal Emergency Manager -- contract cases.
// Copyright 2026 Summon Software Labs.
// Licensed under the Apache License, Version 2.0 (see LICENSE).

// Which mitigations are requested, and which requests stay.

#include <algorithm>

#include "contract/world.hpp"

using namespace temtest;

namespace {

std::vector<std::uint32_t> requested(const World& world, MitigationClass cls) {
  std::vector<std::uint32_t> intensities;
  for (const MitigationRecord& record : world.model().requests) {
    if (record.request.cls == cls) {
      intensities.push_back(record.request.intensity.value());
    }
  }
  return intensities;
}

}  // namespace

TEM_TEST(a_silent_probe_does_not_hide_the_zone_from_the_plan) {
  World world;
  TEM_REQUIRE_OK(world.open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
  world.step({{"zone-a", "zone-a/p1"}}, 56'000);
  TEM_CHECK(world.model().severity == Severity::Catastrophic);
  TEM_CHECK(!requested(world, MitigationClass::DerateAccelerators).empty());
  TEM_CHECK(!requested(world, MitigationClass::DrainWorkload).empty());
}

TEM_TEST(a_request_is_kept_while_its_evidence_is_lost) {
  World world;
  TEM_REQUIRE_OK(world.open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
  world.step(both_probes(), 40'000);
  const MitigationRequestId id = world.request(MitigationClass::DrainWorkload, "zone-a").request.id;
  TEM_REQUIRE_OK(world.runtime->AcknowledgeRequest(world.token(), id, evidence_ref("a"), world.now));
  world.pass(60);
  TEM_REQUIRE_OK(world.tick());
  TEM_CHECK(world.model_state(id) == MitigationState::Acknowledged);
}

TEM_TEST(a_deeper_level_is_requested_after_a_confirmed_one) {
  World world;
  TEM_REQUIRE_OK(world.open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
  world.step(both_probes(), 33'000);
  world.confirm(world.request(MitigationClass::DerateAccelerators, "zone-a").request.id);
  world.step(both_probes(), 39'000);
  TEM_CHECK(requested(world, MitigationClass::DerateAccelerators) ==
            (std::vector<std::uint32_t>{3'000, 5'000}));
}

TEM_TEST(every_step_of_the_ladder_is_requested) {
  World world;
  TEM_REQUIRE_OK(world.open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
  for (std::int32_t temperature : {33'000, 39'000, 46'000, 56'000}) {
    world.step(both_probes(), temperature);
  }
  TEM_CHECK(requested(world, MitigationClass::DerateAccelerators) ==
            (std::vector<std::uint32_t>{3'000, 5'000, 7'000, 9'000}));
}

TEM_TEST(a_shared_power_domain_serves_every_zone_bound_to_it) {
  World world;
  TEM_REQUIRE_OK(world.open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1"}));
  TEM_REQUIRE_OK(world.facility("zone-b", {"zone-b/p1"}));
  for (const std::string zone : {"zone-a", "zone-b"}) {
    TargetBinding binding;
    binding.zone = zone_ref(zone);
    binding.power_domain = PowerDomainRef{std::string("power/shared")};
    TEM_REQUIRE_OK(world.runtime->RegisterTargetBinding(world.token(), binding));
  }
  MitigationRequestId first{};
  for (int round = 0; round < 2; ++round) {
    world.pass(10);
    TEM_REQUIRE_OK(world.sample("zone-a", "zone-a/p1", 22'000));
    TEM_REQUIRE_OK(world.sample("zone-b", "zone-b/p1", 46'000));
    TEM_REQUIRE_OK(world.tick());
    if (round == 0) {
      first = world.request(MitigationClass::ReducePower, "power/shared").request.id;
    }
  }
  TEM_CHECK(world.model_state(first) == MitigationState::Planned);
}

TEM_TEST(a_full_request_table_does_not_stop_the_decision) {
  World world;
  world.options.policy.bounds.max_requests_per_incident = 1;
  world.options.policy.bounds.max_requests_per_issue = 1;
  TEM_REQUIRE_OK(world.durable().open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
  for (std::int32_t temperature : {40'000, 46'000}) {
    world.pass(10);
    TEM_REQUIRE_OK(world.sample("zone-a", "zone-a/p1", temperature));
    TEM_REQUIRE_OK(world.sample("zone-a", "zone-a/p2", temperature));
    TEM_REQUIRE_OK(world.tick());
  }
  TEM_CHECK(world.model().severity == Severity::Emergency);
  world.runtime->Shutdown();
  TEM_REQUIRE_OK(world.open());
  TEM_CHECK(world.model().severity == Severity::Emergency);
}
