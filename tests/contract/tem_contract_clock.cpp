// Thermal Emergency Manager -- contract cases.
// Copyright 2026 Summon Software Labs.
// Licensed under the Apache License, Version 2.0 (see LICENSE).

// One clock that only advances, and the windows measured on it.

#include "contract/world.hpp"

using namespace temtest;

TEM_TEST(an_answer_never_turns_the_clock_back) {
  World world;
  TEM_REQUIRE_OK(world.open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
  world.step(both_probes(), 40'000);
  const MitigationRequestId id =
      world.request(MitigationClass::DerateAccelerators, "zone-a").request.id;
  const Timestamp earlier = base_time();
  TEM_CHECK_REFUSED(world.runtime->AcknowledgeRequest(world.token(), id, evidence_ref("a"), earlier),
                    StatusCode::PreconditionFailed);
  TEM_REQUIRE_OK(world.runtime->AcknowledgeRequest(world.token(), id, evidence_ref("a"), world.now));
  TEM_CHECK_REFUSED(world.runtime->VerifyRequest(world.token(), id, evidence_ref("v"), earlier),
                    StatusCode::PreconditionFailed);
  TEM_CHECK_REFUSED(world.runtime->FailRequest(world.token(), id, FailureCode::ExternalFailure, 1,
                                               earlier),
                    StatusCode::PreconditionFailed);
  TEM_CHECK_REFUSED(world.runtime->AbandonRequest(world.token(), id, earlier),
                    StatusCode::PreconditionFailed);
}

TEM_TEST(a_relaxation_never_turns_the_clock_back) {
  World world;
  world.options.relaxation.relaxable_classes = 0x0F;
  TEM_REQUIRE_OK(world.open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
  ProtectedObligation advisory;
  advisory.ref = "obligation/one";
  advisory.protection = ProtectionClass::AdvisoryOptimization;
  advisory.forbidden_classes = mitigation_class_bit(MitigationClass::DrainWorkload);
  auto id = world.runtime->RegisterObligation(world.token(), advisory);
  TEM_REQUIRE_OK(id);
  world.step(both_probes(), 40'000);
  const ExternalAuthorityRef authority{std::string("ops/oncall")};
  TEM_CHECK_REFUSED(world.runtime->RelaxConstraint(world.token(), id.value(),
                                                   MitigationClass::DrainWorkload, authority,
                                                   base_time()),
                    StatusCode::PreconditionFailed);
  TEM_REQUIRE_OK(world.runtime->RelaxConstraint(world.token(), id.value(),
                                                MitigationClass::DrainWorkload, authority,
                                                world.now));
  TEM_CHECK_REFUSED(world.runtime->ReimposeConstraint(world.token(), id.value(), base_time()),
                    StatusCode::PreconditionFailed);
}

TEM_TEST(a_request_without_instants_gets_the_windows_of_the_policy) {
  World world;
  ScriptedTransport transport;
  world.options.transport = &transport;
  TEM_REQUIRE_OK(world.open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
  world.step(both_probes(), 40'000);
  MitigationRequestDraft draft;
  draft.target = RequestTarget::for_zone(zone_ref("zone-a"));
  draft.intensity = BasisPoints::from_value(8'000);
  auto issued = world.runtime->IssueRequest(world.token(), draft, IssueOptions{}, world.now);
  TEM_REQUIRE_OK(issued);
  TEM_CHECK_EQ(world.now.unix_nanos() + world.options.policy.request_validity.nanos(),
               issued.value().expires_at.unix_nanos());
  world.step(both_probes(), 40'000);
  TEM_CHECK(world.model_state(issued.value().id) == MitigationState::Acknowledged);
}
