// Thermal Emergency Manager -- contract cases.
// Copyright 2026 Summon Software Labs.
// Licensed under the Apache License, Version 2.0 (see LICENSE).

#ifndef TEM_TESTS_CONTRACT_WORLD_HPP
#define TEM_TESTS_CONTRACT_WORLD_HPP

// A runtime with a facility the case describes and a clock the case sets.

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "contract/scratch.hpp"
#include "framework.hpp"
#include "support.hpp"
#include "tem/plan.hpp"
#include "tem/runtime.hpp"
#include "tem/store.hpp"

namespace temtest {

inline ThermalZoneRef zone_ref(const std::string& text) { return ThermalZoneRef{text}; }
inline ExternalEvidenceRef evidence_ref(const std::string& text) { return ExternalEvidenceRef{text}; }

template <class T>
[[nodiscard]] bool refused(const Result<T>& result, StatusCode code) {
  return !result.ok() && result.code() == code;
}

template <class T>
[[nodiscard]] std::string text_of(const Result<T>& result) {
  return result.ok() ? std::string("accepted") : result.status().to_string();
}

#define TEM_CHECK_REFUSED(expression, expected)                                      \
  do {                                                                               \
    const auto& tem_answer = (expression);                                           \
    if (!::temtest::refused(tem_answer, expected)) {                                 \
      TEM_FAIL(#expression " -> " << ::temtest::text_of(tem_answer));                \
    }                                                                                \
  } while (false)

struct World {
  Scratch scratch;
  RuntimeOptions options = memory_options();
  std::unique_ptr<EmergencyRuntime> runtime;
  Timestamp now = base_time();
  std::uint64_t sequence = 1;

  // Keeps its store in a file of its own.
  World& durable() {
    options.durability = DurabilityMode::Durable;
    options.store_root = scratch.path() / "store";
    return *this;
  }
  [[nodiscard]] VoidResult open() {
    runtime.reset();
    auto opened = EmergencyRuntime::Open(options);
    if (!opened.ok()) {
      return opened.status();
    }
    runtime = std::move(opened).value();
    return VoidResult{};
  }
  [[nodiscard]] AuthorityToken token() const { return runtime->Authority(); }
  [[nodiscard]] VoidResult facility(const std::string& zone,
                                    const std::vector<std::string>& probes) {
    return register_facility(*runtime, zone, probes);
  }
  void pass(std::int64_t seconds) {
    now = now.checked_add(Duration::from_seconds(seconds)).value_or(now);
  }
  [[nodiscard]] VoidResult sample(const std::string& zone, const std::string& probe,
                                  std::int32_t temperature) {
    return runtime->AdmitSample(token(), make_sample(zone, probe, temperature, now, sequence++));
  }
  [[nodiscard]] Result<TickReport> tick() { return runtime->Tick(token(), now); }
  // Ten seconds later: every named probe reports one temperature, then a tick.
  void step(const std::vector<std::pair<std::string, std::string>>& probes,
            std::int32_t temperature) {
    pass(10);
    for (const auto& probe : probes) {
      TEM_REQUIRE_OK(sample(probe.first, probe.second, temperature));
    }
    TEM_REQUIRE_OK(tick());
  }
  [[nodiscard]] ReadModel model() const { return runtime->Inspect(now); }
  [[nodiscard]] GateResult gate(RecoveryGate which) const {
    return runtime->EvaluateRecovery(now, false).result_of(which);
  }
  // The latest request of a class for a target; it must exist.
  [[nodiscard]] MitigationRecord request(MitigationClass cls, const std::string& target) const {
    const ReadModel seen = model();
    const MitigationRecord* found = nullptr;
    for (const MitigationRecord& record : seen.requests) {
      if (record.request.cls == cls && record.request.target.token().text() == target) {
        found = &record;
      }
    }
    TEM_REQUIRE(found != nullptr);
    return *found;
  }
  void confirm(MitigationRequestId id) {
    if (model_state(id) == MitigationState::Planned) {
      TEM_REQUIRE_OK(runtime->AcknowledgeRequest(token(), id, evidence_ref("answer/ack"), now));
    }
    TEM_REQUIRE_OK(runtime->VerifyRequest(token(), id, evidence_ref("answer/verified"), now));
  }
  [[nodiscard]] MitigationState model_state(MitigationRequestId id) const {
    const ReadModel seen = model();
    for (const MitigationRecord& record : seen.requests) {
      if (record.request.id == id) {
        return record.state;
      }
    }
    return MitigationState::Refused;
  }
};

inline const std::vector<std::pair<std::string, std::string>>& both_probes() {
  static const std::vector<std::pair<std::string, std::string>> probes = {{"zone-a", "zone-a/p1"},
                                                                          {"zone-a", "zone-a/p2"}};
  return probes;
}

}  // namespace temtest

#endif  // TEM_TESTS_CONTRACT_WORLD_HPP
