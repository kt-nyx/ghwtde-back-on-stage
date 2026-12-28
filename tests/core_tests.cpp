// SPDX-License-Identifier: GPL-3.0-or-later
#include "gcr/core.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
gcr::RecordView record(gcr::RecordId id, std::string serial = {}) {
    gcr::RecordView r;
    r.id = id;
    r.generation = 3;
    r.route = gcr::Route::sdl_joystick;
    r.layout = {2, 11, 1, 17};
    r.identity.model = "guitar-model";
    r.identity.serial = std::move(serial);
    r.ever_connected = true;
    return r;
}
gcr::EndpointView endpoint(std::uint64_t id, std::string serial = {}) {
    gcr::EndpointView e;
    e.token = {id, 4};
    e.route = gcr::Route::sdl_joystick;
    e.layout = {2, 11, 1, 17};
    e.identity.model = "guitar-model";
    e.identity.serial = std::move(serial);
    e.connected = true;
    return e;
}

void matching() {
    using namespace gcr;
    const auto target = record(1);
    std::vector<RecordView> records{target};
    std::vector<EndpointView> endpoints{endpoint(10)};
    check(match_candidate(target, records, endpoints).kind == MatchKind::ambiguous,
          "model-only evidence must not be called physical identity");
    auto result = match_candidate(target, records, endpoints, true);
    check(result.kind == MatchKind::unique_substitution && result.endpoint == endpoints[0].token,
          "single compatible role and endpoint may substitute by policy");
    endpoints[0].identity.route_hint = "XInput#0";
    records[0].identity.route_hint = "XInput#0";
    check(identity_confidence(records[0].identity, endpoints[0].identity) == IdentityConfidence::route_hint,
          "XInput slot path remains weak evidence");
    check(match_candidate(records[0], records, endpoints).kind == MatchKind::ambiguous,
          "matching route label does not auto-reclaim");

    records.push_back(record(2));
    check(match_candidate(records[0], records, endpoints, true).kind == MatchKind::ambiguous,
          "one arriving identical endpoint with two missing roles is ambiguous");
    endpoints.push_back(endpoint(11));
    check(match_candidate(records[0], records, endpoints, true).kind == MatchKind::ambiguous,
          "two identical arrivals must not be assigned greedily");

    records = {record(1, "A"), record(2, "B")};
    endpoints = {endpoint(10, "B"), endpoint(11, "A")};
    result = match_candidate(records[0], records, endpoints);
    check(result.kind == MatchKind::strong_identity && result.endpoint == endpoints[1].token,
          "reversed arrival order resolves through serial");
    check(match_candidate(records[1], records, endpoints).endpoint == endpoints[0].token,
          "other serialized role retains its endpoint");
    endpoints[1].claimed_by = 2;
    check(match_candidate(records[0], records, endpoints).kind != MatchKind::strong_identity,
          "physical serial never overrides an existing claim");
    endpoints[1].claimed_by.reset();
    records[1].connected = true;
    records[1].endpoint = endpoints[1].token;
    check(match_candidate(records[0], records, endpoints).kind != MatchKind::strong_identity,
          "inconsistent claim metadata cannot steal an uninterrupted connection");

    records = {record(1, "duplicate"), record(2, "duplicate")};
    endpoints = {endpoint(10, "duplicate")};
    check(match_candidate(records[0], records, endpoints).kind == MatchKind::ambiguous,
          "duplicated serial metadata is not proof of unique identity");
    records.resize(1);
    endpoints.push_back(endpoint(11, "duplicate"));
    check(match_candidate(records[0], records, endpoints).kind == MatchKind::ambiguous,
          "two endpoints with copied serials need confirmation");

    records = {record(1, "A")};
    endpoints = {endpoint(10, "A")};
    records[0].connected = true;
    records[0].endpoint = endpoints[0].token;
    check(match_candidate(records[0], records, endpoints).kind == MatchKind::already_connected,
          "stable connection is retained");
    endpoints[0].token.generation++;
    check(match_candidate(records[0], records, endpoints, true).kind == MatchKind::none,
          "connected record cannot be silently replaced by a new generation");
    records[0].connected = false;
    records[0].identity = {};
    records[0].endpoint = endpoints[0].token;
    check(match_candidate(records[0], records, endpoints).kind == MatchKind::strong_identity,
          "same still-live connection token can recover without model metadata");

    Identity a, b;
    a.model = b.model = "model";
    a.serial = "A"; b.serial = "B";
    a.physical_path = b.physical_path = "same-slot";
    a.physical_path_verified = b.physical_path_verified = true;
    check(identity_confidence(a, b) == IdentityConfidence::none,
          "contradictory serial outweighs matching path");
    a.serial.clear(); b.serial.clear();
    check(identity_confidence(a, b) == IdentityConfidence::physical_path,
          "verified same hardware path may identify a connection");
    b.physical_path_verified = false;
    check(identity_confidence(a, b) == IdentityConfidence::model,
          "unverified path is not strong evidence");
}

