// SPDX-License-Identifier: GPL-3.0-or-later
#include "gcr/core.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <vector>

namespace gcr {
namespace {
char ascii_lower(char c) noexcept {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
}
bool equal_key(std::string_view a, std::string_view b) noexcept {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
        [](char x, char y) { return ascii_lower(x) == ascii_lower(y); });
}
bool valid_guid(std::string_view s) noexcept {
    return s.size() == 32 && std::all_of(s.begin(), s.end(), [](char c) {
        c = ascii_lower(c);
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}
std::optional<std::uint32_t> profile_ordinal(std::string_view key, std::string_view base) noexcept {
    // The native profile buffer has 256 bytes, including its terminator.
    if (key.size() > 255 || key.size() <= base.size() + 1 || key[base.size()] != '_' ||
        !equal_key(key.substr(0, base.size()), base)) return std::nullopt;
    const auto digits = key.substr(base.size() + 1);
    std::uint32_t result{};
    const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size() ||
        result > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())) return std::nullopt;
    return result;
}
bool usable_for(const RecordView& r, const EndpointView& e,
                std::span<const RecordView> records) noexcept {
    if (!e.connected || e.token.generation == 0 ||
        (e.claimed_by && *e.claimed_by != r.id) ||
        !layout_compatible(r.route, r.layout, e.route, e.layout)) return false;
    // Preserve even an externally inconsistent endpoint claim if another
    // uninterrupted record still owns that connection.
    for (const auto& other : records) {
        if (other.id != r.id && other.connected && other.endpoint == e.token) return false;
    }
    return true;
}
bool strong(IdentityConfidence c) noexcept { return c >= IdentityConfidence::physical_path; }
bool substitution_compatible(const Identity& a, const Identity& b) noexcept {
    // Unknown identity is not evidence for safe automatic substitution.
    if (a.model.empty() || b.model.empty() || a.model != b.model) return false;
    // A model-only fallback must not undo stronger evidence that these are
    // different controllers. The user can still explicitly reclaim one.
    if (!a.serial.empty() && !b.serial.empty() && a.serial != b.serial) return false;
    return !(a.physical_path_verified && b.physical_path_verified &&
        !a.physical_path.empty() && !b.physical_path.empty() && a.physical_path != b.physical_path);
}
bool endpoint_consistent(const EndpointView& endpoint, std::span<const EndpointView> endpoints) noexcept {
    if (!endpoint.token.id || !endpoint.token.generation) return false;
    unsigned exact = 0;
    for (const auto& other : endpoints) {
        if (other.token == endpoint.token) ++exact;
        if (other.connected && other.token.id == endpoint.token.id && other.token != endpoint.token)
            return false; // Two live generations cannot describe one current endpoint.
    }
    return exact == 1;
}
} // namespace

bool layout_compatible(Route er, const Layout& e, Route cr, const Layout& c) noexcept {
    if (er != Route::sdl_gamecontroller && er != Route::sdl_joystick && er != Route::xinput) return false;
    if (e.axes > 32 || e.buttons > 64 || e.hats > 64 || c.axes > 32 || c.buttons > 64 || c.hats > 64)
        return false; // The native reader/snapshot buffers cannot hold larger descriptors.
    if (er != cr || e.axes != c.axes || e.buttons != c.buttons || e.hats != c.hats) return false;
    // If either descriptor pins an interpretation, require both to prove it.
    return (e.semantic_id == 0 && c.semantic_id == 0) ||
           (e.semantic_id != 0 && e.semantic_id == c.semantic_id);
}

IdentityConfidence identity_confidence(const Identity& a, const Identity& b) noexcept {
    if (!a.serial.empty() && !b.serial.empty()) {
        if (a.serial == b.serial && (a.model.empty() || b.model.empty() || a.model == b.model))
            return IdentityConfidence::serial;
        // A contradictory serial cannot be repaired by a matching slot/path.
        return IdentityConfidence::none;
    }
    if (a.physical_path_verified && b.physical_path_verified && !a.physical_path.empty() &&
        a.physical_path == b.physical_path && (a.model.empty() || b.model.empty() || a.model == b.model))
        return IdentityConfidence::physical_path;
    if (!a.model.empty() && a.model == b.model) {
        if (!a.route_hint.empty() && a.route_hint == b.route_hint) return IdentityConfidence::route_hint;
        return IdentityConfidence::model;
    }
    return IdentityConfidence::none;
}

