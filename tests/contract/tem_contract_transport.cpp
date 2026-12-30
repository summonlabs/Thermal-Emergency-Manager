// Thermal Emergency Manager -- contract cases.
// Copyright 2026 Summon Software Labs.
// Licensed under the Apache License, Version 2.0 (see LICENSE).

// What an adjacent authority may do while it is asked.

#include <atomic>
#include <thread>

#include "contract/world.hpp"

using namespace temtest;

namespace {

// The adjacent authority is another runtime of this library, in this process.
class ForwardingTransport final : public IMitigationTransport {
 public:
  World* other = nullptr;
  StatusCode answer = StatusCode::Internal;

  [[nodiscard]] DispatchResult Dispatch(const MitigationRequest&) override {
    answer = other->tick().code();
    return DispatchResult::accepted_without_ref();
  }
};

class WaitingTransport final : public IMitigationTransport {
 public:
  std::atomic<bool> asked{false};
  std::atomic<bool> released{false};

  [[nodiscard]] DispatchResult Dispatch(const MitigationRequest&) override {
    asked = true;
    while (!released) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return DispatchResult::accepted_without_ref();
  }
};

}  // namespace

TEM_TEST(another_runtime_may_be_asked_during_a_dispatch) {
  World neighbour;
  TEM_REQUIRE_OK(neighbour.open());
  TEM_REQUIRE_OK(neighbour.facility("zone-n", {"zone-n/p1"}));
  neighbour.step({{"zone-n", "zone-n/p1"}}, 22'000);
  World world;
  ForwardingTransport transport;
  transport.other = &neighbour;
  world.options.transport = &transport;
  TEM_REQUIRE_OK(world.open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
  world.step(both_probes(), 40'000);
  TEM_CHECK(transport.answer == StatusCode::Ok);
}

TEM_TEST(an_answer_after_the_shutdown_is_dropped) {
  World world;
  WaitingTransport transport;
  TEM_REQUIRE_OK(world.durable().open());
  TEM_REQUIRE_OK(world.facility("zone-a", {"zone-a/p1", "zone-a/p2"}));
  world.step(both_probes(), 40'000);
  world.runtime->Shutdown();
  world.options.transport = &transport;
  TEM_REQUIRE_OK(world.open());
  MitigationRequestDraft draft;
  draft.target = RequestTarget::for_zone(zone_ref("zone-a"));
  draft.intensity = BasisPoints::from_value(8'000);
  StatusCode answer = StatusCode::Internal;
  std::thread asking([&] {
    answer = world.runtime->IssueRequest(world.token(), draft, IssueOptions{}, world.now).code();
  });
  while (!transport.asked) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  world.runtime->Shutdown();
  transport.released = true;
  asking.join();
  TEM_CHECK(answer == StatusCode::Ok);
  world.options.transport = nullptr;
  TEM_REQUIRE_OK(world.open());
  TEM_CHECK(world.request(MitigationClass::DerateAccelerators, "zone-a").failure ==
            FailureCode::IndeterminateDispatch);
}