void layouts_and_requests() {
    using namespace gcr;
    check(layout_compatible(Route::sdl_joystick, {2, 11, 1, 0}, Route::sdl_joystick, {2, 11, 1, 0}), "same raw shape");
    check(!layout_compatible(Route::sdl_joystick, {2, 11, 1, 0}, Route::sdl_gamecontroller, {2, 11, 1, 0}), "raw/mapped modes cannot convert");
    check(!layout_compatible(Route::sdl_joystick, {2, 11, 1, 17}, Route::sdl_joystick, {2, 11, 1, 0}), "missing pinned layout is not compatible");
    check(!layout_compatible(Route::sdl_joystick, {2, 11, 1, 17}, Route::sdl_joystick, {3, 11, 1, 17}), "changed shape requires rebind");
    auto r = record(1);
    std::vector<EndpointView> endpoints{endpoint(9)};
    ReclaimRequest q{r.id, r.generation, endpoints[0].token, 10};
    check(validate_reclaim(q, r, endpoints, 9) == RequestResult::accepted, "fresh exact endpoint request accepted");
    check(validate_reclaim(q, r, endpoints, 10) == RequestResult::replay, "duplicate request rejected");
    q.record_generation++;
    check(validate_reclaim(q, r, endpoints, 9) == RequestResult::stale_record, "stale player generation rejected");
    q.record_generation = r.generation;
    q.endpoint.generation++;
    check(validate_reclaim(q, r, endpoints, 9) == RequestResult::stale_endpoint, "stale candidate generation rejected");
    q.endpoint = endpoints[0].token;
    endpoints[0].claimed_by = 2;
    check(validate_reclaim(q, r, endpoints, 9) == RequestResult::claimed, "explicit reclaim cannot steal claim");
    endpoints[0].claimed_by.reset();
    auto other = record(2); other.connected = true; other.endpoint = endpoints[0].token;
    const std::array others{r, other};
    check(validate_reclaim(q, r, endpoints, 9, others) == RequestResult::claimed, "explicit reclaim preserves uninterrupted owner");
    endpoints[0].route = Route::sdl_gamecontroller;
    check(validate_reclaim(q, r, endpoints, 9) == RequestResult::incompatible, "explicit confirmation cannot reinterpret bindings");
    endpoints[0].route = r.route;
    endpoints.push_back(endpoints[0]);
    check(validate_reclaim(q, r, endpoints, 9) == RequestResult::stale_endpoint,
          "duplicate inventory tokens fail closed");
    endpoints.pop_back();
    endpoints[0].connected = false;
    check(validate_reclaim(q, r, endpoints, 9) == RequestResult::missing_endpoint, "disappeared candidate rejected");
    check(generation_is_newer(0, 0xffffffffu), "request serial wraps safely");
    check(!generation_is_newer(0xffffffffu, 0), "pre-wrap old request rejected");
    check(!generation_is_newer(0x80000000u, 0), "half-range request is ambiguous, rejected");
}