MatchResult match_candidate(const RecordView& target, std::span<const RecordView> records,
                            std::span<const EndpointView> endpoints, bool allow_substitution) {
    if (target.connected) {
        for (const auto& e : endpoints) {
            if (target.endpoint == e.token && usable_for(target, e, records) && endpoint_consistent(e, endpoints))
                return {MatchKind::already_connected, e.token};
        }
        return {}; // Caller must reconcile loss before choosing a replacement.
    }
    std::vector<const EndpointView*> eligible;
    std::vector<const EndpointView*> strongest;
    auto best = IdentityConfidence::none;
    for (const auto& e : endpoints) {
        if (!usable_for(target, e, records)) continue;
        if (target.endpoint == e.token) {
            // A generation-tagged live connection is stronger than a model
            // or reused XInput slot. A genuinely new connection must receive
            // a new generation from its transport before reaching this API.
            if (!endpoint_consistent(e, endpoints)) return {MatchKind::ambiguous, std::nullopt};
            for (const auto& other : records) {
                if (other.id != target.id && other.endpoint == e.token)
                    return {MatchKind::ambiguous, std::nullopt};
            }
            return {MatchKind::strong_identity, e.token};
        }
        eligible.push_back(&e);
        const auto confidence = identity_confidence(target.identity, e.identity);
        if (!strong(confidence)) continue;
        if (confidence > best) { best = confidence; strongest.clear(); }
        if (confidence == best) strongest.push_back(&e);
    }
    if (!strongest.empty()) {
        if (strongest.size() != 1) return {MatchKind::ambiguous, std::nullopt};
        const auto& candidate = *strongest.front();
        if (!endpoint_consistent(candidate, endpoints)) return {MatchKind::ambiguous, std::nullopt};
        for (const auto& other : records) {
            if (other.id == target.id || other.connected || !usable_for(other, candidate, records)) continue;
            if (identity_confidence(other.identity, candidate.identity) >= best)
                return {MatchKind::ambiguous, std::nullopt};
        }
        return {MatchKind::strong_identity, candidate.token};
    }
    if (!allow_substitution) {
        return eligible.empty() ? MatchResult{} : MatchResult{MatchKind::ambiguous, std::nullopt};
    }
    std::vector<const EndpointView*> substitutes;
    for (const auto* e : eligible) {
        if (substitution_compatible(target.identity, e->identity)) substitutes.push_back(e);
    }
    if (substitutes.empty()) return {};
    if (substitutes.size() != 1) return {MatchKind::ambiguous, std::nullopt};
    const auto& candidate = *substitutes.front();
    if (!endpoint_consistent(candidate, endpoints)) return {MatchKind::ambiguous, std::nullopt};
    for (const auto& other : records) {
        if (other.id == target.id || other.connected || !usable_for(other, candidate, records)) continue;
        if (strong(identity_confidence(other.identity, candidate.identity)) ||
            substitution_compatible(other.identity, candidate.identity))
            return {MatchKind::ambiguous, std::nullopt};
    }
    return {MatchKind::unique_substitution, candidate.token};
}

bool generation_is_newer(std::uint32_t candidate, std::uint32_t previous) noexcept {
    const auto distance = candidate - previous;
    return distance != 0 && distance < 0x80000000u;
}

