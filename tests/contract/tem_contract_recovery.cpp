// Thermal Emergency Manager -- contract cases.
// Copyright 2026 Summon Software Labs.
// Licensed under the Apache License, Version 2.0 (see LICENSE).

// What recovery needs, and that it can always be reached again.

#include "contract/world.hpp"

using namespace temtest;

namespace {

const OperatorRef kOperator{std::string("ops/oncall")};

// Windows of a few ticks.
void quick(World& world) {
  world.options.policy.recovery_dwell = Duration::from_seconds(10);
  world.options.policy.deescalation_dwell = Duration::from_seconds(10);
  world.options.policy.closure_dwell = Duration::from_seconds(10);
}

void cool(World& world, int ticks) {
  for (int round = 0; round < ticks; ++round) {
    world.step(both_probes(), 20'000);
  }
}

// An advisory excursion that cooled, with recovery begun.
void begin_recovery(World& world) {
  cool(world, 3);
  TEM_REQUIRE(world.model().lifecycle == Lifecycle::Stabilizing);
  TEM_REQUIRE_OK(world.runtime->BeginRecovery(world.token(), kOperator, world.now));
}

void start(World& world) {
  TEM_REQUIRE_OK(world.open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
}

ObligationId oblige(World& world) {
  ProtectedObligation advisory;
  advisory.ref = "obligation/one";
  advisory.protection = ProtectionClass::AdvisoryOptimization;
  advisory.forbidden_classes = mitigation_class_bit(MitigationClass::IsolateEquipment);
  auto id = world.runtime->RegisterObligation(world.token(), advisory);
  TEM_REQUIRE_OK(id);
  return id.value();
}

void report_status(World& world, ObligationId id) {
  TEM_REQUIRE_OK(world.runtime->ReportObligationStatus(world.token(), id,
                                                       ObligationStatus::Satisfied,
                                                       ExternalAuthorityRef{}, world.now));
}

}  // namespace

TEM_TEST(recovery_is_reached_again_from_nominal) {
  World world;
  quick(world);
  world.options.policy.verification_validity = Duration::from_seconds(120);
  start(world);
  const ObligationId id = oblige(world);
  world.now = base_time();
  report_status(world, id);
  world.step(both_probes(), 28'000);
  begin_recovery(world);
  cool(world, 3);
  TEM_REQUIRE(world.model().lifecycle == Lifecycle::Recovered);
  // The report of the obligation ages out, and the recovered state with it.
  while (world.model().lifecycle == Lifecycle::Recovered) {
    cool(world, 1);
  }
  TEM_CHECK(world.model().lifecycle == Lifecycle::Active);
  TEM_CHECK(world.model().severity == Severity::Nominal);
  report_status(world, id);
  begin_recovery(world);
  cool(world, 4);
  TEM_CHECK(world.model().lifecycle == Lifecycle::Recovered);
  TEM_REQUIRE_OK(world.runtime->CloseIncident(world.token(), kOperator, Disposition::Recovered,
                                              world.now));
}

TEM_TEST(an_operator_closes_an_incident_that_is_recovering) {
  World world;
  start(world);
  world.step(both_probes(), 28'000);
  begin_recovery(world);
  TEM_CHECK(lifecycle_transition_allowed(Lifecycle::Recovering, Lifecycle::Closed));
  TEM_REQUIRE_OK(world.runtime->CloseIncident(world.token(), kOperator, Disposition::OperatorClosed,
                                              world.now));
  TEM_CHECK(world.model().lifecycle == Lifecycle::Closed);
}

TEM_TEST(a_restored_recovered_state_can_be_closed) {
  World world;
  quick(world);
  world.durable();
  start(world);
  world.step(both_probes(), 28'000);
  begin_recovery(world);
  cool(world, 3);
  TEM_REQUIRE(world.model().lifecycle == Lifecycle::Recovered);
  world.runtime->Shutdown();
  TEM_REQUIRE_OK(world.open());
  cool(world, 1);
  TEM_CHECK_REFUSED(world.runtime->CloseIncident(world.token(), kOperator, Disposition::Recovered,
                                                 world.now),
                    StatusCode::GateNotSatisfied);  // it has to hold again
  cool(world, 2);
  TEM_REQUIRE_OK(world.runtime->CloseIncident(world.token(), kOperator, Disposition::Recovered,
                                              world.now));
}

TEM_TEST(a_zone_without_probes_is_incomplete_evidence) {
  World world;
  world.options.policy.escalate_on_evidence_loss = false;
  start(world);
  TEM_REQUIRE_OK(world.facility("zone-b", {}));
  world.step(both_probes(), 28'000);
  world.step(both_probes(), 20'000);
  TEM_CHECK(world.gate(RecoveryGate::EvidenceCompleteness) == GateResult::Unknown);
}

TEM_TEST(one_zone_does_not_resolve_what_another_needs) {
  World world;
  TEM_REQUIRE_OK(world.open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1"}));
  TEM_REQUIRE_OK(world.facility("zone-b", {"zone-b/p1"}));
  world.step({{"zone-a", "zone-a/p1"}, {"zone-b", "zone-b/p1"}}, 33'000);
  world.confirm(world.request(MitigationClass::DerateAccelerators, "zone-a").request.id);
  TEM_CHECK(world.gate(RecoveryGate::MitigationResolution) == GateResult::Failed);
  world.confirm(world.request(MitigationClass::DerateAccelerators, "zone-b").request.id);
  TEM_CHECK(world.gate(RecoveryGate::MitigationResolution) == GateResult::Passed);
}

TEM_TEST(a_shallow_confirmation_does_not_resolve_a_deeper_need) {
  World world;
  start(world);
  world.step(both_probes(), 33'000);
  world.confirm(world.request(MitigationClass::DerateAccelerators, "zone-a").request.id);
  world.step(both_probes(), 39'000);
  world.confirm(world.request(MitigationClass::DrainWorkload, "zone-a").request.id);
  TEM_CHECK(world.gate(RecoveryGate::MitigationResolution) == GateResult::Failed);
}

TEM_TEST(a_constraint_is_relaxed_for_an_open_incident_only) {
  World world;
  world.options.relaxation.relaxable_classes = 0x0F;
  start(world);
  const ObligationId id = oblige(world);
  world.step(both_probes(), 28'000);
  TEM_REQUIRE_OK(world.runtime->CloseIncident(world.token(), kOperator, Disposition::OperatorClosed,
                                              world.now));
  TEM_CHECK_REFUSED(
      world.runtime->RelaxConstraint(world.token(), id, MitigationClass::IsolateEquipment,
                                     ExternalAuthorityRef{std::string("ops/oncall")}, world.now),
      StatusCode::IncidentClosed);
}