void input_and_loss() {
    using namespace gcr;
    PacketTracker packet(40);
    LogicalState held{}; held.packet = 999; held.buttons = 0x1010; held.right_y = 1500;
    const auto first = packet.publish(held);
    check(first.packet == 41, "physical packet does not control logical sequence");
    check(packet.publish(held).packet == 41, "unchanged input keeps packet");
    const auto neutral = packet.neutral();
    check(neutral.packet == 42 && neutral.buttons == 0 && neutral.right_y == 0,
          "disconnect clears logical buttons and axes and advances packet");
    check(packet.neutral().packet == 42, "repeated missing reads do not create activity");
    check(packet.neutral(true).packet == 43, "connection generation can force fresh packet");
    PacketTracker wrap(0xffffffffu);
    check(wrap.neutral(true).packet == 0, "packet wrap is defined");
    auto a = neutral_state(10), b = neutral_state(80);
    check(same_controls(a, b), "packet number is not control state");
    b.left_trigger = 1;
    check(!same_controls(a, b), "trigger state participates in equality");

    ReleaseGate gate;
    gate.reset(0b101);
    check(gate.filter(0b111) == 0b010, "held transient actions suppressed, unrelated level allowed");
    check(gate.filter(0b100) == 0, "one-shot remains blocked while held");
    check(gate.filter(0) == 0 && gate.blocked() == 0, "release rearms actions");
    check(gate.filter(0b101) == 0b101, "fresh press after release passes");
    // Frets are deliberately absent from the action mask supplied to ReleaseGate.
    check((held.buttons & 0x1000) != 0, "logical fret levels are available to caller");

    LossLatch loss;
    check(!loss.observe(false, true) && !loss.pending(), "never-connected saved assignment is not a loss");
    check(!loss.observe(true, false), "unused endpoint does not request pause");
    check(loss.observe(true, true) && loss.pending() && loss.generation() == 1, "active reported loss latched");
    check(!loss.acknowledge(0) && loss.pending(), "old acknowledgement cannot clear loss");
    loss.observe(true, true);
    check(!loss.acknowledge(1) && loss.pending(), "new loss survives old resume request");
    check(loss.acknowledge(2) && !loss.pending(), "current deliberate acknowledgement clears loss");
    check(!transition_allowed(Presence::unobserved, Presence::missing_reserved), "never-connected cannot transition to lost");
    check(transition_allowed(Presence::connected, Presence::missing_reserved) &&
          transition_allowed(Presence::missing_reserved, Presence::prepared) &&
          transition_allowed(Presence::prepared, Presence::synchronizing) &&
          transition_allowed(Presence::synchronizing, Presence::ready) &&
          transition_allowed(Presence::ready, Presence::connected), "normal recovery transitions allowed");
    check(!transition_allowed(Presence::missing_reserved, Presence::connected), "recovery cannot bypass input synchronization");
}

void profiles() {
    using namespace gcr;
    const std::string base = "0300000030140000a902000000007200";
    std::vector<std::string> saved{base + "_0", base + "_1"}; // Includes partial sections.
    std::vector<std::string> owned{base + "_0"};
    auto choice = select_profile(base, saved[1], saved, owned);
    check(choice.status == ProfileStatus::selected_saved && choice.key == saved[1] && choice.ordinal == 1,
          "exact known saved _1 is revived, not renumbered to _2");
    choice = select_profile(base, std::nullopt, saved, owned);
    check(choice.status == ProfileStatus::selected_new && choice.key == base + "_2", "new identity reserves all saved partial keys");
    owned.push_back(base + "_2");
    check(select_profile(base, std::nullopt, saved, owned).ordinal == 3, "pending unpublished key reserves ordinal");
    check(select_profile(base, saved[0], saved, owned).status == ProfileStatus::owned, "live saved profile not stolen");
    auto uppercase = base;
    for (auto& c : uppercase) if (c >= 'a' && c <= 'f') c = static_cast<char>(c - ('a' - 'A'));
    owned.push_back(uppercase + "_1");
    check(select_profile(base, saved[1], saved, owned).status == ProfileStatus::owned, "INI key ownership is case insensitive");
    check(!select_profile("XINPUT_DEVICE_0", std::nullopt, saved, owned).selected(), "SDL profile allocator refuses unrelated key scheme");
    check(!select_profile(base, base + "_missing", saved, owned).selected(), "non-numeric target rejected");
    check(!select_profile(base, base + "_2147483648", saved, owned).selected(), "ordinal exceeds native signed field");
    check(!select_profile(base, base + "_20", saved, owned).selected(), "known target must actually exist");
    saved.push_back(base + "_2147483647");
    check(select_profile(base, std::nullopt, saved, owned).status == ProfileStatus::exhausted, "ordinal overflow cannot wrap and overwrite");
    const std::vector<std::string> empty;
    choice = select_profile(uppercase, std::nullopt, empty, empty);
    check(choice.ordinal == 0 && choice.key == base + "_0", "fresh profile key canonicalized");
}