RequestResult validate_reclaim(const ReclaimRequest& q, const RecordView& r,
                               std::span<const EndpointView> endpoints,
                               std::uint32_t previous, std::span<const RecordView> records) noexcept {
    if (!generation_is_newer(q.request_generation, previous)) return RequestResult::replay;
    if (q.record != r.id || q.record_generation != r.generation) return RequestResult::stale_record;
    if (r.connected) return RequestResult::already_connected;
    const EndpointView* endpoint = nullptr;
    bool saw_id = false;
    for (const auto& e : endpoints) {
        if (e.token.id != q.endpoint.id) continue;
        saw_id = true;
        if (e.token == q.endpoint) {
            if (endpoint) return RequestResult::stale_endpoint; // Invalid duplicate inventory token.
            endpoint = &e;
        } else if (e.connected && e.token.generation > q.endpoint.generation) {
            return RequestResult::stale_endpoint;
        }
    }
    if (!endpoint) return saw_id ? RequestResult::stale_endpoint : RequestResult::missing_endpoint;
    if (!endpoint->connected) return RequestResult::missing_endpoint;
    if (!endpoint_consistent(*endpoint, endpoints)) return RequestResult::stale_endpoint;
    if (endpoint->claimed_by && *endpoint->claimed_by != r.id) return RequestResult::claimed;
    for (const auto& other : records) {
        if (other.id != r.id && other.connected && other.endpoint == endpoint->token) return RequestResult::claimed;
    }
    if (!layout_compatible(r.route, r.layout, endpoint->route, endpoint->layout)) return RequestResult::incompatible;
    return RequestResult::accepted;
}

LogicalState neutral_state(std::uint32_t packet) noexcept {
    LogicalState result{};
    result.packet = packet;
    return result;
}

bool same_controls(const LogicalState& a, const LogicalState& b) noexcept {
    return a.buttons == b.buttons && a.left_trigger == b.left_trigger && a.right_trigger == b.right_trigger &&
        a.left_x == b.left_x && a.left_y == b.left_y && a.right_x == b.right_x && a.right_y == b.right_y;
}

bool guitar_instrument(int type) noexcept { return type == 8 || type == 9; }
float guitar_tilt_value(const LogicalState& state) noexcept {
    const int byte = (32767 - static_cast<int>(state.right_y)) / 256;
    const int centered = std::max(-127, byte - 128);
    return static_cast<float>(centered) / 127.0f;
}
bool guitar_tilt_active(const LogicalState& state, float threshold) noexcept {
    return std::isfinite(threshold) && guitar_tilt_value(state) <= threshold;
}
bool usable_tilt_threshold(std::optional<float> threshold) noexcept {
    // Normal GHWT calibration clamps the trigger position to this range.
    return threshold && std::isfinite(*threshold) && *threshold >= -1.0f && *threshold <= 0.0f;
}
LogicalState neutral_for_instrument(std::uint32_t packet, int type) noexcept {
    auto state = neutral_state(packet);
    // RY=0 is slightly negative after the engine's byte quantization and can
    // activate Star Power at the legal calibrated threshold of zero.
    if (guitar_instrument(type)) state.right_y = std::numeric_limits<std::int16_t>::min();
    return state;
}
std::uint32_t one_shot_action_levels(const LogicalState& state, int type,
                                     std::optional<float> threshold) noexcept {
    std::uint32_t result = state.buttons;
    if (guitar_instrument(type)) {
        result &= ~static_cast<std::uint32_t>(guitar_fret_buttons);
        if (!usable_tilt_threshold(threshold) || guitar_tilt_active(state, *threshold)) result |= guitar_tilt_action;
    }
    // SIODevice_ReadData converts trigger levels strictly greater than 30
    // into its trigger button states. No other continuous axis is one-shot.
    if (state.left_trigger > 30) result |= left_trigger_action;
    if (state.right_trigger > 30) result |= right_trigger_action;
    return result;
}
LogicalState suppress_reconnect_actions(LogicalState state, std::uint32_t blocked,
                                        int type, std::optional<float>) noexcept {
    const auto fret_mask = guitar_instrument(type) ? guitar_fret_buttons : 0;
    state.buttons &= static_cast<std::uint16_t>(~(blocked & ~static_cast<std::uint32_t>(fret_mask)));
    if (guitar_instrument(type) && (blocked & guitar_tilt_action))
        state.right_y = std::numeric_limits<std::int16_t>::min();
    if (blocked & left_trigger_action) state.left_trigger = 0;
    if (blocked & right_trigger_action) state.right_trigger = 0;
    return state;
}
std::uint32_t resume_blocking_actions(std::uint32_t blocked, std::optional<float> threshold) noexcept {
    return usable_tilt_threshold(threshold) ? blocked : blocked & ~guitar_tilt_action;
}

