// Thermal Emergency Manager -- contract cases.
// Copyright 2026 Summon Software Labs.
// Licensed under the Apache License, Version 2.0 (see LICENSE).

// A tick replays by the rules it was decided by, whichever release wrote it.

#include "contract/world.hpp"
#include "tem/codec.hpp"

using namespace temtest;

namespace {

// Builds a state input by input, as a journal does.
struct Replay {
  DomainState state;

  Replay() {
    state.epoch = ControlEpoch::from_value(1);
    state.incarnation = ControllerIncarnation::from_value(1);
  }
  void add(JournalKind kind, JournalPayload payload, Timestamp at) {
    JournalEntry entry;
    entry.sequence = state.journal_sequence.next();
    entry.at = at;
    entry.epoch = state.epoch;
    entry.incarnation = state.incarnation;
    entry.revision_before = state.revision;
    entry.revision_after = state.revision.next();
    entry.incident = state.current_incident;
    entry.kind = kind;
    entry.payload = std::move(payload);
    TEM_REQUIRE_OK(apply(state, entry));
  }
  void sample(const std::string& probe, std::int32_t temperature, Timestamp at, std::uint64_t number) {
    add(JournalKind::EvidenceAdmitted,
        EvidenceAdmittedPayload{make_sample("zone-a", probe, temperature, at, number)}, at);
  }
};

// The payload of a tick as it stands in a store: a zone count below a byte that
// was zero until the rules were recorded in it.
JournalPayload recorded_tick(std::uint32_t raw) {
  codec::Writer writer;
  writer.u8(static_cast<std::uint8_t>(JournalKind::Tick));
  writer.u32(raw);
  codec::Reader reader(writer.bytes());
  JournalPayload payload;
  codec::decode(reader, payload);
  TEM_REQUIRE(reader.ok());
  return payload;
}

// A derating is requested for a hot zone, then one of its two probes falls silent.
MitigationState after_losing_a_probe(std::uint32_t raw) {
  Replay replay;
  const Timestamp start = base_time();
  replay.add(JournalKind::ZoneRegistered, ZoneRegisteredPayload{zone_ref("zone-a")}, start);
  for (const std::string probe : {"zone-a/p1", "zone-a/p2"}) {
    replay.add(JournalKind::ProbeRegistered,
               ProbeRegisteredPayload{zone_ref("zone-a"), ThermalProbeRef{probe}}, start);
    replay.sample(probe, 40'000, start, 1);
  }
  replay.add(JournalKind::IncidentOpened,
             IncidentOpenedPayload{zone_ref("zone-a"), Severity::Critical}, start);
  RequestsIssuedPayload issued;
  MitigationRequest request;
  request.id = replay.state.next_request_id;
  request.attempt = replay.state.next_attempt_id;
  request.command = replay.state.next_command_id;
  request.incident = replay.state.current_incident;
  request.epoch = replay.state.epoch;
  request.planned_revision = replay.state.revision.next();
  request.target = RequestTarget::for_zone(zone_ref("zone-a"));
  request.has_expiry = false;
  request.has_verification_deadline = false;
  issued.requests.push_back(request);
  replay.add(JournalKind::RequestsIssued, issued, start);
  const Timestamp later = start.checked_add(Duration::from_seconds(60)).value_or(start);
  // The remaining probe rises, so that the tick changes the state in any case.
  replay.sample("zone-a/p1", 46'000, later, 2);
  replay.add(JournalKind::Tick, recorded_tick(raw), later);
  return replay.state.incidents.front().requests.front().state;
}

}  // namespace

TEM_TEST(a_tick_of_the_first_release_replays_to_what_it_decided) {
  TEM_CHECK(after_losing_a_probe(1) == MitigationState::Abandoned);
}

TEM_TEST(a_tick_under_the_present_rules_keeps_the_request) {
  TEM_CHECK(after_losing_a_probe(1u | (1u << 24)) == MitigationState::Planned);
}

TEM_TEST(a_tick_under_unknown_rules_is_not_guessed) {
  codec::Writer writer;
  writer.u8(static_cast<std::uint8_t>(JournalKind::Tick));
  writer.u32(1u | (200u << 24));
  codec::Reader reader(writer.bytes());
  JournalPayload payload;
  codec::decode(reader, payload);
  TEM_REQUIRE(!reader.ok());
  TEM_CHECK(reader.error().code() == StatusCode::StoreVersionUnsupported);
}