void instrument_action_policy() {
    using namespace gcr;
    LogicalState s{};
    s.right_y = 16127;
    check(!guitar_tilt_active(s, -0.5f), "tilt below quantized activation boundary is inactive");
    s.right_y = 16128;
    check(guitar_tilt_active(s, -0.5f), "tilt exact quantized activation boundary is active");
    s.right_y = 0;
    check(guitar_tilt_value(s) < 0 && guitar_tilt_active(s, 0), "zero logical RY can activate at calibrated zero threshold");
    s.right_y = -1;
    check(guitar_tilt_value(s) == 0 && guitar_tilt_active(s, 0), "threshold equality activates tilt");
    s.right_y = -257;
    check(guitar_tilt_value(s) > 0 && !guitar_tilt_active(s, 0), "quantized positive normalized tilt releases zero threshold");
    const auto quiet = neutral_for_instrument(7, 8);
    check(quiet.packet == 7 && quiet.right_y == -32768 && guitar_tilt_value(quiet) == 1 &&
          !guitar_tilt_active(quiet, -1) && !guitar_tilt_active(quiet, 0),
          "missing guitar uses universally inactive normal calibrated tilt");
    check(neutral_for_instrument(9, 10).right_y == 0, "drum neutral state does not inherit guitar axis semantics");
    s = {};
    s.buttons = static_cast<std::uint16_t>(guitar_fret_buttons | 0x30);
    s.left_x = 32767; s.left_y = -32768; s.right_x = 32767; s.right_y = 32767;
    s.left_trigger = 30; s.right_trigger = 31;
    const auto levels = one_shot_action_levels(s, 8, -0.5f);
    check((levels & 0xffff) == 0x30 && (levels & guitar_tilt_action) &&
          !(levels & left_trigger_action) && (levels & right_trigger_action),
          "guitar gate preserves frets and uses exact trigger threshold plus tilt");
    auto filtered = suppress_reconnect_actions(s, levels, 8, -0.5f);
    check(filtered.buttons == guitar_fret_buttons && filtered.right_y == -32768 &&
          filtered.right_x == 32767 && filtered.left_x == 32767 && filtered.left_y == -32768 &&
          filtered.right_trigger == 0 && filtered.left_trigger == 30,
          "one-shot suppression preserves whammy and continuous axes");
    check((one_shot_action_levels(s, 10, std::nullopt) & 0xffff) == s.buttons,
          "drum button edges include pads rather than guitar held-fret exclusions");
    check(!(one_shot_action_levels(s, 10, std::nullopt) & guitar_tilt_action), "drums do not invent guitar tilt action");
    check(!usable_tilt_threshold(std::nullopt) && !usable_tilt_threshold(0.1f) &&
          !usable_tilt_threshold(std::numeric_limits<float>::quiet_NaN()), "missing/invalid calibration is explicit");
    check(suppress_reconnect_actions(s, 0, 8, std::nullopt).right_y == 32767,
          "initial uninterrupted input preserves tilt before calibration is available");
    ReleaseGate gate;
    const auto unknown = one_shot_action_levels(s, 8, std::nullopt);
    gate.reset(unknown);
    filtered = suppress_reconnect_actions(s, unknown & ~gate.filter(unknown), 8, std::nullopt);
    check(filtered.right_y == -32768, "unknown calibration conservatively suppresses tilt");
    s.buttons = guitar_fret_buttons; s.left_trigger = s.right_trigger = 0;
    const auto released_unknown = one_shot_action_levels(s, 8, std::nullopt);
    gate.filter(released_unknown);
    check(resume_blocking_actions(gate.blocked(), std::nullopt) == 0,
          "unknown calibration alone cannot indefinitely block Continue");
    check(resume_blocking_actions(gate.blocked(), -0.5f) == guitar_tilt_action,
          "known still-held tilt does require release");
}

