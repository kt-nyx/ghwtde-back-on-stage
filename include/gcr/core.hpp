// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace gcr {

enum class Route : std::uint8_t { sdl_gamecontroller, sdl_joystick, xinput };

// Counts describe the interpretation exposed to the reader, rather than a
// manufacturer's name. A nonzero semantic_id pins a known mapping/layout.
// The supported snapshot limits are 32 axes, 64 buttons and 64 hats.
struct Layout {
    std::uint16_t axes{};
    std::uint16_t buttons{};
    std::uint16_t hats{};
    std::uint64_t semantic_id{};
};

struct Identity {
    std::string model;
    std::string serial;
    std::string physical_path;
    bool physical_path_verified{};
    std::string route_hint; // e.g. XInput#0; never strong physical identity.
};

using RecordId = std::uint32_t;
struct EndpointToken {
    // Both fields are nonzero. One inventory has at most one live generation
    // of an id; raw/mapped aliases must carry their shared claim on each view.
    std::uint64_t id{};
    std::uint64_t generation{};
    friend bool operator==(const EndpointToken&, const EndpointToken&) = default;
};

struct RecordView {
    RecordId id{};
    std::uint64_t generation{};
    Route route{};
    Layout layout;
    Identity identity;
    bool connected{};
    bool ever_connected{};
    std::optional<EndpointToken> endpoint;
};

struct EndpointView {
    EndpointToken token;
    Route route{};
    Layout layout;
    Identity identity;
    bool connected{};
    std::optional<RecordId> claimed_by;
};

bool layout_compatible(Route expected_route, const Layout& expected,
                       Route candidate_route, const Layout& candidate) noexcept;
enum class IdentityConfidence : std::uint8_t { none, model, route_hint, physical_path, serial };
IdentityConfidence identity_confidence(const Identity& expected, const Identity& candidate) noexcept;

enum class MatchKind : std::uint8_t {
    none, already_connected, strong_identity, unique_substitution, ambiguous
};
struct MatchResult {
    MatchKind kind{MatchKind::none};
    std::optional<EndpointToken> endpoint;
};
// Supply the complete current record/endpoint sets. This prevents a local
// first-match decision from claiming an endpoint needed by another player.
// Unique model substitution never overrides contradictory known serials or
// verified physical identities; explicit user reclaim remains available.
MatchResult match_candidate(const RecordView& target, std::span<const RecordView> records,
                            std::span<const EndpointView> endpoints,
                            bool allow_unique_substitution = false);

struct ReclaimRequest {
    RecordId record{};
    std::uint64_t record_generation{};
    EndpointToken endpoint;
    std::uint32_t request_generation{};
};
enum class RequestResult : std::uint8_t {
    accepted, replay, stale_record, already_connected, missing_endpoint,
    stale_endpoint, claimed, incompatible
};
bool generation_is_newer(std::uint32_t candidate, std::uint32_t previous) noexcept;
RequestResult validate_reclaim(const ReclaimRequest&, const RecordView&,
                               std::span<const EndpointView>,
                               std::uint32_t last_request_generation,
                               std::span<const RecordView> records = {}) noexcept;

struct LogicalState {
    std::uint32_t packet{};
    std::uint16_t buttons{};
    std::uint8_t left_trigger{};
    std::uint8_t right_trigger{};
    std::int16_t left_x{};
    std::int16_t left_y{};
    std::int16_t right_x{};
    std::int16_t right_y{};
};
static_assert(sizeof(LogicalState) == 16);
static_assert(offsetof(LogicalState, buttons) == 4);
static_assert(offsetof(LogicalState, left_x) == 8);
LogicalState neutral_state(std::uint32_t packet) noexcept;
bool same_controls(const LogicalState&, const LogicalState&) noexcept;

constexpr std::uint32_t guitar_tilt_action = 1u << 16;
constexpr std::uint32_t left_trigger_action = 1u << 17;
constexpr std::uint32_t right_trigger_action = 1u << 18;
constexpr std::uint16_t guitar_fret_buttons = 0xf100;
bool guitar_instrument(int instrument_type) noexcept;
// The inspected engine quantizes/inverts RY before comparing normalized tilt
// against the player's calibrated threshold. RX is continuous whammy input.
float guitar_tilt_value(const LogicalState&) noexcept;
bool guitar_tilt_active(const LogicalState&, float threshold) noexcept;
bool usable_tilt_threshold(std::optional<float> threshold) noexcept;
LogicalState neutral_for_instrument(std::uint32_t packet, int instrument_type) noexcept;
std::uint32_t one_shot_action_levels(const LogicalState&, int instrument_type,
                                     std::optional<float> tilt_threshold) noexcept;
LogicalState suppress_reconnect_actions(LogicalState, std::uint32_t blocked_actions,
                                        int instrument_type,
                                        std::optional<float> tilt_threshold) noexcept;
// Recovery with unknown calibration suppresses tilt until known, but must not
// trap Continue forever. Uninterrupted initial input has no recovery gate.
// Buttons/triggers still require release.
std::uint32_t resume_blocking_actions(std::uint32_t blocked_actions,
                                      std::optional<float> tilt_threshold) noexcept;

class PacketTracker {
public:
    explicit PacketTracker(std::uint32_t initial_packet = 0) noexcept;
    LogicalState publish(LogicalState sampled, bool force_change = false) noexcept;
    LogicalState neutral(bool force_change = false) noexcept;
private:
    LogicalState last_;
};

// The caller supplies logical one-shot levels, including any thresholded axis
// actions. A held action stays suppressed until its first release/neutral.
class ReleaseGate {
public:
    void reset(std::uint32_t held_actions) noexcept;
    std::uint32_t filter(std::uint32_t action_levels) noexcept;
    std::uint32_t blocked() const noexcept;
private:
    std::uint32_t blocked_{};
};

enum class ProfileStatus : std::uint8_t { selected_saved, selected_new, invalid_key, owned, exhausted };
struct ProfileChoice {
    ProfileStatus status{ProfileStatus::invalid_key};
    std::string key;
    std::uint32_t ordinal{};
    bool selected() const noexcept;
};
// Saved/owned lists must include incomplete sections and pending reservations.
// Key comparisons follow the case-insensitive Windows INI convention.
ProfileChoice select_profile(std::string_view base_guid,
                             std::optional<std::string_view> saved_target,
                             std::span<const std::string> saved_keys,
                             std::span<const std::string> owned_keys);

enum class Presence : std::uint8_t {
    unobserved, connected, missing_reserved, awaiting_reclaim, prepared,
    synchronizing, ready
};
bool transition_allowed(Presence from, Presence to) noexcept;

class LossLatch {
public:
    // Call on a newly observed connected -> missing edge. Never-connected or
    // inactive assignments do not become score-protecting pause requests.
    bool observe(bool previously_observed_connected, bool active_participant) noexcept;
    bool acknowledge(std::uint64_t generation) noexcept;
    bool pending() const noexcept;
    std::uint64_t generation() const noexcept;
private:
    std::uint64_t generation_{};
    bool pending_{};
};

} // namespace gcr