PacketTracker::PacketTracker(std::uint32_t packet) noexcept : last_(neutral_state(packet)) {}
LogicalState PacketTracker::publish(LogicalState sampled, bool force_change) noexcept {
    sampled.packet = last_.packet + ((force_change || !same_controls(sampled, last_)) ? 1u : 0u);
    last_ = sampled;
    return sampled;
}
LogicalState PacketTracker::neutral(bool force_change) noexcept { return publish(neutral_state(0), force_change); }

void ReleaseGate::reset(std::uint32_t held) noexcept { blocked_ = held; }
std::uint32_t ReleaseGate::filter(std::uint32_t levels) noexcept {
    blocked_ &= levels;
    return levels & ~blocked_;
}
std::uint32_t ReleaseGate::blocked() const noexcept { return blocked_; }

bool ProfileChoice::selected() const noexcept {
    return status == ProfileStatus::selected_saved || status == ProfileStatus::selected_new;
}

ProfileChoice select_profile(std::string_view base, std::optional<std::string_view> saved,
                             std::span<const std::string> saved_keys,
                             std::span<const std::string> owned_keys) {
    if (!valid_guid(base)) return {};
    if (saved) {
        const auto ordinal = profile_ordinal(*saved, base);
        if (!ordinal) return {};
        if (std::any_of(owned_keys.begin(), owned_keys.end(), [&](const auto& k) { return equal_key(k, *saved); }))
            return {ProfileStatus::owned, {}, 0};
        const auto existing = std::find_if(saved_keys.begin(), saved_keys.end(), [&](const auto& k) { return equal_key(k, *saved); });
        if (existing == saved_keys.end()) return {};
        return {ProfileStatus::selected_saved, *existing, *ordinal};
    }
    std::optional<std::uint32_t> maximum;
    const auto observe = [&](const auto& keys) {
        for (const auto& key : keys) {
            if (const auto n = profile_ordinal(key, base); n && (!maximum || *n > *maximum)) maximum = *n;
        }
    };
    observe(saved_keys);
    observe(owned_keys);
    if (maximum == static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        return {ProfileStatus::exhausted, {}, 0};
    const auto ordinal = maximum ? *maximum + 1 : 0;
    std::string normalized(base);
    std::transform(normalized.begin(), normalized.end(), normalized.begin(), ascii_lower);
    return {ProfileStatus::selected_new, normalized + '_' + std::to_string(ordinal), ordinal};
}

bool transition_allowed(Presence from, Presence to) noexcept {
    if (from > Presence::ready || to > Presence::ready) return false;
    if (from == to) return true;
    switch (from) {
    case Presence::unobserved: return to == Presence::connected || to == Presence::prepared || to == Presence::awaiting_reclaim;
    case Presence::connected: return to == Presence::missing_reserved;
    case Presence::missing_reserved: return to == Presence::awaiting_reclaim || to == Presence::prepared;
    case Presence::awaiting_reclaim: return to == Presence::missing_reserved || to == Presence::prepared;
    case Presence::prepared: return to == Presence::synchronizing || to == Presence::missing_reserved || to == Presence::awaiting_reclaim;
    case Presence::synchronizing: return to == Presence::ready || to == Presence::missing_reserved || to == Presence::awaiting_reclaim;
    case Presence::ready: return to == Presence::connected || to == Presence::missing_reserved || to == Presence::awaiting_reclaim;
    }
    return false;
}

bool LossLatch::observe(bool was_connected, bool active) noexcept {
    if (!was_connected || !active) return false;
    if (++generation_ == 0) ++generation_;
    pending_ = true;
    return true;
}
bool LossLatch::acknowledge(std::uint64_t generation) noexcept {
    if (!pending_ || generation != generation_) return false;
    pending_ = false;
    return true;
}
bool LossLatch::pending() const noexcept { return pending_; }
std::uint64_t LossLatch::generation() const noexcept { return generation_; }

} // namespace gcr