void identity_conflicts_and_inventory_faults() {
    using namespace gcr;
    auto target = record(1, "guitar-A");
    std::vector<RecordView> roles{target};
    std::vector<EndpointView> arrivals{endpoint(10, "guitar-B")};
    check(!match_candidate(target, roles, arrivals, true).endpoint,
          "a unique same-model arrival with a different known serial cannot silently take a reserved player");
    ReclaimRequest request{target.id, target.generation, arrivals[0].token, 1};
    check(validate_reclaim(request, target, arrivals, 0, roles) == RequestResult::accepted,
          "the user can deliberately choose a different same-layout controller despite automatic identity refusal");

    target.identity.serial.clear(); arrivals[0].identity.serial.clear();
    target.identity.physical_path_verified = arrivals[0].identity.physical_path_verified = true;
    target.identity.physical_path = "verified-device-A";
    arrivals[0].identity.physical_path = "verified-device-B";
    roles = {target};
    check(!match_candidate(target, roles, arrivals, true).endpoint,
          "different verified physical identities cannot fall back to automatic model-only matching");
    target.identity.serial = arrivals[0].identity.serial = "same-serial";
    roles = {target};
    check(match_candidate(target, roles, arrivals).endpoint == arrivals[0].token,
          "a stable serial still identifies the same controller after its physical path changes");

    target.endpoint = arrivals[0].token;
    roles = {target};
    arrivals.push_back(arrivals[0]);
    check(!match_candidate(target, roles, arrivals, true).endpoint,
          "same-token shortcut cannot hide a duplicate endpoint inventory entry");
    request.endpoint = arrivals[0].token;
    check(validate_reclaim(request, target, arrivals, 0, roles) == RequestResult::stale_endpoint,
          "explicit selection also rejects duplicate inventory tokens");
    arrivals[1].connected = false;
    check(!match_candidate(target, roles, arrivals, true).endpoint,
          "a disconnected duplicate of a live token is still an inconsistent inventory");
    arrivals[1].connected = true; ++arrivals[1].token.generation;
    for (const auto& candidate : arrivals) {
        request.endpoint = candidate.token;
        check(validate_reclaim(request, target, arrivals, 0, roles) == RequestResult::stale_endpoint,
              "neither of two conflicting live generations may be explicitly claimed");
    }
    check(!match_candidate(target, roles, arrivals, true).endpoint,
          "automatic same-token recovery rejects two live generations of the same endpoint");
    arrivals[0].connected = false;
    request.endpoint = arrivals[1].token;
    check(validate_reclaim(request, target, arrivals, 0, roles) == RequestResult::accepted &&
          match_candidate(target, roles, arrivals).endpoint == arrivals[1].token,
          "a historical disconnected generation does not obstruct its sole live replacement");
    arrivals.erase(arrivals.begin());
    arrivals[0].token.id = 0; request.endpoint = arrivals[0].token;
    check(!match_candidate(target, roles, arrivals, true).endpoint &&
          validate_reclaim(request, target, arrivals, 0, roles) == RequestResult::stale_endpoint,
          "the empty endpoint identifier cannot acquire a controller role");
    arrivals[0].token.id = 10; arrivals[0].token.generation = 0; request.endpoint = arrivals[0].token;
    check(!match_candidate(target, roles, arrivals, true).endpoint &&
          validate_reclaim(request, target, arrivals, 0, roles) == RequestResult::stale_endpoint,
          "uninitialized endpoint generations fail closed in both automatic and manual recovery");
}

