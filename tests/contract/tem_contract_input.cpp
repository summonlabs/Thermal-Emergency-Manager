// Thermal Emergency Manager -- contract cases.
// Copyright 2026 Summon Software Labs.
// Licensed under the Apache License, Version 2.0 (see LICENSE).

// What a load refuses is refused before it is stored.

#include "contract/world.hpp"

using namespace temtest;

namespace {

void require_opens(World& world) {
  TEM_REQUIRE_OK(world.sample("zone-a", "zone-a/p1", 22'000));
  world.runtime->Shutdown();
  TEM_REQUIRE_OK(world.open());
}

void start(World& world) {
  TEM_REQUIRE_OK(world.durable().open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
}

}  // namespace

TEM_TEST(a_reading_outside_the_range_is_refused) {
  World world;
  start(world);
  TEM_CHECK_REFUSED(world.sample("zone-a", "zone-a/p1", 250'001), StatusCode::ValueOutOfRange);
  ThermalSample rising = make_sample("zone-a", "zone-a/p1", 30'000, world.now, world.sequence++);
  rising.rate = MilliCelsiusPerMinute::from_value(600'001);
  TEM_CHECK_REFUSED(world.runtime->AdmitSample(world.token(), rising), StatusCode::ValueOutOfRange);
  require_opens(world);
}

TEM_TEST(a_reference_that_is_not_canonical_is_refused) {
  World world;
  start(world);
  for (const std::string text : {"zone a", "zone//b", "../zone"}) {
    TEM_CHECK(!world.runtime->RegisterZone(world.token(), zone_ref(text)).ok());
  }
  TEM_CHECK(!world.runtime->RegisterZone(world.token(), zone_ref(std::string(97, 'z'))).ok());
  require_opens(world);
}

TEM_TEST(an_intensity_above_the_whole_is_refused) {
  World world;
  start(world);
  world.step(both_probes(), 40'000);
  MitigationRequestDraft draft;
  draft.target = RequestTarget::for_zone(zone_ref("zone-a"));
  draft.intensity = BasisPoints::from_value(10'001);
  TEM_CHECK_REFUSED(world.runtime->IssueRequest(world.token(), draft, IssueOptions{}, world.now),
                    StatusCode::ValueOutOfRange);
  require_opens(world);
}

TEM_TEST(an_unknown_enumerator_is_refused) {
  World world;
  start(world);
  ProtectedObligation obligation;
  obligation.ref = "obligation/one";
  obligation.protection = ProtectionClass::AdvisoryOptimization;
  obligation.forbidden_classes = mitigation_class_bit(MitigationClass::DrainWorkload);
  auto registered = world.runtime->RegisterObligation(world.token(), obligation);
  TEM_REQUIRE_OK(registered);
  TEM_CHECK_REFUSED(
      world.runtime->ReportObligationStatus(world.token(), registered.value(),
                                            static_cast<ObligationStatus>(99),
                                            ExternalAuthorityRef{}, world.now),
      StatusCode::UnknownEnumValue);
  require_opens(world);
}

TEM_TEST(a_policy_outside_the_range_is_refused) {
  World world;
  world.durable();
  world.options.policy.extreme_rate = MilliCelsiusPerMinute::from_value(700'000);
  TEM_CHECK_REFUSED(world.open(), StatusCode::ValueOutOfRange);
  world.options.policy = ThermalPolicy{};
  world.options.policy.contradiction_tolerance = MilliCelsius::from_value(300'000);
  TEM_CHECK_REFUSED(world.open(), StatusCode::ValueOutOfRange);
}
