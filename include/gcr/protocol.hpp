// Generated from config/protocol.json. Run tools/generate_protocol.cjs.
#pragma once
#include <array>
#include <cstdint>
namespace gcr::protocol {
inline constexpr std::int32_t schema_version = 1;
inline constexpr std::size_t candidate_capacity = 32;
namespace field {
inline constexpr std::uint32_t schema = 0x4771beadu;
inline constexpr std::uint32_t native_cookie = 0x216dd724u;
inline constexpr std::uint32_t native_seq = 0xd88fa1a5u;
inline constexpr std::uint32_t loss_seq = 0xa9f25babu;
inline constexpr std::uint32_t topology_seq = 0xf4010919u;
inline constexpr std::uint32_t missing_mask = 0x28aacabcu;
inline constexpr std::uint32_t ambiguous_mask = 0xcef3e73cu;
inline constexpr std::uint32_t recovered_mask = 0x072c897au;
inline constexpr std::uint32_t phase = 0x4e422934u;
inline constexpr std::uint32_t pause_owned = 0x15541e17u;
inline constexpr std::uint32_t pause_ready = 0x0675c895u;
inline constexpr std::uint32_t ack_seq = 0xd5814bcdu;
inline constexpr std::uint32_t ack_result = 0xbd0a00a5u;
inline constexpr std::uint32_t candidate_count = 0x42c65061u;
inline constexpr std::uint32_t candidate_list_seq = 0xd95cf052u;
inline constexpr std::uint32_t proposal_token = 0x673f9765u;
inline constexpr std::uint32_t proposal_slot = 0x7390cae3u;
inline constexpr std::uint32_t proposal_seq = 0x6711e6d9u;
inline constexpr std::uint32_t challenge_error = 0xa6f0ca9cu;
inline constexpr std::uint32_t claim_blocked_mask = 0x3d4b8b52u;
inline constexpr std::uint32_t p0_sio = 0x48d58ec1u;
inline constexpr std::uint32_t p1_sio = 0x75b5a771u;
inline constexpr std::uint32_t p2_sio = 0x3215dda1u;
inline constexpr std::uint32_t p3_sio = 0x0f75f411u;
inline constexpr std::uint32_t script_cookie = 0x15c30d63u;
inline constexpr std::uint32_t script_seq = 0x699fd7d3u;
inline constexpr std::uint32_t observed_native_seq = 0x308eeeedu;
inline constexpr std::uint32_t request_seq = 0xa4ab6fe0u;
inline constexpr std::uint32_t request_kind = 0xbb9c64dcu;
inline constexpr std::uint32_t request_slot = 0x2c56f862u;
inline constexpr std::uint32_t request_token = 0xfddfe2e1u;
inline constexpr std::uint32_t request_loss_seq = 0x5cd7bb8eu;
inline constexpr std::uint32_t request_topology_seq = 0xef2b50c1u;
inline constexpr std::uint32_t request_candidate_list_seq = 0xcdcec061u;
inline constexpr std::uint32_t ui_phase = 0xea042da0u;
inline constexpr std::uint32_t resume_loss_seq = 0x0715715eu;
inline constexpr std::uint32_t active_mask = 0x6ef0ae1fu;
inline constexpr std::uint32_t playing = 0x2c06cc1du;
inline constexpr std::uint32_t network = 0x9f7b7843u;
inline constexpr std::uint32_t practice = 0x8013cbb1u;
inline constexpr std::uint32_t pause_eligible = 0x7f5bde19u;
inline constexpr std::uint32_t ui_safe = 0x779b2e16u;
inline constexpr std::uint32_t player_count = 0xc554c0dbu;
inline constexpr std::uint32_t p0_controller = 0x1a68d4f3u;
inline constexpr std::uint32_t p1_controller = 0x81cd989cu;
inline constexpr std::uint32_t p2_controller = 0xf6534a6cu;
inline constexpr std::uint32_t p3_controller = 0x6df60603u;
inline constexpr std::uint32_t p0_bot = 0x890e29ecu;
inline constexpr std::uint32_t p1_bot = 0xb46e005cu;
inline constexpr std::uint32_t p2_bot = 0xf3ce7a8cu;
inline constexpr std::uint32_t p3_bot = 0xceae533cu;
inline constexpr std::uint32_t c00_token = 0x357b4c1bu;
inline constexpr std::uint32_t c00_route = 0x6888cd59u;
inline constexpr std::uint32_t c00_compatible_mask = 0xf9a7e508u;
inline constexpr std::uint32_t c00_generation = 0x1642da4eu;
inline constexpr std::uint32_t c00_challenge = 0x06ee32cfu;
inline constexpr std::uint32_t c01_token = 0x930c47afu;
inline constexpr std::uint32_t c01_route = 0xceffc6edu;
inline constexpr std::uint32_t c01_compatible_mask = 0x7e012e4bu;
inline constexpr std::uint32_t c01_generation = 0x8de79621u;
inline constexpr std::uint32_t c01_challenge = 0xc760ed0fu;
inline constexpr std::uint32_t c02_token = 0xa2e45d32u;
inline constexpr std::uint32_t c02_route = 0xff17dc70u;
inline constexpr std::uint32_t c02_compatible_mask = 0x2d9b75cfu;
inline constexpr std::uint32_t c02_generation = 0xfa7944d1u;
inline constexpr std::uint32_t c02_challenge = 0x5e828b0eu;
inline constexpr std::uint32_t c03_token = 0x04935686u;
inline constexpr std::uint32_t c03_route = 0x5960d7c4u;
inline constexpr std::uint32_t c03_compatible_mask = 0xaa3dbe8cu;
inline constexpr std::uint32_t c03_generation = 0x61dc08beu;
inline constexpr std::uint32_t c03_challenge = 0x9f0c54ceu;
inline constexpr std::uint32_t c04_token = 0xc1346808u;
inline constexpr std::uint32_t c04_route = 0x9cc7e94au;
inline constexpr std::uint32_t c04_compatible_mask = 0x8aafc2c7u;
inline constexpr std::uint32_t c04_generation = 0x1544e131u;
inline constexpr std::uint32_t c04_challenge = 0xb637414du;
inline constexpr std::uint32_t c05_token = 0x674363bcu;
inline constexpr std::uint32_t c05_route = 0x3ab0e2feu;
inline constexpr std::uint32_t c05_compatible_mask = 0x0d090984u;
inline constexpr std::uint32_t c05_generation = 0x8ee1ad5eu;
inline constexpr std::uint32_t c05_challenge = 0x77b99e8du;
inline constexpr std::uint32_t c06_token = 0x56ab7921u;
inline constexpr std::uint32_t c06_route = 0x0b58f863u;
inline constexpr std::uint32_t c06_compatible_mask = 0x5e935200u;
inline constexpr std::uint32_t c06_generation = 0xf97f7faeu;
inline constexpr std::uint32_t c06_challenge = 0xee5bf88cu;
inline constexpr std::uint32_t c07_token = 0xf0dc7295u;
inline constexpr std::uint32_t c07_route = 0xad2ff3d7u;
inline constexpr std::uint32_t c07_compatible_mask = 0xd9359943u;
inline constexpr std::uint32_t c07_generation = 0x62da33c1u;
inline constexpr std::uint32_t c07_challenge = 0x2fd5274cu;
inline constexpr std::uint32_t c08_token = 0x0694027cu;
inline constexpr std::uint32_t c08_route = 0x5b67833eu;
inline constexpr std::uint32_t c08_compatible_mask = 0x1fb7aa96u;
inline constexpr std::uint32_t c08_generation = 0x104eacb0u;
inline constexpr std::uint32_t c08_challenge = 0xbc2dd38au;
inline constexpr std::uint32_t c09_token = 0xa0e309c8u;
inline constexpr std::uint32_t c09_route = 0xfd10888au;
inline constexpr std::uint32_t c09_compatible_mask = 0x981161d5u;
inline constexpr std::uint32_t c09_generation = 0x8bebe0dfu;
inline constexpr std::uint32_t c09_challenge = 0x7da30c4au;
inline constexpr std::uint32_t c10_token = 0xf9d14c85u;
inline constexpr std::uint32_t c10_route = 0xa422cdc7u;
inline constexpr std::uint32_t c10_compatible_mask = 0x16f553e9u;
inline constexpr std::uint32_t c10_generation = 0xcbd403cbu;
inline constexpr std::uint32_t c10_challenge = 0x9d4b7ea0u;
inline constexpr std::uint32_t c11_token = 0x5fa64731u;
inline constexpr std::uint32_t c11_route = 0x0255c673u;
inline constexpr std::uint32_t c11_compatible_mask = 0x915398aau;
inline constexpr std::uint32_t c11_generation = 0x50714fa4u;
inline constexpr std::uint32_t c11_challenge = 0x5cc5a160u;
inline constexpr std::uint32_t c12_token = 0x6e4e5dacu;
inline constexpr std::uint32_t c12_route = 0x33bddceeu;
inline constexpr std::uint32_t c12_compatible_mask = 0xc2c9c32eu;
inline constexpr std::uint32_t c12_generation = 0x27ef9d54u;
inline constexpr std::uint32_t c12_challenge = 0xc527c761u;
inline constexpr std::uint32_t c13_token = 0xc8395618u;
inline constexpr std::uint32_t c13_route = 0x95cad75au;
inline constexpr std::uint32_t c13_compatible_mask = 0x456f086du;
inline constexpr std::uint32_t c13_generation = 0xbc4ad13bu;
inline constexpr std::uint32_t c13_challenge = 0x04a918a1u;
inline constexpr std::uint32_t c14_token = 0x0d9e6896u;
inline constexpr std::uint32_t c14_route = 0x506de9d4u;
inline constexpr std::uint32_t c14_compatible_mask = 0x65fd7426u;
inline constexpr std::uint32_t c14_generation = 0xc8d238b4u;
inline constexpr std::uint32_t c14_challenge = 0x2d920d22u;
inline constexpr std::uint32_t c15_token = 0xabe96322u;
inline constexpr std::uint32_t c15_route = 0xf61ae260u;
inline constexpr std::uint32_t c15_compatible_mask = 0xe25bbf65u;
inline constexpr std::uint32_t c15_generation = 0x537774dbu;
inline constexpr std::uint32_t c15_challenge = 0xec1cd2e2u;
inline constexpr std::uint32_t c16_token = 0x9a0179bfu;
inline constexpr std::uint32_t c16_route = 0xc7f2f8fdu;
inline constexpr std::uint32_t c16_compatible_mask = 0xb1c1e4e1u;
inline constexpr std::uint32_t c16_generation = 0x24e9a62bu;
inline constexpr std::uint32_t c16_challenge = 0x75feb4e3u;
inline constexpr std::uint32_t c17_token = 0x3c76720bu;
inline constexpr std::uint32_t c17_route = 0x6185f349u;
inline constexpr std::uint32_t c17_compatible_mask = 0x36672fa2u;
inline constexpr std::uint32_t c17_generation = 0xbf4cea44u;
inline constexpr std::uint32_t c17_challenge = 0xb4706b23u;
inline constexpr std::uint32_t c18_token = 0xca3e02e2u;
inline constexpr std::uint32_t c18_route = 0x97cd83a0u;
inline constexpr std::uint32_t c18_compatible_mask = 0xf0e51c77u;
inline constexpr std::uint32_t c18_generation = 0xcdd87535u;
inline constexpr std::uint32_t c18_challenge = 0x27889fe5u;
inline constexpr std::uint32_t c19_token = 0x6c490956u;
inline constexpr std::uint32_t c19_route = 0x31ba8814u;
inline constexpr std::uint32_t c19_compatible_mask = 0x7743d734u;
inline constexpr std::uint32_t c19_generation = 0x567d395au;
inline constexpr std::uint32_t c19_challenge = 0xe6064025u;
inline constexpr std::uint32_t c20_token = 0x775e4b66u;
inline constexpr std::uint32_t c20_route = 0x2aadca24u;
inline constexpr std::uint32_t c20_compatible_mask = 0xfc738e8bu;
inline constexpr std::uint32_t c20_generation = 0x761e6f05u;
inline constexpr std::uint32_t c20_challenge = 0xead5ac50u;
inline constexpr std::uint32_t c21_token = 0xd12940d2u;
inline constexpr std::uint32_t c21_route = 0x8cdac190u;
inline constexpr std::uint32_t c21_compatible_mask = 0x7bd545c8u;
inline constexpr std::uint32_t c21_generation = 0xedbb236au;
inline constexpr std::uint32_t c21_challenge = 0x2b5b7390u;
inline constexpr std::uint32_t c22_token = 0xe0c15a4fu;
inline constexpr std::uint32_t c22_route = 0xbd32db0du;
inline constexpr std::uint32_t c22_compatible_mask = 0x284f1e4cu;
inline constexpr std::uint32_t c22_generation = 0x9a25f19au;
inline constexpr std::uint32_t c22_challenge = 0xb2b91591u;
inline constexpr std::uint32_t c23_token = 0x46b651fbu;
inline constexpr std::uint32_t c23_route = 0x1b45d0b9u;
inline constexpr std::uint32_t c23_compatible_mask = 0xafe9d50fu;
inline constexpr std::uint32_t c23_generation = 0x0180bdf5u;
inline constexpr std::uint32_t c23_challenge = 0x7337ca51u;
inline constexpr std::uint32_t c24_token = 0x83116f75u;
inline constexpr std::uint32_t c24_route = 0xdee2ee37u;
inline constexpr std::uint32_t c24_compatible_mask = 0x8f7ba944u;
inline constexpr std::uint32_t c24_generation = 0x7518547au;
inline constexpr std::uint32_t c24_challenge = 0x5a0cdfd2u;
inline constexpr std::uint32_t c25_token = 0x256664c1u;
inline constexpr std::uint32_t c25_route = 0x7895e583u;
inline constexpr std::uint32_t c25_compatible_mask = 0x08dd6207u;
inline constexpr std::uint32_t c25_generation = 0xeebd1815u;
inline constexpr std::uint32_t c25_challenge = 0x9b820012u;
inline constexpr std::uint32_t c26_token = 0x148e7e5cu;
inline constexpr std::uint32_t c26_route = 0x497dff1eu;
inline constexpr std::uint32_t c26_compatible_mask = 0x5b473983u;
inline constexpr std::uint32_t c26_generation = 0x9923cae5u;
inline constexpr std::uint32_t c26_challenge = 0x02606613u;
inline constexpr std::uint32_t c27_token = 0xb2f975e8u;
inline constexpr std::uint32_t c27_route = 0xef0af4aau;
inline constexpr std::uint32_t c27_compatible_mask = 0xdce1f2c0u;
inline constexpr std::uint32_t c27_generation = 0x0286868au;
inline constexpr std::uint32_t c27_challenge = 0xc3eeb9d3u;
inline constexpr std::uint32_t c28_token = 0x44b10501u;
inline constexpr std::uint32_t c28_route = 0x19428443u;
inline constexpr std::uint32_t c28_compatible_mask = 0x1a63c115u;
inline constexpr std::uint32_t c28_generation = 0x701219fbu;
inline constexpr std::uint32_t c28_challenge = 0x50164d15u;
inline constexpr std::uint32_t c29_token = 0xe2c60eb5u;
inline constexpr std::uint32_t c29_route = 0xbf358ff7u;
inline constexpr std::uint32_t c29_compatible_mask = 0x9dc50a56u;
inline constexpr std::uint32_t c29_generation = 0xebb75594u;
inline constexpr std::uint32_t c29_challenge = 0x919892d5u;
inline constexpr std::uint32_t c30_token = 0xbbf44bf8u;
inline constexpr std::uint32_t c30_route = 0xe607cabau;
inline constexpr std::uint32_t c30_compatible_mask = 0x1321386au;
inline constexpr std::uint32_t c30_generation = 0xab88b680u;
inline constexpr std::uint32_t c30_challenge = 0x7170e03fu;
inline constexpr std::uint32_t c31_token = 0x1d83404cu;
inline constexpr std::uint32_t c31_route = 0x4070c10eu;
inline constexpr std::uint32_t c31_compatible_mask = 0x9487f329u;
inline constexpr std::uint32_t c31_generation = 0x302dfaefu;
inline constexpr std::uint32_t c31_challenge = 0xb0fe3fffu;
}
inline constexpr std::uint32_t bridge_key = 0xa9f2946eu;
enum class Request : std::int32_t { none = 0, challenge = 1, commit = 2, resume = 3, cancel = 4 };
enum class Result : std::int32_t { none = 0, success = 1, stale = 2, invalid = 3, incompatible = 4, claimed = 5, vanished = 6, busy = 7, failed = 8 };
enum class Phase : std::int32_t { idle = 0, missing = 1, ambiguous = 2, ready = 3, countdown = 4, failed = 5 };
enum class UiPhase : std::int32_t { closed = 0, overview = 1, challenge = 2, proposal = 3, pending = 4, countdown = 5 };
enum class ChallengeStage : std::int32_t { idle = 0, neutral = 1, press = 2, release = 3, complete = 4, conflict = 5 };
struct CandidateKeys { std::uint32_t token; std::uint32_t route; std::uint32_t compatible_mask; std::uint32_t generation; std::uint32_t challenge; };
inline constexpr std::array<CandidateKeys, candidate_capacity> candidate_keys = {{
  { field::c00_token, field::c00_route, field::c00_compatible_mask, field::c00_generation, field::c00_challenge },
  { field::c01_token, field::c01_route, field::c01_compatible_mask, field::c01_generation, field::c01_challenge },
  { field::c02_token, field::c02_route, field::c02_compatible_mask, field::c02_generation, field::c02_challenge },
  { field::c03_token, field::c03_route, field::c03_compatible_mask, field::c03_generation, field::c03_challenge },
  { field::c04_token, field::c04_route, field::c04_compatible_mask, field::c04_generation, field::c04_challenge },
  { field::c05_token, field::c05_route, field::c05_compatible_mask, field::c05_generation, field::c05_challenge },
  { field::c06_token, field::c06_route, field::c06_compatible_mask, field::c06_generation, field::c06_challenge },
  { field::c07_token, field::c07_route, field::c07_compatible_mask, field::c07_generation, field::c07_challenge },
  { field::c08_token, field::c08_route, field::c08_compatible_mask, field::c08_generation, field::c08_challenge },
  { field::c09_token, field::c09_route, field::c09_compatible_mask, field::c09_generation, field::c09_challenge },
  { field::c10_token, field::c10_route, field::c10_compatible_mask, field::c10_generation, field::c10_challenge },
  { field::c11_token, field::c11_route, field::c11_compatible_mask, field::c11_generation, field::c11_challenge },
  { field::c12_token, field::c12_route, field::c12_compatible_mask, field::c12_generation, field::c12_challenge },
  { field::c13_token, field::c13_route, field::c13_compatible_mask, field::c13_generation, field::c13_challenge },
  { field::c14_token, field::c14_route, field::c14_compatible_mask, field::c14_generation, field::c14_challenge },
  { field::c15_token, field::c15_route, field::c15_compatible_mask, field::c15_generation, field::c15_challenge },
  { field::c16_token, field::c16_route, field::c16_compatible_mask, field::c16_generation, field::c16_challenge },
  { field::c17_token, field::c17_route, field::c17_compatible_mask, field::c17_generation, field::c17_challenge },
  { field::c18_token, field::c18_route, field::c18_compatible_mask, field::c18_generation, field::c18_challenge },
  { field::c19_token, field::c19_route, field::c19_compatible_mask, field::c19_generation, field::c19_challenge },
  { field::c20_token, field::c20_route, field::c20_compatible_mask, field::c20_generation, field::c20_challenge },
  { field::c21_token, field::c21_route, field::c21_compatible_mask, field::c21_generation, field::c21_challenge },
  { field::c22_token, field::c22_route, field::c22_compatible_mask, field::c22_generation, field::c22_challenge },
  { field::c23_token, field::c23_route, field::c23_compatible_mask, field::c23_generation, field::c23_challenge },
  { field::c24_token, field::c24_route, field::c24_compatible_mask, field::c24_generation, field::c24_challenge },
  { field::c25_token, field::c25_route, field::c25_compatible_mask, field::c25_generation, field::c25_challenge },
  { field::c26_token, field::c26_route, field::c26_compatible_mask, field::c26_generation, field::c26_challenge },
  { field::c27_token, field::c27_route, field::c27_compatible_mask, field::c27_generation, field::c27_challenge },
  { field::c28_token, field::c28_route, field::c28_compatible_mask, field::c28_generation, field::c28_challenge },
  { field::c29_token, field::c29_route, field::c29_compatible_mask, field::c29_generation, field::c29_challenge },
  { field::c30_token, field::c30_route, field::c30_compatible_mask, field::c30_generation, field::c30_challenge },
  { field::c31_token, field::c31_route, field::c31_compatible_mask, field::c31_generation, field::c31_challenge },
}};
struct FieldDefinition { std::uint32_t key; std::int32_t initial; };
inline constexpr std::array<FieldDefinition, 211> fields = {{
  { field::schema, 1 },
  { field::native_cookie, 0 },
  { field::native_seq, 0 },
  { field::loss_seq, 0 },
  { field::topology_seq, 0 },
  { field::missing_mask, 0 },
  { field::ambiguous_mask, 0 },
  { field::recovered_mask, 0 },
  { field::phase, 0 },
  { field::pause_owned, 0 },
  { field::pause_ready, 0 },
  { field::ack_seq, 0 },
  { field::ack_result, 0 },
  { field::candidate_count, 0 },
  { field::candidate_list_seq, 0 },
  { field::proposal_token, 0 },
  { field::proposal_slot, -1 },
  { field::proposal_seq, 0 },
  { field::challenge_error, 0 },
  { field::claim_blocked_mask, 0 },
  { field::p0_sio, -1 },
  { field::p1_sio, -1 },
  { field::p2_sio, -1 },
  { field::p3_sio, -1 },
  { field::script_cookie, 0 },
  { field::script_seq, 0 },
  { field::observed_native_seq, 0 },
  { field::request_seq, 0 },
  { field::request_kind, 0 },
  { field::request_slot, -1 },
  { field::request_token, 0 },
  { field::request_loss_seq, 0 },
  { field::request_topology_seq, 0 },
  { field::request_candidate_list_seq, 0 },
  { field::ui_phase, 0 },
  { field::resume_loss_seq, 0 },
  { field::active_mask, 0 },
  { field::playing, 0 },
  { field::network, 0 },
  { field::practice, 0 },
  { field::pause_eligible, 0 },
  { field::ui_safe, 0 },
  { field::player_count, 0 },
  { field::p0_controller, -1 },
  { field::p1_controller, -1 },
  { field::p2_controller, -1 },
  { field::p3_controller, -1 },
  { field::p0_bot, 0 },
  { field::p1_bot, 0 },
  { field::p2_bot, 0 },
  { field::p3_bot, 0 },
  { field::c00_token, 0 },
  { field::c00_route, 0 },
  { field::c00_compatible_mask, 0 },
  { field::c00_generation, 0 },
  { field::c00_challenge, 0 },
  { field::c01_token, 0 },
  { field::c01_route, 0 },
  { field::c01_compatible_mask, 0 },
  { field::c01_generation, 0 },
  { field::c01_challenge, 0 },
  { field::c02_token, 0 },
  { field::c02_route, 0 },
  { field::c02_compatible_mask, 0 },
  { field::c02_generation, 0 },
  { field::c02_challenge, 0 },
  { field::c03_token, 0 },
  { field::c03_route, 0 },
  { field::c03_compatible_mask, 0 },
  { field::c03_generation, 0 },
  { field::c03_challenge, 0 },
  { field::c04_token, 0 },
  { field::c04_route, 0 },
  { field::c04_compatible_mask, 0 },
  { field::c04_generation, 0 },
  { field::c04_challenge, 0 },
  { field::c05_token, 0 },
  { field::c05_route, 0 },
  { field::c05_compatible_mask, 0 },
  { field::c05_generation, 0 },
  { field::c05_challenge, 0 },
  { field::c06_token, 0 },
  { field::c06_route, 0 },
  { field::c06_compatible_mask, 0 },
  { field::c06_generation, 0 },
  { field::c06_challenge, 0 },
  { field::c07_token, 0 },
  { field::c07_route, 0 },
  { field::c07_compatible_mask, 0 },
  { field::c07_generation, 0 },
  { field::c07_challenge, 0 },
  { field::c08_token, 0 },
  { field::c08_route, 0 },
  { field::c08_compatible_mask, 0 },
  { field::c08_generation, 0 },
  { field::c08_challenge, 0 },
  { field::c09_token, 0 },
  { field::c09_route, 0 },
  { field::c09_compatible_mask, 0 },
  { field::c09_generation, 0 },
  { field::c09_challenge, 0 },
  { field::c10_token, 0 },
  { field::c10_route, 0 },
  { field::c10_compatible_mask, 0 },
  { field::c10_generation, 0 },
  { field::c10_challenge, 0 },
  { field::c11_token, 0 },
  { field::c11_route, 0 },
  { field::c11_compatible_mask, 0 },
  { field::c11_generation, 0 },
  { field::c11_challenge, 0 },
  { field::c12_token, 0 },
  { field::c12_route, 0 },
  { field::c12_compatible_mask, 0 },
  { field::c12_generation, 0 },
  { field::c12_challenge, 0 },
  { field::c13_token, 0 },
  { field::c13_route, 0 },
  { field::c13_compatible_mask, 0 },
  { field::c13_generation, 0 },
  { field::c13_challenge, 0 },
  { field::c14_token, 0 },
  { field::c14_route, 0 },
  { field::c14_compatible_mask, 0 },
  { field::c14_generation, 0 },
  { field::c14_challenge, 0 },
  { field::c15_token, 0 },
  { field::c15_route, 0 },
  { field::c15_compatible_mask, 0 },
  { field::c15_generation, 0 },
  { field::c15_challenge, 0 },
  { field::c16_token, 0 },
  { field::c16_route, 0 },
  { field::c16_compatible_mask, 0 },
  { field::c16_generation, 0 },
  { field::c16_challenge, 0 },
  { field::c17_token, 0 },
  { field::c17_route, 0 },
  { field::c17_compatible_mask, 0 },
  { field::c17_generation, 0 },
  { field::c17_challenge, 0 },
  { field::c18_token, 0 },
  { field::c18_route, 0 },
  { field::c18_compatible_mask, 0 },
  { field::c18_generation, 0 },
  { field::c18_challenge, 0 },
  { field::c19_token, 0 },
  { field::c19_route, 0 },
  { field::c19_compatible_mask, 0 },
  { field::c19_generation, 0 },
  { field::c19_challenge, 0 },
  { field::c20_token, 0 },
  { field::c20_route, 0 },
  { field::c20_compatible_mask, 0 },
  { field::c20_generation, 0 },
  { field::c20_challenge, 0 },
  { field::c21_token, 0 },
  { field::c21_route, 0 },
  { field::c21_compatible_mask, 0 },
  { field::c21_generation, 0 },
  { field::c21_challenge, 0 },
  { field::c22_token, 0 },
  { field::c22_route, 0 },
  { field::c22_compatible_mask, 0 },
  { field::c22_generation, 0 },
  { field::c22_challenge, 0 },
  { field::c23_token, 0 },
  { field::c23_route, 0 },
  { field::c23_compatible_mask, 0 },
  { field::c23_generation, 0 },
  { field::c23_challenge, 0 },
  { field::c24_token, 0 },
  { field::c24_route, 0 },
  { field::c24_compatible_mask, 0 },
  { field::c24_generation, 0 },
  { field::c24_challenge, 0 },
  { field::c25_token, 0 },
  { field::c25_route, 0 },
  { field::c25_compatible_mask, 0 },
  { field::c25_generation, 0 },
  { field::c25_challenge, 0 },
  { field::c26_token, 0 },
  { field::c26_route, 0 },
  { field::c26_compatible_mask, 0 },
  { field::c26_generation, 0 },
  { field::c26_challenge, 0 },
  { field::c27_token, 0 },
  { field::c27_route, 0 },
  { field::c27_compatible_mask, 0 },
  { field::c27_generation, 0 },
  { field::c27_challenge, 0 },
  { field::c28_token, 0 },
  { field::c28_route, 0 },
  { field::c28_compatible_mask, 0 },
  { field::c28_generation, 0 },
  { field::c28_challenge, 0 },
  { field::c29_token, 0 },
  { field::c29_route, 0 },
  { field::c29_compatible_mask, 0 },
  { field::c29_generation, 0 },
  { field::c29_challenge, 0 },
  { field::c30_token, 0 },
  { field::c30_route, 0 },
  { field::c30_compatible_mask, 0 },
  { field::c30_generation, 0 },
  { field::c30_challenge, 0 },
  { field::c31_token, 0 },
  { field::c31_route, 0 },
  { field::c31_compatible_mask, 0 },
  { field::c31_generation, 0 },
  { field::c31_challenge, 0 },
}};
}