void four_player_permutations() {
    using namespace gcr;
    std::array<RecordView, 4> initialRoles{record(0, "A"), record(1, "B"), record(2, "C"), record(3, "D")};
    initialRoles[2].identity.model = "drum-model"; initialRoles[2].layout = {4, 12, 1, 21};
    initialRoles[3].identity.model = "mapped-pad-model";
    initialRoles[3].route = Route::sdl_gamecontroller; initialRoles[3].layout = {6, 21, 0, 23};
    std::array<EndpointView, 4> initialEndpoints;
    for (unsigned i = 0; i < 4; ++i) {
        initialEndpoints[i] = endpoint(100 + i, initialRoles[i].identity.serial);
        initialEndpoints[i].route = initialRoles[i].route;
        initialEndpoints[i].layout = initialRoles[i].layout;
        initialEndpoints[i].identity.model = initialRoles[i].identity.model;
    }
    std::array<unsigned, 4> endpointOrder{0, 1, 2, 3};
    unsigned scenarios = 0;
    do {
        std::array<unsigned, 4> roleOrder{0, 1, 2, 3};
        do {
            for (unsigned connected = 0; connected < 16; ++connected) {
                std::array<RecordView, 4> roles;
                std::array<EndpointView, 4> endpoints;
                for (unsigned i = 0; i < 4; ++i) {
                    const auto roleId = roleOrder[i];
                    roles[i] = initialRoles[roleId];
                    if (connected & (1u << roleId)) {
                        roles[i].connected = true; roles[i].endpoint = initialEndpoints[roleId].token;
                    }
                    const auto endpointId = endpointOrder[i];
                    endpoints[i] = initialEndpoints[endpointId];
                    if (connected & (1u << endpointId)) endpoints[i].claimed_by = initialRoles[endpointId].id;
                }
                for (const auto& role : roles) {
                    const auto match = match_candidate(role, roles, endpoints, true);
                    check(match.endpoint == initialEndpoints[role.id].token &&
                          match.kind == (role.connected ? MatchKind::already_connected : MatchKind::strong_identity),
                          "four-player recovery retains each role regardless of reconnect order, registry order or unaffected players");
                    const ReclaimRequest request{role.id, role.generation, *match.endpoint, 1};
                    check(validate_reclaim(request, role, endpoints, 0, roles) ==
                          (role.connected ? RequestResult::already_connected : RequestResult::accepted),
                          "manual generation/claim checks agree with each four-player automatic match");
                }
                ++scenarios;
            }
        } while (std::next_permutation(roleOrder.begin(), roleOrder.end()));
    } while (std::next_permutation(endpointOrder.begin(), endpointOrder.end()));
    check(scenarios == 9216, "all four-player arrival/registry/connected-state permutations exercised");

    std::vector<RecordView> identical{record(0), record(1)};
    std::vector<EndpointView> twins{endpoint(20), endpoint(21)};
    for (const auto& role : identical)
        check(match_candidate(role, identical, twins, true).kind == MatchKind::ambiguous,
              "two identical guitars without unique identities are never assigned greedily");
    twins.pop_back();
    check(match_candidate(identical[0], identical, twins, true).kind == MatchKind::ambiguous,
          "one arrival cannot choose between two indistinguishable reserved players");
    identical[1].identity.serial = twins[0].identity.serial = "belongs-to-player-2";
    check(!match_candidate(identical[0], identical, twins, true).endpoint &&
          match_candidate(identical[1], identical, twins, true).endpoint == twins[0].token,
          "a model-only role cannot consume the only endpoint with stronger evidence for another missing player");

    // Raw and mapped views are separate tokens. The transport supplies the
    // shared claim on every view of an already-owned physical controller.
    auto raw = endpoint(30, "shared"); auto mapped = raw;
    mapped.token.id = 31; mapped.route = Route::sdl_gamecontroller; mapped.layout = {6, 21, 0, 0};
    auto mappedRole = record(2, "shared"); mappedRole.route = mapped.route; mappedRole.layout = mapped.layout;
    raw.claimed_by = mapped.claimed_by = 0;
    const std::array aliases{raw, mapped}; const std::array aliasRoles{mappedRole};
    check(!match_candidate(mappedRole, aliasRoles, aliases, true).endpoint &&
          validate_reclaim({mappedRole.id, mappedRole.generation, mapped.token, 1}, mappedRole, aliases, 0, aliasRoles) == RequestResult::claimed,
          "shared physical claims on raw/mapped aliases cannot be stolen through a different reader route");
}

void profile_boundaries_and_reservations() {
    using namespace gcr;
    const std::string base = "0300000030140000a902000000007200";
    const std::string longest = base + '_' + std::string(221, '0') + '1';
    check(longest.size() == 255, "native profile-buffer edge fixture length");
    const std::vector<std::string> saved{longest, base + "_0", base + "_01"};
    std::vector<std::string> owned;
    auto chosen = select_profile(base, longest, saved, owned);
    check(chosen.selected() && chosen.key == longest && chosen.ordinal == 1,
          "a saved numeric profile that exactly fits the native buffer remains usable");
    const auto oversized = longest + '0'; const std::vector<std::string> largeSaved{oversized};
    check(!select_profile(base, oversized, largeSaved, owned).selected(),
          "leading zeros cannot make a saved numeric profile overflow the native key buffer");
    for (const auto& suffix : {"-1", "+1", "1x", "0x10", " 1", "1 ", "4294967295"}) {
        const auto key = base + '_' + suffix; const std::vector<std::string> one{key};
        check(!select_profile(base, key, one, owned).selected(), "malformed or overflowing saved ordinals are rejected");
    }
    for (unsigned i = 0; i < 32; ++i) {
        chosen = select_profile(base, std::nullopt, saved, owned);
        check(chosen.selected() && chosen.ordinal == i + 2 && chosen.key.size() < 256,
              "partial saved keys and every pending controller reservation retain unique increasing profile ordinals");
        owned.push_back(chosen.key);
    }
    auto upper = owned[5];
    for (auto& c : upper) if (c >= 'a' && c <= 'f') c = static_cast<char>(c - ('a' - 'A'));
    const std::vector<std::string> savedOwned{upper};
    check(select_profile(base, upper, savedOwned, owned).status == ProfileStatus::owned,
          "case changes never bypass an existing controller profile reservation");
}

void serial_and_input_properties() {
    using namespace gcr;
    std::uint32_t seed = 0x73a42d19u;
    for (unsigned i = 0; i < 10000; ++i) {
        seed = seed * 1664525u + 1013904223u;
        const auto previous = seed;
        seed = seed * 1664525u + 1013904223u;
        const auto candidate = seed;
        const auto distance = candidate - previous;
        if (distance && distance != 0x80000000u)
            check(generation_is_newer(candidate, previous) != generation_is_newer(previous, candidate),
                  "modular ordering has exactly one direction outside equal/half-range ambiguity");
        check(!generation_is_newer(previous, previous) &&
              !generation_is_newer(previous + 0x80000000u, previous) &&
              !generation_is_newer(previous, previous + 0x80000000u),
              "equal and exactly half-range sequence numbers are never accepted as fresh");
        const auto forward = previous + 1u + (seed % 1000000000u);
        check(generation_is_newer(forward, previous) && !generation_is_newer(previous, forward),
              "bounded forward requests remain ordered across unsigned wrap");
    }
    for (unsigned held = 0; held < 256; ++held) for (unsigned level = 0; level < 256; ++level) {
        ReleaseGate gate; gate.reset(held);
        const auto initial = gate.filter(level);
        check(!(initial & held) && (initial | (held & level)) == level,
              "each held action is suppressed independently without swallowing unrelated input");
        check(gate.filter(0) == 0 && gate.blocked() == 0 && gate.filter(level) == level,
              "release reliably rearms every action combination");
    }
    std::array<ReleaseGate, 4> players;
    for (auto& gate : players) gate.reset(0x30);
    players[0].filter(0);
    for (unsigned i = 0; i < players.size(); ++i)
        check(players[i].filter(0x30) == (i ? 0u : 0x30u), "one player's control release cannot rearm another player's gate");
    for (int instrument : {7, 8, 9, 10, 11}) for (unsigned bit = 0; bit < 16; ++bit) {
        LogicalState state{}; state.buttons = static_cast<std::uint16_t>(1u << bit);
        state.left_trigger = 31; state.right_trigger = 30;
        state.left_x = -30000; state.left_y = 30000; state.right_x = 12345; state.right_y = 32767;
        const auto levels = one_shot_action_levels(state, instrument, -0.5f);
        const auto suppressed = suppress_reconnect_actions(state, levels, instrument, -0.5f);
        check(suppressed.left_x == state.left_x && suppressed.left_y == state.left_y && suppressed.right_x == state.right_x &&
              suppressed.left_trigger == 0 && suppressed.right_trigger == 30,
              "controller, guitar, bass and both drum modes preserve continuous axes and gate only active triggers");
        check(suppressed.buttons == (guitar_instrument(instrument) ? state.buttons & guitar_fret_buttons : 0),
              "only guitar/bass frets remain held; gamepad and drum button edges require release");
    }
    for (float threshold : {-1.0f, -0.5f, 0.0f}) {
        bool activeSeen = false;
        for (int raw = -32768; raw <= 32767; ++raw) {
            LogicalState state{}; state.right_y = static_cast<std::int16_t>(raw);
            const bool active = guitar_tilt_active(state, threshold);
            check(!activeSeen || active, "tilt activation is monotonic across every representable guitar RY value");
            activeSeen |= active;
        }
        check(activeSeen, "every normal calibration has an activation region");
    }
    for (unsigned mask = 0; mask < 16; ++mask) {
        std::array<LossLatch, 4> losses;
        for (unsigned i = 0; i < losses.size(); ++i) losses[i].observe(true, (mask & (1u << i)) != 0);
        for (unsigned i = 0; i < losses.size(); ++i)
            check(losses[i].pending() == ((mask & (1u << i)) != 0), "inactive roles do not borrow another player's disconnect latch");
    }
    LossLatch loss;
    for (std::uint64_t generation = 1; generation <= 100; ++generation) {
        check(loss.observe(true, true) && loss.generation() == generation && !loss.acknowledge(generation - 1),
              "repeated losses revoke every earlier permission to continue");
        loss.observe(false, true); loss.observe(true, false);
        check(loss.generation() == generation && loss.pending(), "inactive or never-seen events cannot erase a real pending loss");
    }
    check(loss.acknowledge(100) && !loss.pending(), "only the latest explicit acknowledgement clears repeated losses");
    std::array<PacketTracker, 4> packets;
    std::array<LogicalState, 4> states{};
    std::array<std::uint32_t, 4> sequence{};
    for (unsigned step = 0; step < 1024; ++step) {
        const auto changed = step % states.size();
        states[changed].buttons ^= 0x10;
        ++sequence[changed];
        for (unsigned player = 0; player < states.size(); ++player)
            check(packets[player].publish(states[player]).packet == sequence[player],
                  "one player's activity advances only that player's logical input sequence");
    }
    check(!layout_compatible(static_cast<Route>(255), {}, static_cast<Route>(255), {}) &&
          !layout_compatible(Route::sdl_joystick, {33, 64, 0, 0}, Route::sdl_joystick, {33, 64, 0, 0}) &&
          !layout_compatible(Route::sdl_joystick, {0, 65, 0, 0}, Route::sdl_joystick, {0, 65, 0, 0}) &&
          !layout_compatible(Route::sdl_joystick, {0, 0, 65, 0}, Route::sdl_joystick, {0, 0, 65, 0}),
          "unknown routes and layouts that exceed native snapshot buffers cannot be matched");
    check(!transition_allowed(static_cast<Presence>(255), static_cast<Presence>(255)) &&
          !transition_allowed(Presence::ready, static_cast<Presence>(255)),
          "invalid presence states cannot become valid through self-transitions");
    // Explore every legal recovery route. A missing player cannot become
    // connected through an alternate path that skips synchronization/readiness.
    struct Step { Presence state; unsigned passed; };
    std::vector<Step> pending{{Presence::missing_reserved, 0}};
    std::array<std::array<bool, 4>, 7> visited{};
    for (std::size_t i = 0; i < pending.size(); ++i) {
        const auto current = pending[i];
        for (unsigned next = 0; next <= static_cast<unsigned>(Presence::ready); ++next) {
            const auto state = static_cast<Presence>(next);
            if (!transition_allowed(current.state, state)) continue;
            const auto passed = current.passed | (state == Presence::synchronizing ? 1u : 0u) |
                (state == Presence::ready ? 2u : 0u);
            if (state == Presence::connected)
                check(passed == 3, "every recovery path into connected state passes through synchronization and readiness");
            if (!visited[next][passed]) { visited[next][passed] = true; pending.push_back({state, passed}); }
        }
    }
}
} // namespace

int main() {
    try {
        matching(); layouts_and_requests(); input_and_loss(); profiles(); instrument_action_policy();
        identity_conflicts_and_inventory_faults(); four_player_permutations();
        profile_boundaries_and_reservations(); serial_and_input_properties();
        std::cout << "core tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "core test failed: " << error.what() << '\n';
        return 1;
    }
}
