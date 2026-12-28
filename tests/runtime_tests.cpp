// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the production hooks against our own records and fake API providers.
// This TU never starts recovery, loads GHWTDE, opens real controllers, or runs
// game scripts. Including the implementations exposes their private test seams.
#include "../src/runtime.cpp"
#include "../src/platform.cpp"

#include <filesystem>
#include <chrono>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>

namespace gcr::runtime_test {
namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
struct alignas(4) TestField {
    std::uint8_t flags0 = 0xa5, flags1 = 0x5a, type = 1, reserved = 0xc7;
    std::uint32_t key = 0;
    int value = 0;
    std::uint32_t next = 0x12345678;
    operator int() const noexcept { return value; }
    TestField& operator=(int v) noexcept { value = v; return *this; }
    TestField& operator++() noexcept { ++value; return *this; }
};
static_assert(sizeof(TestField) == 16 && offsetof(TestField, key) == 4 &&
              offsetof(TestField, value) == 8 && offsetof(TestField, next) == 12);
struct TestStruct { std::map<std::uint32_t, TestField> values; };
TestStruct mailbox;
TestStruct alternateMailbox;
TestStruct* visibleBridge = &mailbox;
bool exposeMailbox = true, paused = false, pauseWorks = true;
int pauseCalls = 0, menuCalls = 0, pairCalls = 0, defaultCalls = 0;
unsigned recoveryOpenCalls = 0, keySamples = 0, foregroundLookups = 0, processQueries = 0, ownerUpdates = 0;
SHORT sampledKeyState = 0;
bool foregroundPresent = true, foregroundQueryWorks = true;
DWORD foregroundProcess = 0;
std::uint32_t lastMenuEvent = 0;
int scriptReady = 1;
int actualPlaying = 0, actualNetwork = 0, actualCountdown = 0;
unsigned globalLookups = 0;
unsigned forwardedReads = 0;
unsigned forwardedScores = 0, candidateTokenReads = 0;
LogicalState scoringReadResult{};
bool scoringReadsCoherent = false;
unsigned structureCreates = 0, structureLive = 0, failStructureCreate = 0;
std::vector<std::uint32_t> componentLookups;
unsigned bridgeReplacementCalls = 0, temporaryReplacementCalls = 0;
void* componentOverride = nullptr;
bool componentOverrideEnabled = false;
std::filesystem::path scratch;

struct Backend {
    bool attached = true;
    int instance = 42;
    int axesCount = 3, buttonsCount = 12, hatsCount = 1;
    std::array<short, 32> axes{};
    std::array<unsigned char, 64> buttons{}, hats{};
    std::array<short, 6> mappedAxes{};
    std::array<unsigned char, 21> mappedButtons{};
    LogicalState native{};
    DWORD nativeError = ERROR_SUCCESS;
    int nativeOnlySource = -1;
    bool mapped = true, failControllerOpen = false, failJoystickOpen = false;
    unsigned char guidTag = 3, capsType = 1, capsSubtype = 6;
    std::string name = "Offline controller", mappedName = "Offline mapped controller", serial, path;
    int controllerRefs = 0, joystickRefs = 0;
    unsigned updates = 0, stateReads = 0, opens = 0, closes = 0;
} backend;
std::vector<Backend*> sdlDevices{&backend};
std::array<Backend*,4> nativeDevices{};
bool separateNativeDevices = false;
Backend& handle_backend(void* handle) { return *static_cast<Backend*>(handle); }
Backend* indexed_backend(int index) { return index >= 0 && index < static_cast<int>(sdlDevices.size()) ? sdlDevices[index] : nullptr; }

void* __cdecl fake_global(std::uint32_t key) {
    ++globalLookups;
    return exposeMailbox && key == checksum("gcr_bridge") ? visibleBridge : nullptr;
}
int __cdecl fake_global_integer(std::uint32_t key) {
    if (key == checksum("playing_song")) return actualPlaying;
    if (key == checksum("is_network_game")) return actualNetwork;
    if (key == checksum("winport_in_countdown")) return actualCountdown;
    return key == checksum("gcr_ready") ? scriptReady : 0;
}
bool __fastcall fake_get(void* st, void*, std::uint32_t key, int* value) {
    if (st == &mailbox && key == protocol::candidate_keys[0].token) ++candidateTokenReads;
    auto& fields = static_cast<TestStruct*>(st)->values;
    const auto i = fields.find(key);
    if (i == fields.end() || i->second.type != 1) return false;
    *value = i->second;
    return true;
}
void __fastcall fake_set(void* st, void*, std::uint32_t key, int value) {
    if (st == &mailbox || st == &alternateMailbox) ++bridgeReplacementCalls;
    else ++temporaryReplacementCalls;
    static_cast<TestStruct*>(st)->values[key] = value;
}
void* __fastcall fake_component(void* st, void*, std::uint32_t key) {
    if (st == &mailbox || st == &alternateMailbox) componentLookups.push_back(key);
    if (componentOverrideEnabled) return componentOverride;
    auto& fields = static_cast<TestStruct*>(st)->values;
    const auto i = fields.find(key);
    if (i == fields.end()) return nullptr;
    if (!i->second.key) i->second.key = key;
    return &i->second;
}
void seed_bridge(TestStruct& bridge = mailbox) {
    bridge.values.clear();
    for (const auto& field : protocol::fields) {
        auto& node = bridge.values[field.key];
        node = field.initial; node.key = field.key;
    }
}
void __cdecl fake_run(std::uint32_t key) {
    if (key == checksum("do_gh3_pause")) { ++pauseCalls; if (pauseWorks) paused = true; }
    else if (key == checksum("gcr_open")) ++recoveryOpenCalls;
}
SHORT WINAPI fake_key_state(int key) { ++keySamples; return key == VK_F10 ? sampledKeyState : 0; }
HWND WINAPI fake_foreground_window() { ++foregroundLookups; return foregroundPresent ? reinterpret_cast<HWND>(&mailbox) : nullptr; }
DWORD WINAPI fake_window_process(HWND window, LPDWORD process) {
    ++processQueries;
    if (window != reinterpret_cast<HWND>(&mailbox) || !foregroundQueryWorks) return 0;
    *process = foregroundProcess; return 1;
}
void __cdecl fake_owner_update() { ++ownerUpdates; }
void* __cdecl fake_create() { ++structureCreates; if (structureCreates == failStructureCreate) return nullptr; ++structureLive; return new TestStruct; }
void __fastcall fake_init(void* st, void*) { static_cast<TestStruct*>(st)->values.clear(); }
void __cdecl fake_free(void* st) { if (st) { --structureLive; delete static_cast<TestStruct*>(st); } }
void __fastcall fake_checksum(void* st, void*, std::uint32_t key, std::uint32_t value) {
    static_cast<TestStruct*>(st)->values[key] = static_cast<int>(value);
}
void __fastcall fake_structure(void*, void*, std::uint32_t, void*) {}
void __cdecl fake_params(std::uint32_t, void* params) {
    ++menuCalls;
    lastMenuEvent = static_cast<std::uint32_t>(static_cast<TestStruct*>(params)->values[checksum("event")]);
}
bool __cdecl fake_pair(void*, void*) { ++pairCalls; return true; }
void __fastcall fake_defaults(void*, void*) { ++defaultCalls; }

void __cdecl fake_update() { ++backend.updates; }
void __cdecl fake_lock() {}
void __cdecl fake_unlock() {}
int __cdecl fake_attached(void* h) { return handle_backend(h).attached; }
int __cdecl fake_instance(void* h) { return handle_backend(h).instance; }
int __cdecl fake_axes(void* h) { return handle_backend(h).axesCount; }
int __cdecl fake_buttons(void* h) { return handle_backend(h).buttonsCount; }
int __cdecl fake_hats(void* h) { return handle_backend(h).hatsCount; }
short __cdecl fake_axis(void* h, int i) { auto& b = handle_backend(h); return i >= 0 && i < b.axesCount && i < 32 ? b.axes[i] : 0; }
unsigned char __cdecl fake_button(void* h, int i) { auto& b = handle_backend(h); return i >= 0 && i < b.buttonsCount && i < 64 ? b.buttons[i] : 0; }
unsigned char __cdecl fake_hat(void* h, int i) { auto& b = handle_backend(h); return i >= 0 && i < b.hatsCount && i < 64 ? b.hats[i] : 0; }
short __cdecl fake_caxis(void* h, int i) { return i >= 0 && i < 6 ? handle_backend(h).mappedAxes[i] : 0; }
unsigned char __cdecl fake_cbutton(void* h, int i) { return i >= 0 && i < 21 ? handle_backend(h).mappedButtons[i] : 0; }
void* __cdecl fake_joystick(void* h) { return h; }
int __cdecl fake_count() { return static_cast<int>(sdlDevices.size()); }
int __cdecl fake_no_devices() { return 0; }
int __cdecl fake_device_id(int index) { auto b = indexed_backend(index); return b ? b->instance : -1; }
int __cdecl fake_is_controller(int index) { auto b = indexed_backend(index); return b && b->mapped; }
void* __cdecl fake_open_controller(int index) { auto b = indexed_backend(index); if (!b || b->failControllerOpen) return nullptr; ++b->opens; ++b->controllerRefs; return b; }
void* __cdecl fake_open_joystick(int index) { auto b = indexed_backend(index); if (!b || b->failJoystickOpen) return nullptr; ++b->opens; ++b->joystickRefs; return b; }
void __cdecl fake_close_controller(void* h) { auto& b = handle_backend(h); ++b.closes; --b.controllerRefs; }
void __cdecl fake_close_joystick(void* h) { auto& b = handle_backend(h); ++b.closes; --b.joystickRefs; }
const char* __cdecl fake_name(int index) { auto b = indexed_backend(index); return b ? b->name.c_str() : nullptr; }
const char* __cdecl fake_mapped_name(int index) { auto b = indexed_backend(index); return b ? b->mappedName.c_str() : nullptr; }
const char* __cdecl fake_path(int index) { auto b = indexed_backend(index); return b ? b->path.c_str() : nullptr; }
const char* __cdecl fake_serial(void* h) { return handle_backend(h).serial.c_str(); }
SdlGuid __cdecl fake_guid(int index) { SdlGuid guid{}; if (auto b = indexed_backend(index)) guid.bytes[0] = b->guidTag; return guid; }
void __cdecl fake_guid_string(SdlGuid guid, char* out, int count) { if (count < 33) return; for (unsigned i = 0; i < 16; ++i) std::snprintf(out + i * 2, 3, "%02x", guid.bytes[i]); }
DWORD WINAPI fake_state(DWORD source, LogicalState* out) {
    if (separateNativeDevices) { auto b = source < nativeDevices.size() ? nativeDevices[source] : nullptr; if (!b) return ERROR_DEVICE_NOT_CONNECTED; ++b->stateReads; *out = b->native; return b->nativeError; }
    ++backend.stateReads;
    *out = backend.native;
    return backend.nativeOnlySource >= 0 && source != static_cast<DWORD>(backend.nativeOnlySource)
        ? ERROR_DEVICE_NOT_CONNECTED : backend.nativeError;
}
DWORD WINAPI fake_caps(DWORD source, DWORD, void* out) {
    auto bytes = static_cast<unsigned char*>(out);
    std::memset(bytes, 0, 20);
    if (separateNativeDevices) { auto b = source < nativeDevices.size() ? nativeDevices[source] : nullptr; if (!b) return ERROR_DEVICE_NOT_CONNECTED; bytes[0] = b->capsType; bytes[1] = b->capsSubtype; return b->nativeError; }
    bytes[0] = backend.capsType; bytes[1] = backend.capsSubtype;
    return backend.nativeOnlySource >= 0 && source != static_cast<DWORD>(backend.nativeOnlySource)
        ? ERROR_DEVICE_NOT_CONNECTED : backend.nativeError;
}
void __fastcall raw_reader(void*, void*, LogicalState* out) {
    *out = {};
    out->left_x = shim_jaxis(&backend, 0);
    // A real device update here would make a mixed-frame result. The actual
    // import shims must keep the complete reader on the captured snapshot.
    backend.axes[1] = 999;
    backend.buttons[0] = 0;
    shim_jupdate();
    out->left_y = shim_jaxis(&backend, 1);
    out->buttons = shim_jbutton(&backend, 0) ? 0x1000 : 0;
}
void __fastcall mapped_reader(void*, void*, LogicalState* out) {
    *out = {};
    out->left_x = shim_caxis(&backend, 0);
    backend.mappedAxes[1] = 999;
    backend.mappedButtons[0] = 0;
    shim_cupdate();
    out->left_y = shim_caxis(&backend, 1);
    out->buttons = shim_cbutton(&backend, 0) ? 0x1000 : 0;
}
void __fastcall native_reader(void* object, void*, LogicalState* out) {
    state_hook(static_cast<DWORD>(at<int>(object, 0x230)), out);
}
void __fastcall device_reader(void* object, void*, LogicalState* out) {
    if (at<unsigned char>(object, 8)) { native_reader(object, nullptr, out); return; }
    *out = {};
    if (at<unsigned char>(object, 9)) {
        auto h = at<void*>(object, 4);
        out->left_x = shim_jaxis(h, 0); out->left_y = shim_jaxis(h, 1);
        out->buttons = shim_jbutton(h, 0) ? 0x2000 : 0;
    } else {
        auto h = at<void*>(object, 0);
        out->left_x = shim_caxis(h, 0); out->left_y = shim_caxis(h, 1);
        out->right_y = shim_caxis(h, 3);
        out->buttons = shim_cbutton(h, 0) ? 0x1000 : 0;
    }
}
void __fastcall forward_only_reader(void*, void*, LogicalState* out) {
    ++forwardedReads;
    *out = {};
    out->buttons = 0x2000;
}
void __fastcall forward_score(void*, void*) { ++forwardedScores; }
void __fastcall mutate_then_read_score(void*, void*) {
    ++forwardedScores;
    backend.nativeError = ERROR_DEVICE_NOT_CONNECTED;
    backend.native.buttons = 0;
    native_read_hook(records.front().object, nullptr, &scoringReadResult);
    LogicalState repeated{};
    native_read_hook(records.front().object, nullptr, &repeated);
    scoringReadsCoherent = same_controls(scoringReadResult, repeated);
}
void __fastcall native_mutating_reader(void*, void*, LogicalState* out) {
    backend.native.buttons = 0;
    backend.native.left_x = 999;
    backend.nativeError = ERROR_DEVICE_NOT_CONNECTED;
    state_hook(0, out);
}

struct Object {
    alignas(16) std::array<unsigned char, 0x744> bytes{};
    alignas(16) std::array<unsigned char, 0x400> sio{};
    LogicalState cache{};
    std::array<char, 256> profile{};
    Object(int type = 8) {
        at<LogicalState*>(bytes.data(), 0x228) = &cache;
        at<char*>(bytes.data(), 0x88) = profile.data();
        at<int>(bytes.data(), 0x340) = type;
    }
    void bind_slot(int slot) {
        at<void*>(bytes.data(), 0x33c) = sio.data();
        at<int>(bytes.data(), 0x22c) = slot;
        at<int>(sio.data(), 0x10) = slot + 10;
    }
};

struct Fixture {
    std::array<Object, 4> objects;
    std::vector<unsigned char> fakeImage;
    Fixture() : fakeImage(0x26aa00) {
        records.clear(); records.reserve(32); candidates.clear(); tokenTable.clear(); lastTopology.clear();
        installed = installAttempted = failed = serviceBusy = false;
        epochDepth = translationDepth = 0; translating = nullptr; fresh = nullptr; capturing = false;
        inputEpoch = 0;
        de = nullptr; exe = nullptr; inputThread = GetCurrentThreadId();
        topologyDirty = false; removedRecords = 0;
        publicationDirty = false;
        lastServiceMicros = lastSdlMicros = 0;
        serviceTimeValid = sdlSampled = candidatePublicationValid = false;
        scoringContextSeen = false;
        candidatePublicationBridge = nullptr; publishedCandidates.fill(0);
        for (auto& id : watchedIds) id = -1;
        topologyGeneration = 1; lossSequence = nativeSequence = 0; cookie = 1;
        lastRequest = lastScriptSequence = 0; lastBridge = nullptr; lastHeartbeat = lastInventory = 0;
        bridgeStartupStage = 0;
        bridgeReady = playing = networkGame = practice = uiSafe = false;
        pauseEligible = true; lastUiPhase = 0;
        activeMask = missingMask = ambiguousMask = recoveredMask = 0;
        barrier = pauseOwned = pauseFailed = resumeAccepted = false;
        nativeResumePending = false; nativeResumeLoss = 0;
        observedUserPause = newPauseRequired = false;
        lossPending = failoverSent = freshDiscoveryBlocked = registryFullLogged = false;
        privateFallbackSent = false;
        profileInventoryTruncatedLogged = false;
        nativePhase = ackResult = ackSeq = 0;
        challengeSlot = proposalSlot = -1; challengeStage = 0; challengeTopology = challengeToken = proposalToken = proposalSequence = 0;
        challengeStates.fill(0); nextToken = 1;
        challengeError = 0; challengeOwnedBaseline.fill(0);
        nativeGenerations.fill(1); nativeConnected.fill(false); xinputMask = 0;
        seed_bridge(); alternateMailbox.values.clear(); visibleBridge = &mailbox;
        exposeMailbox = true; paused = false; pauseWorks = true;
        pauseCalls = menuCalls = pairCalls = defaultCalls = 0;
        recoveryOpenCalls = keySamples = foregroundLookups = processQueries = ownerUpdates = 0;
        sampledKeyState = 0; foregroundPresent = foregroundQueryWorks = true;
        foregroundProcess = GetCurrentProcessId(); recoveryHotkeyHeld = true;
        recoveryKeyState = fake_key_state; recoveryForegroundWindow = fake_foreground_window;
        recoveryWindowProcess = fake_window_process; originalUpdate = fake_owner_update;
        structureCreates = structureLive = failStructureCreate = 0;
        lastMenuEvent = 0;
        scriptReady = 1; globalLookups = 0; componentLookups.clear();
        actualPlaying = actualNetwork = actualCountdown = 0; forwardedScores = candidateTokenReads = 0;
        componentOverrideEnabled = false; componentOverride = nullptr;
        forwardedReads = 0;
        backend = {};
        sdlDevices = {&backend}; nativeDevices.fill(nullptr); separateNativeDevices = false;
        getGlobal = fake_global;
        rejectedBridge = nullptr; findComponent = reinterpret_cast<Component>(&fake_component);
        getInteger = reinterpret_cast<GetInt>(&fake_get);
        setInteger = reinterpret_cast<SetInt>(&fake_set);
        setChecksum = reinterpret_cast<SetChecksum>(&fake_checksum);
        setStructure = reinterpret_cast<SetStruct>(&fake_structure);
        createStruct = fake_create; initStruct = reinterpret_cast<Member>(&fake_init); freeStruct = fake_free;
        runScript = fake_run; runParams = fake_params;
        static_assert(sizeof(paused) == 1);
        pauseFlag = reinterpret_cast<const volatile unsigned char*>(&paused);
        globalInteger = fake_global_integer;
        rawState = originalState = fake_state; rawCaps = fake_caps;
        originalRead = originalNativeRead = reinterpret_cast<Read>(&native_reader);
        for (auto& reader : originalScores) reader = reinterpret_cast<Member>(&forward_score);
        originalPairFunc = fake_pair; originalDefaults = reinterpret_cast<Member>(&fake_defaults);
        inputPath = nullptr;
        mappedDeviceName = fake_mapped_name;
        options = {};
        sdl = {};
        sdl.controllerUpdate = sdl.joystickUpdate = fake_update;
        sdl.lock = fake_lock; sdl.unlock = fake_unlock;
        sdl.attached = fake_attached; sdl.instanceId = fake_instance;
        sdl.numAxes = fake_axes; sdl.numButtons = fake_buttons; sdl.numHats = fake_hats;
        sdl.axis = fake_axis; sdl.button = fake_button; sdl.hat = fake_hat;
        sdl.controllerAxis = fake_caxis; sdl.controllerButton = fake_cbutton;
        sdl.controllerJoystick = fake_joystick;
        sdl.count = fake_count; sdl.deviceId = fake_device_id; sdl.isController = fake_is_controller;
        sdl.openController = fake_open_controller; sdl.openJoystick = fake_open_joystick;
        sdl.closeController = fake_close_controller; sdl.closeJoystick = fake_close_joystick;
        sdl.deviceGuid = fake_guid; sdl.guidString = fake_guid_string;
        sdl.name = fake_name; sdl.path = fake_path; sdl.serial = fake_serial;
    }
    ~Fixture() { records.clear(); candidates.clear(); de = nullptr; lastBridge = nullptr; inputPath = nullptr; fresh = nullptr; }
    Record& add(unsigned i, Route route = Route::xinput, int slot = -1, int type = 8) {
        auto& object = objects.at(i);
        at<int>(object.bytes.data(), 0x340) = type;
        if (slot >= 0) object.bind_slot(slot);
        Record r;
        r.object = object.bytes.data(); r.id = i; r.route = route; r.slot = slot;
        r.present = r.ever = r.eligible = true; r.instance = backend.instance; r.source = 0;
        r.generation = 1; r.name = "Offline controller"; r.profile = "test_profile_" + std::to_string(i);
        r.layout = route == Route::xinput ? Layout{4, 14, 0, 0x106} :
            Layout{static_cast<std::uint16_t>(route == Route::sdl_gamecontroller ? 6 : backend.axesCount),
                   static_cast<std::uint16_t>(backend.buttonsCount), static_cast<std::uint16_t>(backend.hatsCount), 0};
        r.identity.model = route == Route::xinput ? "xinput:01:06" : "test-model";
        r.tiltThreshold = -0.5f;
        at<unsigned char>(r.object, 8) = route == Route::xinput;
        at<unsigned char>(r.object, 9) = route == Route::sdl_joystick;
        if (route == Route::sdl_gamecontroller) at<void*>(r.object, 0) = &backend;
        if (route == Route::sdl_joystick) at<void*>(r.object, 4) = &backend;
        records.push_back(std::move(r));
        return records.back();
    }
    void expose_image() {
        de = reinterpret_cast<HMODULE>(fakeImage.data());
        *static_cast<int*>(address(0x26a7e8)) = static_cast<int>(records.size());
        for (const auto& r : records) static_cast<void**>(address(0x26a800))[r.id] = r.object;
    }
    void ready(unsigned players = 0) {
        using namespace protocol;
        mailbox.values[field::schema] = schema_version;
        mailbox.values[field::script_seq] = 1;
        mailbox.values[field::player_count] = static_cast<int>(players);
        mailbox.values[field::pause_eligible] = 1;
        bridge_consume();
        check(!bridgeReady, "fresh mailbox must handshake before use");
        mailbox.values[field::script_cookie] = static_cast<int>(cookie);
        mailbox.values[field::script_seq] = 2;
        bridge_consume();
        check(bridgeReady, "test script/native handshake completed");
    }
    void request(protocol::Request kind, unsigned sequence) {
        using namespace protocol;
        mailbox.values[field::request_kind] = static_cast<int>(kind);
        if (kind != Request::cancel) mailbox.values[field::ui_phase] = static_cast<int>(UiPhase::pending);
        mailbox.values[field::request_seq] = static_cast<int>(sequence);
        mailbox.values[field::request_loss_seq] = static_cast<int>(lossSequence);
        mailbox.values[field::request_topology_seq] = static_cast<int>(topologyGeneration);
        mailbox.values[field::request_candidate_list_seq] = static_cast<int>(topologyGeneration);
        ++mailbox.values[field::script_seq];
    }
};

std::array<LogicalState,4> mixedReadResults{};
bool mixedReadsCoherent = false, mutateMixedAfterCapture = false;
void __fastcall read_mixed_score(void*, void*) {
    ++forwardedScores;
    if (mutateMixedAfterCapture) {
        for (auto b : sdlDevices) b->attached = false;
        for (auto b : nativeDevices) if (b) b->nativeError = ERROR_DEVICE_NOT_CONNECTED;
    }
    mixedReadsCoherent = true;
    for (auto& r : records) {
        LogicalState second{};
        auto hook = r.route == Route::xinput ? native_read_hook : read_hook;
        hook(r.object, nullptr, &mixedReadResults[r.id]); hook(r.object, nullptr, &second);
        mixedReadsCoherent &= same_controls(mixedReadResults[r.id], second);
    }
}
struct MixedFixture {
    Fixture f;
    std::array<Backend,4> devices;
    MixedFixture() {
        for (unsigned i = 0; i < devices.size(); ++i) {
            auto& b = devices[i]; b.instance = 100 + static_cast<int>(i); b.guidTag = static_cast<unsigned char>(3 + i);
            b.serial = "serial-" + std::to_string(i); b.name = "Device " + std::to_string(i);
            b.axes[0] = b.mappedAxes[0] = b.native.left_x = static_cast<short>((i + 1) * 111);
            b.mappedAxes[3] = b.native.right_y = -32768;
        }
        devices[1].mapped = false; devices[3].capsSubtype = 1;
        sdlDevices = {&devices[0], &devices[1]}; separateNativeDevices = true;
        nativeDevices = {&devices[2], &devices[3], nullptr, nullptr};
        for (unsigned i = 0; i < devices.size(); ++i) {
            const auto route = i == 0 ? Route::sdl_gamecontroller : i == 1 ? Route::sdl_joystick : Route::xinput;
            auto& r = f.add(i, route, static_cast<int>(i), i == 1 ? 10 : i == 3 ? 0 : 8);
            r.instance = devices[i].instance;
            if (route == Route::xinput) {
                r.source = static_cast<int>(i - 2); at<int>(r.object, 0x230) = r.source;
                r.identity = native_identity(r.source, r.layout);
            } else {
                at<void*>(r.object, route == Route::sdl_gamecontroller ? 0 : 4) = &devices[i];
                r.identity = identity_from(static_cast<int>(i), &devices[i]);
                if (route == Route::sdl_gamecontroller) devices[i].controllerRefs = 1;
                else devices[i].joystickRefs = 1;
                watchedIds[r.id] = r.instance;
            }
        }
        originalRead = originalNativeRead = reinterpret_cast<Read>(&device_reader);
        mixedReadResults = {}; mixedReadsCoherent = mutateMixedAfterCapture = false;
    }
    void ready() {
        using namespace protocol;
        const std::uint32_t keys[] = {field::p0_controller, field::p1_controller, field::p2_controller, field::p3_controller};
        for (unsigned i = 0; i < 4; ++i) mailbox.values[keys[i]] = static_cast<int>(i % 2 ? i : i + 10);
        mailbox.values[field::playing] = 1;
        f.ready(4); installed = true; actualPlaying = 1; scoringContextSeen = true;
    }
};

void snapshots() {
    {
        Fixture f;
        auto& r = f.add(0, Route::sdl_joystick, -1, 0);
        backend.axes[0] = 111; backend.axes[1] = 222; backend.buttons[0] = 1;
        LogicalState out{};
        translate(r, &out, reinterpret_cast<Read>(&raw_reader));
        check(out.left_x == 111 && out.left_y == 222 && out.buttons == 0x1000,
              "production raw import shims keep one coherent snapshot while backend changes");
        check(backend.updates == 2, "original reader's nested update is suppressed");
        check(shim_jaxis(&backend, 1) == 999 && shim_jbutton(&backend, 0) == 0,
              "outside translation scope shims forward to backend");
        check(f.objects[0].cache.buttons == out.buttons && at<std::uint16_t>(r.object, 0x234) == out.buttons,
              "translation synchronizes logical cache and native mask");
    }
    {
        Fixture f;
        auto& r = f.add(0, Route::sdl_gamecontroller, -1, 0);
        backend.mappedAxes[0] = 333; backend.mappedAxes[1] = 444; backend.mappedButtons[0] = 1;
        LogicalState out{};
        translate(r, &out, reinterpret_cast<Read>(&mapped_reader));
        check(out.left_x == 333 && out.left_y == 444 && out.buttons == 0x1000,
              "production standardized shims preserve mapped snapshot values");
        check(backend.updates == 2 && shim_caxis(&backend, 1) == 999,
              "standardized nested update suppressed and outside forwarding restored");
    }
    {
        Fixture f;
        auto& r = f.add(0, Route::xinput, -1, 0);
        backend.native.buttons = 0x1000; backend.native.left_x = 123;
        LogicalState out{};
        translate(r, &out, reinterpret_cast<Read>(&native_mutating_reader));
        check(out.buttons == 0x1000 && out.left_x == 123 && backend.stateReads == 1,
              "native original reader consumes genuine cached state/error without re-poll");
        check(state_hook(0, &out) == ERROR_DEVICE_NOT_CONNECTED && out.left_x == 999 && backend.stateReads == 2,
              "native wrapper forwards error outside translation");
    }
}

void pause_flag_reads() {
    Fixture f;
    const auto ownedPauseFlag = pauseFlag;
    pauseFlag = nullptr;
    check(!is_paused(), "unavailable pause flag is treated as unpaused without a callback");
    unsigned char flag = 0;
    pauseFlag = &flag;
    check(!is_paused() && flag == 0, "zero pause byte is read without changing it");
    flag = 0x7f;
    check(is_paused() && is_paused() && flag == 0x7f,
          "any nonzero pause byte is true and repeated pause queries never modify it");
    pauseFlag = ownedPauseFlag;
}

void paused_song_translation() {
    Fixture f;
    auto& r = f.add(0, Route::xinput, 1);
    r.prime = true;
    playing = paused = true;
    backend.native.buttons = 0x1000;
    backend.native.right_x = 12345;
    backend.native.right_y = -32768;
    LogicalState out{};
    translate(r, &out, reinterpret_cast<Read>(&native_reader));
    check(is_paused() && paused && r.present && !r.prime && out.buttons == 0 && out.right_x == 12345 &&
          backend.stateReads == 1 && pauseCalls == 0 && menuCalls == 0,
          "connected guitar translation during a paused song reads the pause byte and gates held menu input without a script callback");
    backend.native.buttons = 0;
    translate(r, &out, reinterpret_cast<Read>(&native_reader));
    backend.native.buttons = 0x1000;
    translate(r, &out, reinterpret_cast<Read>(&native_reader));
    check(out.buttons == 0x1000 && paused && pauseCalls == 0 && menuCalls == 0,
          "new menu press after release works while song remains paused and no pause callback runs");
}

void reconnect_inputs() {
    Fixture f;
    auto& r = f.add(0, Route::xinput, 1);
    r.prime = true;
    backend.native.buttons = 0x1030; backend.native.right_x = 32767; backend.native.right_y = 32767;
    LogicalState out{};
    translate(r, &out, reinterpret_cast<Read>(&native_reader));
    check(out.buttons == 0 && out.right_x == 32767 && out.right_y == -32768,
          "held Green/menu plus Start/Back/tilt cannot click or activate on reconnect; whammy remains continuous");
    backend.native.buttons = 0; backend.native.right_y = -32768;
    translate(r, &out, reinterpret_cast<Read>(&native_reader));
    backend.native.buttons = 0x1000;
    translate(r, &out, reinterpret_cast<Read>(&native_reader));
    check(out.buttons == 0x1000, "fresh Green press after release works in menu");

    playing = true; paused = false; r.prime = true;
    backend.native.buttons = 0x1000;
    translate(r, &out, reinterpret_cast<Read>(&native_reader));
    check(out.buttons == 0x1000, "held fret level remains available during actual play");
    playing = false; backend.nativeError = ERROR_DEVICE_NOT_CONNECTED;
    translate(r, &out, reinterpret_cast<Read>(&native_reader));
    check(out.buttons == 0 && out.right_y == -32768 && !r.present,
          "production missing route emits calibrated inactive guitar tilt");
    check(same_controls(f.objects[0].cache, out) && at<std::uint16_t>(r.object,0x234) == 0,
          "missing output also clears the native cached logical state and button mask");
}

void uninterrupted_initial_tilt() {
    Fixture f;
    auto& r = f.add(0, Route::xinput, 1);
    r.tiltThreshold.reset();
    check(!r.prime && r.gate.blocked() == 0, "initial record has no recovery release gate");
    backend.native.right_y = 24000;
    LogicalState out{};
    translate(r, &out, reinterpret_cast<Read>(&native_reader));
    check(out.right_y == 24000,
          "uninterrupted initial guitar tilt passes through before player calibration is available");
    r.prime = true;
    translate(r, &out, reinterpret_cast<Read>(&native_reader));
    check(out.right_y == -32768 && (r.gate.blocked() & guitar_tilt_action) &&
          resume_blocking_actions(r.gate.blocked(), r.tiltThreshold) == 0,
          "actual recovery suppresses unknown tilt without trapping Continue");
}

void native_service_claims() {
    {
    Fixture f;
    auto& migrating = f.add(0, Route::xinput, 1);
    migrating.present = false; migrating.ever = true; migrating.source = 0;
    auto& startupAbsent = f.add(1, Route::xinput, 2);
    startupAbsent.present = startupAbsent.ever = false; startupAbsent.source = 1;
    // A startup-absent Windows source has no successful capability read yet.
    startupAbsent.identity = {}; startupAbsent.layout.semantic_id = 0;
    at<int>(startupAbsent.object, 0x230) = 1;
    backend.nativeOnlySource = 1;
    sdl.count = fake_no_devices;
    freshDiscoveryBlocked = true;
    f.expose_image(); installed = true;
    service(true);
    check(migrating.present && migrating.source == 1,
          "production service migrates a unique compatible lost controller into the live source");
    check(!startupAbsent.present,
          "startup-absent assigned native record cannot also claim a source recovered earlier in the same service");
    unsigned assignedPresent = 0;
    for (const auto& r : records) if (r.slot >= 0 && r.present && r.source == 1) ++assignedPresent;
    check(assignedPresent == 1 && candidates.size() == 1 && candidates[0].view.claimed_by == migrating.id,
          "one physical native source has exactly one assigned live owner after recovery");
    }
    {
        Fixture f;
        auto& startupAbsent = f.add(0, Route::xinput, 1);
        startupAbsent.present = startupAbsent.ever = false;
        startupAbsent.identity = {}; startupAbsent.layout.semantic_id = 0;
        auto& connectedSdl = f.add(1, Route::sdl_joystick, 2);
        backend.nativeOnlySource = 0;
        sdl.count = fake_no_devices;
        freshDiscoveryBlocked = true;
        f.expose_image(); installed = true;
        service(true);
        check(connectedSdl.present && !startupAbsent.present && !startupAbsent.ever,
              "unobserved assigned native source cannot automatically alias an uninterrupted SDL controller");
        check(startupAbsent.layout.semantic_id == 0x106 && startupAbsent.identity.model == "xinput:01:06" &&
              candidates.size() == 1 && !candidates[0].view.claimed_by && (ambiguousMask & 2),
              "refused automatic claim retains observed native descriptor and exposes ambiguous recovery");
        const auto currentRecords = views();
        const auto endpoints = endpoint_views();
        const ReclaimRequest request{startupAbsent.id, startupAbsent.generation, candidates[0].view.token, 1};
        check(validate_reclaim(request, view(startupAbsent), endpoints, 0, currentRecords) == RequestResult::accepted,
              "preserved native capabilities remain eligible for explicitly verified manual reclaim");
        startupAbsent.ever = true;
        service(true);
        check(!startupAbsent.present && connectedSdl.present,
              "normally observed lost native controller also refuses an uncertain automatic cross-API claim");
    }
}

void set_binding(void* object, unsigned key, short index, unsigned char kind,
                 unsigned char invert, short threshold) {
    auto entry = static_cast<unsigned char*>(object) + 0x18 + key * 6;
    at<short>(entry, 0) = index;
    at<unsigned char>(entry, 2) = kind;
    at<unsigned char>(entry, 3) = invert;
    at<short>(entry, 4) = threshold;
}
void candidate_binding_semantics() {
    {
        Fixture f;
        auto& target = f.add(0, Route::sdl_gamecontroller);
        set_binding(target.object, 4, -1, 0, 0, 0);
        set_binding(target.object, 10, 2, 1, 0, 100);
        Candidate c; c.index = 0; c.instance = backend.instance; c.view.route = Route::sdl_gamecontroller;
        backend.axes[2] = -500; backend.mappedAxes[2] = 100;
        check(candidate_confirm(c, target), "reclaim uses standardized axis and inclusive native threshold");
        set_binding(target.object, 10, 2, 1, 1, 100);
        backend.mappedAxes[2] = 99;
        check(candidate_confirm(c, target), "SDL inverted axis button means value <= threshold, not complement");
        backend.mappedAxes[2] = 101;
        check(!candidate_confirm(c, target), "SDL inverted axis above threshold is not a confirmation");
        c.view.route = Route::sdl_joystick;
        set_binding(target.object, 10, 0, 2, 0, 1);
        backend.hats[0] = 3;
        check(candidate_confirm(c, target), "cardinal hat binding includes its diagonals");
        set_binding(target.object, 10, 0, 2, 0, 3);
        check(!candidate_confirm(c, target), "unsupported diagonal hat binding is not invented by reclaim");
        check(backend.opens == backend.closes, "challenge releases only its own opened SDL references");
    }
    {
        Fixture f;
        auto& target = f.add(0, Route::xinput);
        set_binding(target.object, 4, -1, 0, 0, 0);
        set_binding(target.object, 10, 12, 0, 0, 0);
        Candidate c; c.source = 0; c.view.route = Route::xinput;
        backend.native.buttons = 0x4000;
        check(candidate_confirm(c, target), "native reclaim interprets saved Green binding rather than hardcoded A");
        backend.native.buttons = 0;
        set_binding(target.object, 10, 1, 1, 1, 100);
        backend.native.left_y = 100;
        check(candidate_confirm(c, target), "native original axis-button threshold is inclusive and ignores inversion flag");
        backend.native.left_y = 99;
        check(!candidate_confirm(c, target), "native confirmation follows high threshold direction");
        set_binding(target.object, 10, 0, 1, 0, 100);
        backend.native.left_x = 32767;
        check(!candidate_confirm(c, target), "native reader ignores source axis zero, so reclaim cannot rely on it");
        set_binding(target.object, 10, 0, 2, 0, 1);
        check(!candidate_confirm(c, target), "native source does not invent SDL hats");
    }
}

void numeric_component_writes() {
    using namespace protocol;
    {
        Fixture f;
        auto& node = mailbox.values[field::topology_seq];
        std::array<unsigned char, 16> expected{};
        std::memcpy(expected.data(), &node, expected.size());
        bridgeReady = true; lastBridge = &mailbox;
        for (int value = 1; value <= 128; ++value) {
            check(set(&mailbox, field::topology_seq, value), "existing integer payload update succeeds");
            std::memcpy(expected.data() + 8, &value, sizeof(value));
            check(std::memcmp(expected.data(), &node, expected.size()) == 0,
                  "repeated publication changes only four payload bytes, preserving flags, type, key and next pointer");
        }
        const auto lookedUp = componentLookups.size();
        check(set(&mailbox, field::topology_seq, 128) && componentLookups.size() == lookedUp && bridgeReplacementCalls == 0,
              "unchanged native integer avoids component mutation checks and all bridge updates avoid replacement setter");
    }
    for (unsigned failure = 0; failure < 5; ++failure) {
        Fixture f;
        auto& node = mailbox.values[field::topology_seq];
        struct Page {
            void* memory = nullptr;
            ~Page() { if (memory) VirtualFree(memory, 0, MEM_RELEASE); }
        } page;
        alignas(4) std::array<unsigned char, 20> unaligned{};
        if (failure == 0) mailbox.values.erase(field::topology_seq);
        if (failure == 1) node.type = 3;
        if (failure == 2) node.key ^= 1;
        if (failure == 3) {
            std::memcpy(unaligned.data() + 1, &node, sizeof(node));
            componentOverrideEnabled = true; componentOverride = unaligned.data() + 1;
        }
        if (failure == 4) {
            page.memory = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            check(page.memory != nullptr, "allocate own component protection fixture");
            std::memcpy(page.memory, &node, sizeof(node));
            DWORD previous = 0;
            check(VirtualProtect(page.memory, 4096, PAGE_READONLY, &previous) != FALSE,
                  "protect own component fixture read-only");
            componentOverrideEnabled = true; componentOverride = page.memory;
        }
        bridgeReady = true; lastBridge = &mailbox;
        check(!set(&mailbox, field::topology_seq, 7) && rejectedBridge == &mailbox &&
              !bridgeReady && lastBridge == nullptr && bridgeReplacementCalls == 0,
              "missing, mistyped, mismatched, unaligned or read-only component quarantines bridge without native replacement");
        if (failure == 4)
            check(static_cast<const TestField*>(page.memory)->value == 0,
                  "read-only payload remains unchanged instead of faulting");
        componentOverrideEnabled = false; componentOverride = nullptr;
        const auto lookups = componentLookups.size();
        check(!set(&mailbox, field::loss_seq, 11) && mailbox.values[field::loss_seq] == 0 &&
              componentLookups.size() == lookups,
              "quarantined pointer refuses subsequent fields without another component lookup");
        mailbox.values[field::script_seq] = 1;
        bridge_consume(); bridge_publish();
        check(rejectedBridge == &mailbox && !bridgeReady && componentLookups.size() == lookups,
              "consumer and publisher cannot resume mutation through the rejected pointer");

        scriptReady = 0;
        bridge_consume();
        check(rejectedBridge == nullptr, "script readiness reset ends the rejected pointer's lifecycle");
        auto& repaired = mailbox.values[field::topology_seq];
        repaired = TestField{}; repaired.key = field::topology_seq;
        scriptReady = 1;
        bridge_consume();
        check(rejectedBridge == nullptr && lastBridge == &mailbox &&
              mailbox.values[field::native_cookie] == static_cast<int>(cookie),
              "same address becomes eligible only after explicit script lifecycle reset");
    }
    {
        Fixture f;
        mailbox.values[field::topology_seq].type = 3;
        check(!set(&mailbox, field::topology_seq, 4), "create rejected bridge fixture");
        seed_bridge(alternateMailbox);
        alternateMailbox.values[field::script_seq] = 1;
        visibleBridge = &alternateMailbox;
        bridge_consume();
        check(rejectedBridge == nullptr && lastBridge == &alternateMailbox &&
              alternateMailbox.values[field::native_cookie] == static_cast<int>(cookie),
              "a distinct bridge instance starts a new validated handshake after old pointer rejection");
    }
}

void bridge_startup_lifecycle() {
    using namespace protocol;
    Fixture f;
    mailbox.values[field::schema] = schema_version;
    mailbox.values[field::script_seq] = 1;
    scriptReady = 0;
    bridge_consume(); bridge_publish();
    check(globalLookups == 0 && componentLookups.empty() && !bridgeReady && lastBridge == nullptr,
          "unready script prevents all bridge structure lookups and writes even when a visible bridge exists");

    scriptReady = 1;
    mailbox.values[field::script_seq] = 0;
    bridge_consume(); bridge_publish();
    check(globalLookups == 1 && componentLookups.empty() && !bridgeReady && lastBridge == nullptr,
          "ready script without a first heartbeat permits read-only validation and no handshake mutation");

    mailbox.values[field::schema] = -1;
    mailbox.values[field::script_seq] = 1;
    bridge_consume(); bridge_publish();
    check(componentLookups.empty() && !bridgeReady && lastBridge == nullptr,
          "invalid schema cannot acquire a cookie or trigger native publication");

    mailbox.values[field::schema] = schema_version;
    bridge_consume();
    check(!bridgeReady && lastBridge == &mailbox && componentLookups.size() == 1 &&
          componentLookups.front() == field::native_cookie &&
          mailbox.values[field::native_cookie] == static_cast<int>(cookie),
          "first valid script heartbeat permits only the cookie handshake write");
    const auto handshakingLookups = globalLookups;
    bridge_publish();
    check(componentLookups.size() == 1 && globalLookups == handshakingLookups && nativeSequence == 0 &&
          mailbox.values[field::native_seq] == 0,
          "native publication remains inert before the script echoes the native cookie");

    mailbox.values[field::script_cookie] = static_cast<int>(cookie);
    mailbox.values[field::script_seq] = 2;
    bridge_consume(); bridge_publish();
    check(bridgeReady && nativeSequence == 1 && mailbox.values[field::native_seq] == 1 && componentLookups.size() > 1,
          "echoed cookie and a later heartbeat enable the full production publisher");

    const auto readyLookups = globalLookups;
    const auto readyWrites = componentLookups.size();
    scriptReady = 0;
    bridge_consume(); bridge_publish();
    check(!bridgeReady && lastBridge == nullptr && globalLookups == readyLookups && componentLookups.size() == readyWrites,
          "loss of script readiness clears the borrowed bridge pointer and stops all further bridge access");
}

void wrong_thread_forwarding() {
    Fixture f;
    auto& r = f.add(0, Route::xinput, 1);
    r.prime = true;
    installed = true; inputThread = GetCurrentThreadId() + 1;
    originalRead = originalNativeRead = reinterpret_cast<Read>(&forward_only_reader);
    bridgeReady = true; lastBridge = &mailbox;
    LogicalState out{};
    read_hook(r.object, nullptr, &out);
    check(out.buttons == 0x2000, "wrong-thread generic reader forwards the original result");
    native_read_hook(r.object, nullptr, &out);
    bridge_publish();
    check(forwardedReads == 2 && out.buttons == 0x2000 && r.prime &&
          backend.updates == 0 && backend.stateReads == 0 && globalLookups == 0 && componentLookups.empty(),
          "wrong-thread read hooks and publisher cannot sample input, change recovery state or access script globals");
}

void native_recovery_hotkey() {
    for (bool previous : {false, true}) for (bool down : {false, true})
        for (bool foreground : {false, true}) for (bool ready : {false, true}) {
            bool held = previous;
            check(recovery_open_edge(down, foreground, ready, held) ==
                  (down && !previous && foreground && ready) && held == down,
                  "F10 edge dispatch requires a new eligible foreground press and always latches the physical level");
        }
    Fixture f; f.ready(); f.expose_image(); installed = true;
    freshDiscoveryBlocked = true; sdl.count = fake_no_devices;
    backend.nativeError = ERROR_DEVICE_NOT_CONNECTED;
    constexpr SHORT down = static_cast<SHORT>(0x8000);
    sampledKeyState = down; update_hook();
    check(recoveryOpenCalls == 0 && recoveryHotkeyHeld,
          "F10 already held at startup cannot open recovery before an observed release");
    sampledKeyState = 0; update_hook(); sampledKeyState = down; update_hook(); update_hook();
    check(recoveryOpenCalls == 1 && ownerUpdates == 4 && keySamples == 4 && pauseCalls == 0 && menuCalls == 0,
          "owner update forwards, services recovery, then opens gcr_open once per foreground F10 press without pausing");
    sampledKeyState = 1; update_hook(); sampledKeyState = down; update_hook();
    check(recoveryOpenCalls == 2,
          "the asynchronous key-state low bit is not treated as a physically held F10 key");

    sampledKeyState = 0; update_hook(); foregroundProcess = GetCurrentProcessId() + 1;
    sampledKeyState = down; update_hook(); foregroundProcess = GetCurrentProcessId(); update_hook();
    check(recoveryOpenCalls == 2 && recoveryHotkeyHeld,
          "a press in another process is latched and cannot become a new press when game focus returns");
    sampledKeyState = 0; update_hook(); sampledKeyState = down; update_hook();
    check(recoveryOpenCalls == 3, "a fresh F10 press after returning to the game opens normally");

    sampledKeyState = 0; update_hook(); scriptReady = 0; service(true);
    sampledKeyState = down; update_hook();
    check(!bridgeReady && recoveryOpenCalls == 3 && recoveryHotkeyHeld,
          "unready scripts cannot receive a public-open call but still consume the held key level");
    scriptReady = 1; f.ready(); update_hook();
    check(recoveryOpenCalls == 3, "holding F10 across a new completed handshake cannot open recovery");
    sampledKeyState = 0; update_hook(); sampledKeyState = down; update_hook();
    check(recoveryOpenCalls == 4, "a new press after script readiness is established opens recovery");

    sampledKeyState = 0; update_hook(); foregroundPresent = false;
    auto queries = processQueries; sampledKeyState = down; update_hook();
    check(recoveryOpenCalls == 4 && processQueries == queries,
          "a missing foreground window is rejected without querying a null window's process");
    foregroundPresent = true; sampledKeyState = 0; update_hook(); foregroundQueryWorks = false;
    sampledKeyState = down; update_hook(); foregroundQueryWorks = true;
    check(recoveryOpenCalls == 4, "a failed foreground-process query cannot authorize recovery UI");

    sampledKeyState = 0; update_hook(); epochDepth = 1;
    sampledKeyState = down; update_hook(); epochDepth = 0; update_hook();
    check(recoveryOpenCalls == 4 && recoveryHotkeyHeld,
          "a press during a nested input epoch is latched without dispatching a script or opening on epoch exit");
    sampledKeyState = 0; sample_recovery_hotkey(); rejectedBridge = lastBridge;
    sampledKeyState = down; sample_recovery_hotkey(); rejectedBridge = nullptr;
    check(recoveryOpenCalls == 4, "a quarantined bridge cannot authorize the public entry point");
    sampledKeyState = 0; sample_recovery_hotkey(); auto runner = runScript; runScript = nullptr;
    sampledKeyState = down; sample_recovery_hotkey(); runScript = runner;
    check(recoveryOpenCalls == 4, "the entry point tolerates an unavailable script dispatcher without issuing a call");

    auto samples = keySamples; auto updates = ownerUpdates;
    inputThread = GetCurrentThreadId() + 1; update_hook();
    check(keySamples == samples && ownerUpdates == updates + 1 && recoveryOpenCalls == 4,
          "a non-owner update forwards but cannot sample F10 or dispatch recovery UI");
    inputThread = GetCurrentThreadId(); failed = true; update_hook();
    check(keySamples == samples && recoveryOpenCalls == 4,
          "a failed runtime forwards without polling global keyboard state");
}

void bridge_generations_and_requests() {
    using namespace protocol;
    Fixture f;
    f.ready();
    const auto old_cookie = cookie;
    ackSeq = 17; ackResult = static_cast<int>(Result::success); proposalToken = 90;
    proposalSlot = challengeSlot = 1; resumeAccepted = true; lastRequest = 19;
    // Reloaded script can reuse the exact same structure address.
    seed_bridge(); mailbox.values[field::schema] = schema_version; mailbox.values[field::script_seq] = 1;
    bridge_consume();
    check(cookie != old_cookie && !bridgeReady && ackSeq == 0 && proposalToken == 0 &&
          challengeSlot == -1 && !resumeAccepted && lastRequest == 0,
          "same-address script reload invalidates cookie, request, proposal and acknowledgement");
    mailbox.values[field::script_cookie] = static_cast<int>(cookie); mailbox.values[field::script_seq] = 2;
    bridge_consume();
    check(bridgeReady, "reload requires and accepts a fresh handshake");
    lastRequest = 20;
    f.request(Request::cancel, 19); bridge_consume();
    check(lastRequest == 20 && ackSeq == 19 && ackResult == static_cast<int>(Result::stale),
          "old request cannot execute after a newer request");
    f.request(Request::cancel, 21); mailbox.values[field::request_loss_seq] = static_cast<int>(lossSequence + 1); bridge_consume();
    check(ackResult == static_cast<int>(Result::stale), "mismatched loss generation rejected");
    f.request(Request::cancel, 22); bridge_consume();
    check(ackResult == static_cast<int>(Result::success), "current request accepted");
    const auto sequence = nativeSequence;
    bridge_publish();
    check(mailbox.values[field::native_seq] == static_cast<int>(sequence + 1) &&
          mailbox.values[field::ack_seq] == 22, "production publisher exposes coherent request acknowledgement");
}

void commit_and_resume_guards() {
    using namespace protocol;
    Fixture f;
    auto& r = f.add(0, Route::xinput, 1);
    r.present = false;
    mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
    f.ready(1);
    Candidate c; c.source = 1; c.view.route = Route::xinput; c.view.layout = r.layout;
    c.view.identity = r.identity; c.view.connected = true; c.view.token = {0x100000001ull, 8};
    candidates.push_back(c);
    const auto token = token_for(c.view.token);
    proposalToken = token; proposalSlot = 1;
    mailbox.values[field::request_slot] = 1; mailbox.values[field::request_token] = static_cast<int>(token);
    f.request(Request::commit, 1); bridge_consume();
    check(!r.present && ackResult == static_cast<int>(Result::invalid),
          "reclaim commit cannot run while an offline song is still unpaused");
    paused = true;
    f.request(Request::commit, 2); bridge_consume();
    check(r.present && r.source == 1 && at<int>(r.object, 0x230) == 1 && ackResult == static_cast<int>(Result::success),
          "paused validated reclaim updates physical native source and preserves record");
    check(r.slot == 1 && r.profile == "test_profile_0" && r.generation == 2,
          "commit preserves logical slot/profile and advances generation");

    f.request(Request::resume, 3); bridge_consume();
    check(!resumeAccepted && ackResult == static_cast<int>(Result::busy),
          "resume waits for actual post-commit input synchronization");
    backend.native.buttons = 0x10; backend.native.right_y = -32768;
    LogicalState synchronized{};
    translate(r, &synchronized, reinterpret_cast<Read>(&native_reader));
    check(!r.prime && (synchronized.buttons & 0x10) == 0,
          "actual original-reader translation seeds and suppresses a held Start action");
    f.request(Request::resume, 4); bridge_consume();
    check(!resumeAccepted && ackResult == static_cast<int>(Result::busy),
          "synchronized but held one-shot still blocks Continue");
    backend.native.buttons = 0;
    translate(r, &synchronized, reinterpret_cast<Read>(&native_reader));

    auto& unused = f.add(1, Route::xinput, 2);
    unused.present = false;
    barrier = true; pauseOwned = true; lossPending = true;
    f.request(Request::resume, 5); bridge_consume();
    check(resumeAccepted && ackResult == static_cast<int>(Result::success),
          "unused missing saved controller cannot block active player's resume");
    resumeAccepted = false; r.gate.reset(guitar_tilt_action); r.tiltThreshold.reset();
    f.request(Request::resume, 6); bridge_consume();
    check(resumeAccepted && ackResult == static_cast<int>(Result::success),
          "unknown tilt calibration alone cannot trap production Continue gate");
}

void pause_and_failover() {
    {
        Fixture f;
        playing = bridgeReady = lossPending = true; activeMask = missingMask = 2; uiSafe = false;
        actualPlaying = 1;
        check(protect_scoring() && barrier && paused && pauseOwned && pauseCalls == 1,
              "actual pause is established before scoring even when menu display is not safe yet");
        check(protect_scoring() && pauseCalls == 1, "repeated scoring does not toggle an existing pause");
    }
    {
        Fixture f;
        playing = bridgeReady = lossPending = true; pauseWorks = false; activeMask = missingMask = 2;
        actualPlaying = 1;
        check(!protect_scoring() && !barrier && pauseFailed && pauseCalls == 1,
              "failed pause degrades to recovery-only rather than independently freezing scoring");
        check(!protect_scoring() && pauseCalls == 1, "failed pause episode does not repeatedly run script");
    }
    {
        Fixture f;
        playing = bridgeReady = lossPending = networkGame = true;
        actualPlaying = actualNetwork = 1;
        check(!protect_scoring() && pauseCalls == 0, "online transport recovery never pauses local scoring clock");
    }
    {
        Fixture f;
        f.ready();
        barrier = pauseOwned = true; paused = true; lastUiPhase = 1;
        mailbox.values[protocol::field::schema] = -1;
        bridge_consume(); bridge_consume();
        check(menuCalls == 1 && barrier && paused && !bridgeReady,
              "lost script bridge requests native pause menu once while preserving real pause");
    }
    {
        Fixture f;
        f.ready();
        barrier = pauseOwned = paused = true;
        exposeMailbox = false;
        bridge_publish();
        check(!bridgeReady && lastBridge == nullptr && menuCalls == 0,
              "publisher detects replacement before the consumer observes script readiness loss");
        scriptReady = 0;
        bridge_consume(); bridge_consume();
        check(menuCalls == 1 && barrier && paused && failoverSent && pauseCalls == 0,
              "lost readiness after pointer replacement restores native menu once without unpausing");
    }
    {
        Fixture f;
        f.ready();
        barrier = pauseOwned = paused = true;
        bridgeReady = false;
        mailbox.values[protocol::field::script_seq] = 0;
        bridge_consume(); bridge_consume();
        check(menuCalls == 1 && barrier && paused && failoverSent && pauseCalls == 0 && lastBridge == nullptr,
              "visible valid-schema reload before its first tick restores native menu once despite prior unreadiness");
    }
    {
        Fixture f;
        auto& r = f.add(0, Route::xinput, 1);
        playing = bridgeReady = lossPending = paused = true; activeMask = 2;
        actualPlaying = 1;
        check(protect_scoring() && barrier && !pauseOwned && pauseCalls == 0,
              "controller recovery respects a native pause already owned by the user");
        check(!r.prime && !r.gate.blocked(), "native resume fixture is fully synchronized");
        paused = false;
        check(!protect_scoring() && !barrier && !lossPending && pauseCalls == 0 && menuCalls == 0,
              "normal native Resume with synchronized controllers clears barrier without requiring private acknowledgement");
    }
    {
        Fixture f;
        auto& r = f.add(0, Route::xinput, 1);
        r.present = false;
        playing = bridgeReady = barrier = lossPending = true; activeMask = missingMask = 2;
        actualPlaying = 1;
        paused = pauseOwned = false;
        check(protect_scoring() && paused && pauseOwned && failoverSent && pauseCalls == 1 &&
              menuCalls == 1 && lastMenuEvent == checksum("menu_change"),
              "unsafe native Resume re-pauses and opens a native menu rather than leaving invisible scoring stops");
        check(protect_scoring() && pauseCalls == 1 && menuCalls == 1,
              "repeated scoring preserves restored native menu without repeated pause or menu calls");
        r.present = true; missingMask = 0; paused = false;
        check(!protect_scoring() && !barrier && !lossPending && !pauseOwned && !failoverSent &&
              pauseCalls == 1 && menuCalls == 1,
              "after reconnection normal Resume from fallback menu ends barrier without endless stops");
    }
    {
        Fixture f;
        playing = bridgeReady = lossPending = true; activeMask = missingMask = 2;
        actualPlaying = 1;
        pauseEligible = false;
        check(!protect_scoring() && !barrier && pauseCalls == 0,
              "song contexts that cannot safely pause do not establish a scoring barrier");
    }
}

std::string ini_read(const char* file, const char* section, const char* key) {
    char value[256]{};
    GetPrivateProfileStringA(section, key, "", value, sizeof(value), file);
    return value;
}
void __cdecl ini_string(const char* section, const char* key, const char* def, char* out, const char*) {
    GetPrivateProfileStringA(section, key, def, out, 128, inputPath);
}
std::string loadedProfile;
void __fastcall ini_grab(void* object, void*) {
    const auto key = at<char*>(object, 0x88);
    loadedProfile = key;
    char name[128]{}; string_hook(key, "DeviceName", "", name, "");
    if (!name[0]) { defaults_hook(object, nullptr); return; }
    at<short>(object, 0x18 + 10 * 6) = static_cast<short>(GetPrivateProfileIntA(key, "A", -1, inputPath));
}
void profiles_and_explicit_save() {
    Fixture f;
    const auto file = (scratch / "controller-profile-fixture.ini").string();
    inputPath = file.c_str();
    check(WritePrivateProfileStringA("saved_1", "A", "9", inputPath) != FALSE, "create own partial fixture");
    check(WritePrivateProfileStringA("unrelated", "keep", "untouched", inputPath) != FALSE, "create own unrelated fixture");
    originalString = ini_string; originalGrab = reinterpret_cast<Member>(&ini_grab);
    FreshContext context{f.objects[0].bytes.data(), "saved_1", "Offline fixture guitar", 1, false};
    fresh = &context;
    std::strcpy(f.objects[0].profile.data(), "temporary_2");
    grab_hook(context.object, nullptr);
    check(loadedProfile == "saved_1" && at<unsigned>(context.object, 0x94) == 1 &&
          at<short>(context.object, 0x18 + 10 * 6) == 9 && context.overlay,
          "actual scoped initialization selects exact profile and reads partial keys through metadata overlay");
    check(ini_read(inputPath, "saved_1", "DeviceName").empty() && ini_read(inputPath, "saved_1", "A") == "9" && defaultCalls == 0,
          "discovery leaves partial persistent profile unchanged");
    defaults_hook(context.object, nullptr);
    check(defaultCalls == 0, "fresh fallback guard suppresses native default persistence");
    fresh = nullptr;
    defaults_hook(context.object, nullptr);
    check(defaultCalls == 1, "ordinary unrelated default calls still forward");

    auto& selected = f.add(0, Route::xinput, -1, 10);
    selected.created = true; selected.profile = "saved_1"; selected.name = context.name;
    auto& other = f.add(1, Route::xinput, -1, 11);
    other.created = true; other.profile = "unselected_2";
    f.expose_image();
    TestStruct none; none.values[0xb30d9965u] = -1; none.values[0xf6d04971u] = 1;
    check(pairfunc_hook(&none, nullptr) && pairCalls == 1 &&
          ini_read(inputPath, "saved_1", "DeviceName").empty() &&
          ini_read(inputPath, "unselected_2", "DeviceName").empty(),
          "ordinary None assignment forwards without saving metadata for any discovered record");
    TestStruct params; params.values[0xb30d9965u] = 0; params.values[0xf6d04971u] = 1;
    check(pairfunc_hook(&params, nullptr) && pairCalls == 2, "explicit selected assignment forwards normal action");
    check(ini_read(inputPath, "saved_1", "DeviceName") == context.name &&
          ini_read(inputPath, "saved_1", "Type") == "Drums" &&
          ini_read(inputPath, "saved_1", "A") == "9", "explicit metadata completion preserves existing partial bindings and native drum spelling");
    check(ini_read(inputPath, "unselected_2", "DeviceName").empty() &&
          ini_read(inputPath, "unrelated", "keep") == "untouched", "assignment never persists other discovered profiles or unrelated settings");
    check(ensure_metadata(other) && ini_read(inputPath, "unselected_2", "Type") == "RBDrums",
          "explicit Rock Band drum metadata uses native loader spelling");
    std::cout << "own profile fixture: " << file << '\n';
}

void hot_path_measurement() {
    Fixture f;
    auto& target = f.add(0, Route::xinput, 1);
    f.add(1, Route::xinput);
    f.add(2, Route::xinput);
    f.ready();
    backend.native.right_y = -32768;
    LogicalState out{};
    translate(target, &out, reinterpret_cast<Read>(&native_reader));
    componentLookups.clear(); globalLookups = 0; backend.stateReads = backend.updates = 0;
    const auto start = std::chrono::steady_clock::now();
    for (unsigned i = 0; i < 1000; ++i) translate(target, &out, reinterpret_cast<Read>(&native_reader));
    const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
    std::cout << "hot-path 1000 original-reader translations: " << micros << "us, componentLookups=" << componentLookups.size()
              << ", globalLookups=" << globalLookups << ", SDLUpdates=" << backend.updates << ", nativeStateReads=" << backend.stateReads << '\n';
    check(componentLookups.empty() && globalLookups == 0 && backend.stateReads == 1000,
          "reader work has no bridge publication and samples only its target, independent of other registered native records");
    check(backend.updates <= 2 * (static_cast<unsigned>(micros / 1000) + 2),
          "SDL update work is coalesced instead of repeated for every reader");
}

void candidate_publication_changes() {
    using namespace protocol;
    Fixture f;
    auto& r = f.add(0, Route::xinput, 1); r.present = false;
    f.ready();
    Candidate c; c.source = 1; c.view.route = Route::xinput; c.view.layout = r.layout;
    c.view.identity = r.identity; c.view.connected = true; c.view.token = {0x100000001ull, 3};
    candidates.push_back(c);
    bridge_publish();
    const auto token = static_cast<int>(mailbox.values[candidate_keys[0].token]);
    check(token != 0 && mailbox.values[candidate_keys[0].compatible_mask] == 2,
          "candidate publication initially exposes its token and missing logical role");
    candidateTokenReads = 0; componentLookups.clear();
    for (unsigned i = 0; i < 1000; ++i) bridge_publish();
    check(candidateTokenReads == 0 && componentLookups.empty(),
          "unchanged candidate rows avoid all per-field native lookups and memory-region validation");
    candidates[0].view.claimed_by = r.id;
    bridge_publish();
    check(candidateTokenReads > 0 && mailbox.values[candidate_keys[0].compatible_mask] == 0,
          "candidate ownership change republishes compatibility without a topology event");
    seed_bridge(); mailbox.values[field::script_seq] = 1;
    bridge_consume();
    mailbox.values[field::script_cookie] = static_cast<int>(cookie); mailbox.values[field::script_seq] = 2;
    bridge_consume(); bridge_publish();
    check(mailbox.values[candidate_keys[0].token] == token,
          "same-address script reload invalidates value cache and restores candidate rows into new component nodes");
}

void immediate_loss_and_native_resume() {
    using namespace protocol;
    Fixture f;
    auto& r = f.add(0, Route::xinput, 1);
    mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
    f.ready(1);
    actualPlaying = 1; installed = true; scoringContextSeen = true;
    backend.nativeError = ERROR_DEVICE_NOT_CONNECTED;
    componentLookups.clear(); globalLookups = 0;
    score(0, nullptr);
    check(!r.present && paused && barrier && pauseOwned && failoverSent && forwardedScores == 0 &&
          pauseCalls == 1 && menuCalls == 1 && lastMenuEvent == checksum("menu_change"),
          "first score boundary detects loss, establishes true pause and opens the normal native menu immediately");
    check(componentLookups.empty() && globalLookups == 0,
          "immediate disconnect protection does not wait for a bridge service/publication boundary");
    paused = false;
    score(0, nullptr);
    check(paused && barrier && pauseCalls == 2 && menuCalls == 2 && forwardedScores == 0,
          "attempted native Resume while still missing re-pauses and opens the native menu again exactly once");
    f.expose_image(); freshDiscoveryBlocked = true; sdl.count = fake_no_devices;
    backend.nativeError = ERROR_SUCCESS; backend.nativeOnlySource = 0;
    backend.native.buttons = 0x10; backend.native.right_y = -32768;
    service(true);
    check(r.present && !r.prime && (r.gate.blocked() & 0x10) && paused && !resumeAccepted,
          "paused recovery runs the real binding reader to synchronize a returning controller without unpausing");
    paused = false;
    score(0, nullptr);
    check(paused && barrier && forwardedScores == 0 && pauseCalls == 3 && menuCalls == 3,
          "native Resume with a held reconnect action re-pauses and restores the visible menu once");
    backend.native.buttons = 0;
    service(true);
    check(!r.prime && !resume_blocking_actions(r.gate.blocked(), r.tiltThreshold) && paused,
          "service observes control release while gameplay bodies remain paused");
    paused = false;
    actualCountdown = 1;
    score(0, nullptr);
    check(barrier && nativeResumePending && !paused && forwardedScores == 0 && pauseCalls == 3 && menuCalls == 3,
          "accepted native Resume keeps scoring guarded until the normal game countdown ends");
    actualCountdown = 0;
    score(0, nullptr);
    check(!barrier && !paused && forwardedScores == 1 && !resumeAccepted && ackSeq == 0 &&
          pauseCalls == 3 && menuCalls == 3,
          "deliberate native Resume succeeds after synchronization without a private request or automatic resume");
}

void manual_pause_loss_lifecycle() {
    using namespace protocol;
    {
        Fixture f; auto& r = f.add(0, Route::xinput, 1);
        mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
        f.ready(1); actualPlaying = 1; installed = scoringContextSeen = true;
        f.expose_image(); freshDiscoveryBlocked = true; sdl.count = fake_no_devices;
        backend.nativeOnlySource = 0; backend.nativeError = ERROR_DEVICE_NOT_CONNECTED;
        paused = true; mailbox.values[field::pause_eligible] = 0;
        service(true);
        check(barrier && observedUserPause && !pauseOwned && lossPending && !r.present &&
              !pauseEligible && pauseCalls == 0 && menuCalls == 0 && forwardedScores == 0,
              "service adopts a loss inside the user's existing pause without scoring, eligibility, or pause/menu calls");
        service(true); service(true);
        check(lossSequence == 1 && observedUserPause && !pauseOwned && pauseCalls == 0 && menuCalls == 0,
              "remaining disconnected while manually paused preserves one passive loss episode");
        backend.nativeError = ERROR_SUCCESS; backend.native.buttons = 0x10; backend.native.right_y = -32768;
        service(true);
        check(r.present && !r.prime && (r.gate.blocked() & 0x10) && paused && !pauseOwned &&
              pauseCalls == 0 && menuCalls == 0,
              "service synchronizes a returning controller during the existing user pause and retains held-action gating");
        backend.native.buttons = 0; service(true);
        check(!resume_blocking_actions(r.gate.blocked(), r.tiltThreshold) && !r.prime && paused,
              "release is observed while no gameplay score callback runs during the manual pause");
        paused = false; actualCountdown = 1;
        score(0, nullptr);
        check(barrier && nativeResumePending && !pauseEligible && !paused && pauseCalls == 0 && menuCalls == 0,
              "deliberate user Resume keeps the adopted loss synchronized through the ordinary countdown");
        actualCountdown = 0; mailbox.values[field::pause_eligible] = 1;
        service(true); score(0, nullptr); score(0, nullptr);
        check(!barrier && !lossPending && !observedUserPause && !newPauseRequired && !paused &&
              forwardedScores == 2 && pauseCalls == 0 && menuCalls == 0,
              "restored eligibility after the long manual pause cannot re-arm a hidden pause from historical loss");
    }
    {
        Fixture f; auto& r = f.add(0, Route::xinput, 1);
        playing = actualPlaying = 1; activeMask = 2; paused = true; pauseEligible = false;
        mark_loss(r); recalc_masks(); paused = false; bridgeReady = false;
        check(!protect_scoring() && observedUserPause && barrier && !paused && pauseCalls == 0 && menuCalls == 0,
              "passive observation grants no permission to introduce a pause while that game state is excluded");
        pauseEligible = true;
        check(protect_scoring() && paused && pauseOwned && !observedUserPause && pauseCalls == 1 && menuCalls == 1,
              "an unresolved adopted loss is enforced only when the game state allows a new pause");
    }
    {
        Fixture f; auto& r = f.add(0, Route::xinput, 1);
        mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
        f.ready(1); actualPlaying = 1; installed = scoringContextSeen = true;
        f.expose_image(); freshDiscoveryBlocked = true; sdl.count = fake_no_devices;
        backend.nativeOnlySource = 0; backend.native.right_y = -32768;
        mailbox.values[field::pause_eligible] = 0; pauseEligible = false;
        mark_loss(r);
        service(true);
        LogicalState out{}; translate(r, &out, originalNativeRead);
        check(r.present && !r.prime && lossPending && !barrier && !protect_scoring() && pauseCalls == 0,
              "a brief fresh loss during active play remains pending after the device returns in an excluded state");
        pauseEligible = true;
        check(protect_scoring() && barrier && paused && pauseOwned && pauseCalls == 1 && menuCalls == 1,
              "a fresh active-play dropout still establishes its pause when eligibility returns despite no missing device");
    }
    for (bool userOwned : {false, true}) {
        Fixture f; auto& r = f.add(0, Route::xinput, 1);
        mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
        f.ready(1); actualPlaying = 1; installed = scoringContextSeen = true;
        f.expose_image(); freshDiscoveryBlocked = true; sdl.count = fake_no_devices;
        backend.nativeOnlySource = 0; backend.native.right_y = -32768;
        barrier = lossPending = true; pauseOwned = !userOwned; observedUserPause = userOwned;
        failoverSent = !userOwned; lossSequence = 4; paused = false; actualCountdown = 1;
        check(protect_scoring() && nativeResumePending && nativeResumeLoss == 4 && pauseCalls == 0,
              "an old loss has an accepted deliberate countdown before the next physical loss");
        mark_loss(r); service(true);
        LogicalState out{}; translate(r, &out, originalNativeRead); recalc_masks();
        check(r.present && !r.prime && !missingMask && newPauseRequired && !nativeResumePending && lossSequence == 5,
              "a new countdown loss remains a new episode even if the device returns and synchronizes before scoring");
        score(0, nullptr);
        check(paused && barrier && pauseOwned && !observedUserPause && !newPauseRequired &&
              !nativeResumePending && pauseCalls == 1 && menuCalls == 1 && forwardedScores == 0,
              "rapid return during a countdown cannot borrow either a user-owned or module-owned earlier Resume");
        paused = false; actualCountdown = 0; score(0, nullptr);
        check(!barrier && !lossPending && !paused && forwardedScores == 1 && pauseCalls == 1 && menuCalls == 1,
              "a new deliberate Resume after the fresh visible pause finishes normally");
    }
    {
        Fixture f; auto& r = f.add(0, Route::xinput, 1);
        mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
        f.ready(1); actualPlaying = 1; installed = scoringContextSeen = true;
        f.expose_image(); freshDiscoveryBlocked = true; sdl.count = fake_no_devices;
        backend.nativeOnlySource = 0; backend.native.right_y = -32768;
        barrier = pauseOwned = failoverSent = lossPending = paused = true; lossSequence = 4;
        mark_loss(r); service(true);
        check(r.present && !r.prime && pauseOwned && failoverSent && !observedUserPause && pauseCalls == 0 && menuCalls == 0,
              "a second loss while already protected preserves ownership and the existing normal menu's Resume permission");
        paused = false; actualCountdown = 0; score(0, nullptr);
        check(!barrier && !paused && forwardedScores == 1 && pauseCalls == 0 && menuCalls == 0,
              "normal Resume from the existing visible menu is not unnecessarily rejected after a paused reconnection");
    }
}

void authoritative_scoring_context() {
    using namespace protocol;
    for (bool online : {false, true}) {
        Fixture f;
        f.add(0, Route::xinput, 1);
        mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
        mailbox.values[field::network] = 0;
        f.ready(1);
        installed = true; actualPlaying = online ? 1 : 0; actualNetwork = online ? 1 : 0;
        backend.nativeError = ERROR_DEVICE_NOT_CONNECTED;
        barrier = lossPending = true;
        score(0, nullptr);
        check(forwardedScores == 1 && !paused && !barrier && !lossPending && pauseCalls == 0 &&
              playing == online && networkGame == online,
              "authoritative menu/network transition prevents pause despite stale offline-playing bridge fields");
    }
}

void authoritative_missing_reader_context() {
    using namespace protocol;
    for (bool online : {false, true}) {
        Fixture f;
        auto& r = f.add(0, Route::xinput, 1);
        mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
        f.ready(1);
        installed = true; actualPlaying = online ? 1 : 0; actualNetwork = online ? 1 : 0;
        backend.nativeError = ERROR_DEVICE_NOT_CONNECTED;
        LogicalState out{};
        native_read_hook(r.object, nullptr, &out);
        check(!r.present && !paused && !barrier && !lossPending && pauseCalls == 0 && menuCalls == 0 &&
              playing == online && networkGame == online,
              "missing-controller reader uses authoritative menu/network state before any pause attempt");
    }
}

void coherent_score_epoch() {
    using namespace protocol;
    Fixture f;
    auto& r = f.add(0, Route::xinput, 1);
    mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
    f.ready(1);
    installed = true; actualPlaying = 1; scoringContextSeen = true;
    backend.native.buttons = 0x1000; backend.native.right_y = -32768;
    originalScores[0] = reinterpret_cast<Member>(&mutate_then_read_score);
    backend.stateReads = 0;
    score(0, nullptr);
    check(forwardedScores == 1 && scoringReadResult.buttons == 0x1000 && scoringReadsCoherent && backend.stateReads == 1 &&
          r.present && !paused && pauseCalls == 0,
          "pre-score snapshot and nested original reader share one epoch even if the physical backend changes mid-body");
    score(0, nullptr);
    check(forwardedScores == 1 && backend.stateReads == 2 && !r.present && paused && barrier && pauseCalls == 1,
          "next score epoch detects the physical loss before forwarding another scoring body");
}

void pending_removal_precedes_score() {
    using namespace protocol;
    Fixture f;
    auto& r = f.add(0, Route::sdl_joystick, 1);
    mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
    f.ready(1);
    actualPlaying = 1; installed = true; scoringContextSeen = true;
    backend.attached = true; removedRecords.store(1u << r.id, std::memory_order_relaxed);
    score(0, nullptr);
    check(!r.present && backend.attached && paused && barrier && forwardedScores == 0 &&
          pauseCalls == 1 && menuCalls == 1 && lossSequence == 1 && (removedRecords.load() & 1u),
          "queued SDL removal protects scoring immediately even while physical attached state still looks live");
}

void bounded_service_work() {
    Fixture f;
    f.add(0, Route::xinput, 1);
    f.ready(); f.expose_image(); installed = true; freshDiscoveryBlocked = true;
    backend.nativeOnlySource = 0; sdl.count = fake_no_devices;
    service(true);
    componentLookups.clear(); globalLookups = 0;
    const auto start = monotonic_micros();
    for (unsigned i = 0; i < 1000; ++i) service();
    const auto micros = monotonic_micros() - start;
    check(globalLookups <= 2 * (static_cast<unsigned>(micros / 4000) + 2) && componentLookups.empty(),
          "repeated poll/update service calls share a bounded tick and unchanged bridge data does not mutate nodes");
    std::cout << "hot-path 1000 service calls: " << micros << "us, globalLookups=" << globalLookups
              << ", componentLookups=" << componentLookups.size() << '\n';
}

void four_player_mixed_snapshots() {
    MixedFixture m; m.ready();
    check(activeMask == 15, "four supported logical slots map independently across mixed controller routes");
    originalScores[0] = reinterpret_cast<Member>(&read_mixed_score);
    score(0, nullptr);
    for (unsigned i = 0; i < 4; ++i)
        check(mixedReadResults[i].left_x == static_cast<short>((i + 1) * 111),
              "raw, mapped and two independent native sources cannot contaminate another player's snapshot");
    check(mixedReadsCoherent && m.devices[2].stateReads == 1 && m.devices[3].stateReads == 1 && forwardedScores == 1,
          "repeated readers in a four-player score body share each controller's single physical snapshot");
    mutateMixedAfterCapture = true;
    score(0, nullptr);
    check(forwardedScores == 2 && mixedReadsCoherent && !paused,
          "all four controller snapshots remain coherent when every backend changes after precheck");
    score(0, nullptr);
    check(forwardedScores == 2 && missingMask == 15 && lossSequence == 4 && paused && pauseCalls == 1 && menuCalls == 1,
          "the following boundary catches all four physical losses and establishes one shared native pause");
}

void four_player_single_losses() {
    for (unsigned lost = 0; lost < 4; ++lost) {
        MixedFixture m; m.ready();
        std::array<std::string,4> profiles;
        for (unsigned i = 0; i < 4; ++i) profiles[i] = records[i].profile;
        if (lost < 2) m.devices[lost].attached = false;
        else m.devices[lost].nativeError = ERROR_DEVICE_NOT_CONNECTED;
        score(0, nullptr);
        check(missingMask == (1u << lost) && activeMask == 15 && paused && barrier && pauseCalls == 1 && menuCalls == 1,
              "loss of each raw, mapped or native participant protects the entire active band");
        for (unsigned i = 0; i < 4; ++i)
            check(records[i].present == (i != lost) && records[i].slot == static_cast<int>(i) && records[i].profile == profiles[i],
                  "one player's loss preserves every logical slot, other controller and saved profile");
    }
}

void participant_mapping_faults() {
    using namespace protocol;
    {
        MixedFixture m; m.ready();
        // Native paired IDs are10..13. This extra case represents inconsistent
        // or externally changed metadata, where an exact ID overlaps a slot.
        const int indices[] = {2,5,8,13};
        const std::uint32_t keys[] = {field::p0_controller,field::p1_controller,field::p2_controller,field::p3_controller};
        for (unsigned i = 0; i < 4; ++i) {
            at<int>(m.f.objects[i].sio.data(),0x10) = indices[i]; mailbox.values[keys[i]] = indices[i];
        }
        bridge_consume();
        check(activeMask == 15 && mailbox.values[field::p0_sio] == 0,
              "unique exact SIO IDs take priority over overlapping logical-slot fallback metadata");
        at<int>(m.f.objects[2].sio.data(),0x10) = 2;
        bridge_consume();
        check(mailbox.values[field::p0_sio] == -1 && !(activeMask & 1u),
              "duplicate exact SIO IDs fail closed instead of arbitrarily selecting a participant");
    }
    {
        MixedFixture m; m.ready();
        records[2].present = false; refresh_missing_mask();
        mailbox.values[field::p1_bot] = 1;
        mailbox.values[field::p1_sio].type = 3;
        barrier = pauseOwned = failoverSent = true; paused = false;
        bridge_consume();
        check(rejectedBridge == &mailbox && !bridgeReady && activeMask == 13,
              "failed native publication retains the complete newly computed participant mask, never a partial prefix");
        check(protect_scoring() && paused && barrier && pauseCalls == 1,
              "a later player's missing controller still prevents Resume after an earlier field rejects publication");
    }
}

void sdl_reclaim_ownership() {
    MixedFixture m;
    auto& mapped = records[0]; auto& raw = records[1];
    mapped.present = false; m.devices[0].attached = false;
    Backend returning = m.devices[0]; returning.instance = 500; returning.attached = true;
    returning.opens = returning.closes = 0; returning.controllerRefs = returning.joystickRefs = 0;
    sdlDevices = {&returning, &m.devices[1]};
    Candidate c; c.index = 0; c.instance = 500; c.view.route = Route::sdl_gamecontroller;
    c.view.layout = mapped.layout; c.view.identity = identity_from(0, &returning); c.view.connected = true;
    c.view.token = {2004,1};
    const auto profile = mapped.profile;
    check(commit(mapped, c) && mapped.slot == 0 && mapped.profile == profile && mapped.instance == 500,
          "mapped reclaim preserves the old player/profile while attaching the returning SDL instance");
    check(m.devices[0].controllerRefs == 0 && returning.controllerRefs == 1 && returning.joystickRefs == 0 &&
          m.devices[1].joystickRefs == 1,
          "mapped replacement closes its old owning controller reference without closing a borrowed joystick or another player");
    raw.present = false;
    Candidate alias = c; alias.view.route = Route::sdl_joystick; alias.view.layout = raw.layout; alias.view.claimed_by.reset();
    const auto opens = returning.opens;
    check(!commit(raw, alias) && returning.opens == opens && raw.instance == m.devices[1].instance,
          "raw API alias of an assigned mapped controller cannot be claimed by another player");

    mapped.present = false;
    Backend invalid = returning; invalid.instance = 501; invalid.axesCount = 33;
    invalid.controllerRefs = invalid.joystickRefs = 0; invalid.opens = invalid.closes = 0;
    sdlDevices[0] = &invalid;
    Candidate bad = c; bad.instance = 501; bad.view.claimed_by.reset();
    check(!commit(mapped, bad) && invalid.controllerRefs == 0 && invalid.opens == invalid.closes && returning.controllerRefs == 1,
          "failed mapped-open validation releases only the newly opened reference and preserves the prior handle");
}

void private_ui_lifecycle_guards() {
    using namespace protocol;
    Fixture f;
    auto& r = f.add(0, Route::xinput, 1);
    mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
    f.ready(1); actualPlaying = 1; lossSequence = 7;
    paused = barrier = pauseOwned = failoverSent = true;
    r.present = false; challengeSlot = proposalSlot = 1; proposalToken = 123;
    resumeAccepted = true; mailbox.values[field::ui_phase] = 0; mailbox.values[field::resume_loss_seq] = 0;
    bridge_consume();
    check(challengeSlot == -1 && proposalToken == 0 && proposalSlot == -1 && !resumeAccepted && paused,
          "closing private Recovery cancels its challenge/proposal and unstarted Resume permission without unpausing");
    f.request(Request::challenge, 1); mailbox.values[field::ui_phase] = 0;
    bridge_consume();
    check(ackResult == static_cast<int>(Result::invalid) && challengeSlot == -1,
          "a delayed challenge request cannot restart verification after its dialog has closed");
    r.present = true; refresh_missing_mask();
    f.request(Request::resume, 2); bridge_consume();
    check(resumeAccepted && ackResult == static_cast<int>(Result::success), "open private UI can request deliberate Resume");
    mailbox.values[field::resume_loss_seq] = 7; mailbox.values[field::ui_phase] = 0;
    actualCountdown = 1; paused = false;
    bridge_consume();
    check(barrier && resumeAccepted, "closing UI cannot bypass the actual native Resume countdown");
    actualCountdown = 0; bridge_consume();
    check(!barrier && !resumeAccepted && pauseCalls == 0,
          "started private countdown completes only after the real game countdown ends");
}

void initialization_and_allocation_faults() {
    for (unsigned failedCall : {1u,2u}) {
        Fixture f; paused = true; failStructureCreate = failedCall;
        native_menu_failover(false);
        check(structureLive == 0 && menuCalls == 0 && paused,
              "either temporary menu allocation failure frees the successful peer and preserves the true pause");
    }
    Fixture f;
    Candidate c; c.index = 0; c.instance = backend.instance; c.view.route = Route::sdl_joystick;
    std::string name;
    for (unsigned length : {0u,1u,127u,255u,256u,1024u}) {
        backend.name.assign(length, 'n');
        check(fresh_device_name(c, name) == (length < 256),
              "fresh initializer preflight accepts only SDL names that fit its native256-byte buffer");
    }
    backend.name = "raw name"; backend.mappedName.assign(256, 'm'); c.view.route = Route::sdl_gamecontroller;
    check(!fresh_device_name(c, name), "mapped initializer validates the actual mapped name rather than the shorter raw name");
    backend.mappedName = "SDL Good mapped controller";
    check(fresh_device_name(c, name) && name == "Good mapped controller", "fresh metadata uses the native display-name normalization");
    c.instance = -1;
    check(!fresh_device_name(c, name), "stale SDL index cannot reach native fresh initialization");
    nextToken = 0x80000000u; tokenTable.clear();
    const auto firstToken = token_for({1,1}), secondToken = token_for({2,1});
    check(firstToken > 0 && firstToken <= 0x7fffffffu && secondToken > 0 && secondToken <= 0x7fffffffu,
          "published candidate tokens remain positive31-bit values through the counter boundary");
}

void accepted_resume_bridge_loss() {
    using namespace protocol;
    {
        Fixture f; f.add(0, Route::xinput, 1);
        mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
        f.ready(1); actualPlaying = 1;
        lossSequence = 9; barrier = pauseOwned = resumeAccepted = true;
        actualCountdown = 1; paused = false; bridgeReady = false; lastBridge = nullptr;
        check(protect_scoring() && nativeResumePending && pauseCalls == 0,
              "accepted user Resume stays guarded through a countdown even if the private bridge disappears");
        actualCountdown = 0;
        check(!protect_scoring() && !barrier && !resumeAccepted && !paused && pauseCalls == 0 && menuCalls == 0,
              "an already started deliberate Resume can finish without a live private bridge or automatic unpause");
    }
    {
        Fixture f; f.add(0, Route::xinput, 1);
        mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
        f.ready(1); actualPlaying = 1; installed = scoringContextSeen = true;
        lossSequence = 9; barrier = pauseOwned = resumeAccepted = true;
        actualCountdown = 1; paused = false; backend.nativeError = ERROR_DEVICE_NOT_CONNECTED;
        score(0, nullptr);
        check(lossSequence == 10 && !resumeAccepted && paused && barrier && forwardedScores == 0 && menuCalls == 1,
              "new physical loss revokes the old accepted countdown and restores a visible pause before scoring");
        f.request(Request::resume, 1); mailbox.values[field::request_loss_seq] = 9;
        bridge_consume();
        check(ackResult == static_cast<int>(Result::stale) && !resumeAccepted,
              "a Resume request from the previous loss cannot authorize the newer disconnect episode");
    }
}

void private_ui_bridge_fallback_after_native_menu() {
    using namespace protocol;
    Fixture f; auto& r = f.add(0, Route::xinput, 1);
    mailbox.values[field::playing] = 1; mailbox.values[field::p0_controller] = 1;
    f.ready(1); actualPlaying = 1; installed = scoringContextSeen = true;
    backend.nativeError = ERROR_DEVICE_NOT_CONNECTED;
    score(0, nullptr);
    check(paused && barrier && failoverSent && menuCalls == 1, "loss first opens the ordinary native pause menu");
    mailbox.values[field::ui_phase] = static_cast<int>(UiPhase::overview);
    bridge_consume();
    exposeMailbox = false;
    bridge_consume(); bridge_consume();
    check(paused && barrier && failoverSent && privateFallbackSent && menuCalls == 2 &&
          lastMenuEvent == checksum("menu_replace") && pauseCalls == 1,
          "private dialog bridge loss restores a native menu once even though the initial native menu was already sent");
    r.present = true; r.prime = false; refresh_missing_mask(); paused = false;
    check(!protect_scoring() && !barrier && !paused,
          "private fallback keeps the synchronized controller's ordinary deliberate native Resume available");
}

void manual_alias_keeps_registered_records() {
    using namespace protocol;
    Fixture f;
    backend.instance = 100; backend.serial = "original-A"; backend.controllerRefs = 1;
    auto& target = f.add(0, Route::sdl_gamecontroller, 1);
    target.identity = identity_from(0, &backend); target.present = false; backend.attached = false;
    Backend donorDevice; donorDevice.instance = 200; donorDevice.guidTag = 9; donorDevice.serial = "replacement-B";
    donorDevice.controllerRefs = 1;
    sdlDevices = {&donorDevice}; backend.nativeError = ERROR_DEVICE_NOT_CONNECTED;
    auto& donor = f.add(1, Route::sdl_gamecontroller);
    donor.instance = 200; donor.identity = identity_from(0, &donorDevice); donor.created = true;
    at<void*>(donor.object,0) = &donorDevice; watchedIds[donor.id] = 200;
    const auto targetProfile = target.profile, donorProfile = donor.profile;
    f.expose_image(); enumerate(); f.ready();
    auto candidate = std::find_if(candidates.begin(), candidates.end(), [](const auto& c){return c.view.route == Route::sdl_gamecontroller;});
    check(candidate != candidates.end() && candidate->view.claimed_by == donor.id,
          "newly registered unassigned SDL device retains its automatic ownership claim");
    const auto index = static_cast<unsigned>(candidate - candidates.begin());
    const auto token = token_for(candidate->view.token);
    bridge_publish();
    check(mailbox.values[candidate_keys[index].compatible_mask] == 2,
          "a compatible different-model registered controller remains available for explicit Recovery confirmation");
    TestStruct join; join.values[0xb30d9965u] = static_cast<int>(donor.id); join.values[0xf6d04971u] = 2;
    check(pairfunc_hook(&join,nullptr) && pairCalls == 1,
          "unassigned replacement still supports ordinary joining before manual reclaim");
    pairCalls = 0;
    set_binding(target.object,10,0,0,0,0); set_binding(target.object,4,-1,0,0,0);
    mailbox.values[field::request_slot] = 1; mailbox.values[field::request_token] = static_cast<int>(token);
    f.request(Request::challenge,1); bridge_consume();
    donorDevice.mappedButtons[0] = 1; ++mailbox.values[field::script_seq]; bridge_consume();
    donorDevice.mappedButtons[0] = 0; ++mailbox.values[field::script_seq]; bridge_consume();
    check(proposalToken == token && proposalSlot == 1, "unassigned donor can complete the real press/release verification");
    f.request(Request::commit,2); bridge_consume();
    check(ackResult == static_cast<int>(Result::success) && target.present && donor.present && donor.slot == -1 &&
          target.profile == targetProfile && donor.profile == donorProfile && backend.controllerRefs == 0 && donorDevice.controllerRefs == 2,
          "manual alias keeps both published objects/profiles alive with two independent owning references");
    enumerate();
    for (const auto& c : candidates) if (c.instance == donorDevice.instance)
        check(c.view.claimed_by == target.id, "assigned physical owner takes priority over its live unassigned alias");
    check(!pairfunc_hook(&join,nullptr) && pairCalls == 0,
          "ordinary binding cannot assign the donor alias while the same endpoint already controls another player");

    installed = true; freshDiscoveryBlocked = true; donorDevice.attached = false; sdlDevices.clear();
    service(true);
    Backend returning = donorDevice; returning.instance = 201; returning.attached = true;
    returning.controllerRefs = returning.joystickRefs = 0; returning.opens = returning.closes = 0;
    sdlDevices = {&returning};
    service(true);
    check(target.present && !donor.present && target.slot == 1 && donor.slot == -1 &&
          target.profile == targetProfile && donor.profile == donorProfile && returning.controllerRefs == 1 && donorDevice.controllerRefs == 1,
          "after shared disconnect only the assigned reservation recovers; the missing unassigned record cannot block or steal it");
}

void unassigned_sdl_claims_are_preserved() {
    Fixture f;
    backend.instance = 300; backend.controllerRefs = 1;
    auto& a = f.add(0, Route::sdl_gamecontroller);
    a.identity = identity_from(0,&backend); a.present = false; backend.attached = false;
    Backend b = backend; b.instance = 301; b.attached = true; b.controllerRefs = 1; b.opens = b.closes = 0;
    sdlDevices = {&b}; backend.nativeError = ERROR_DEVICE_NOT_CONNECTED;
    auto& other = f.add(1, Route::sdl_gamecontroller);
    other.instance = 301; other.identity = identity_from(0,&b); at<void*>(other.object,0) = &b;
    f.expose_image(); installed = true; freshDiscoveryBlocked = true;
    service(true);
    check(!a.present && other.present && at<void*>(a.object,0) == &backend && b.controllerRefs == 1,
          "an unassigned missing identical pad cannot automatically steal another unassigned pad's present endpoint");
    Backend returning = backend; returning.instance = 302; returning.attached = true;
    returning.controllerRefs = returning.joystickRefs = 0; returning.opens = returning.closes = 0;
    sdlDevices = {&b,&returning};
    service(true);
    check(a.present && a.instance == 302 && other.present && other.instance == 301 &&
          b.controllerRefs == 1 && returning.controllerRefs == 1,
          "the same unassigned reservation can still recover its own newly available endpoint without disturbing the other pad");
}

void profile_inventory_boundaries() {
    Fixture f;
    const auto small = (scratch / "case-preserved-profiles.ini").string(); inputPath = small.c_str();
    const std::string model = "0300000030140000a902000000007200";
    std::string uppercase = model; for (auto& ch : uppercase) if (ch >= 'a' && ch <= 'f') ch = static_cast<char>(ch - ('a' - 'A'));
    const auto key = uppercase + "_1";
    check(WritePrivateProfileStringA("Preferences", "Device1", key.c_str(), inputPath) &&
          WritePrivateProfileStringA(key.c_str(), "A", "9", inputPath), "create own uppercase profile fixture");
    auto association = saved_association(model, {});
    auto keys = saved_keys();
    check(association.first == key && association.second == 1 && keys &&
          select_profile(model, association.first, *keys, {}).status == ProfileStatus::selected_saved,
          "fresh association preserves case-insensitive saved GUID/profile identity and exact player slot");
    check(saved_association(model, {model + "_1"}).first.empty(), "case differences cannot steal an owned saved profile");

    const auto large = (scratch / "oversized-profile-inventory.ini").string();
    { std::ofstream file(large, std::ios::binary); for (unsigned i = 0; i < 2500; ++i) file << '[' << model << '_' << i << "]\nA=9\n"; check(file.good(), "write own oversized profile inventory"); }
    inputPath = large.c_str();
    check(!saved_keys(), "truncated native INI section inventory refuses new profile allocation instead of reusing a hidden key");
    auto& existing = f.add(0, Route::xinput, 1); existing.present = false;
    f.expose_image(); installed = true; backend.nativeOnlySource = 0;
    service(true);
    check(existing.present && records.size() == 1 && *static_cast<int*>(address(0x26a7e8)) == 1,
          "oversized profile inventory defers fresh discovery while an existing controller still reconnects normally");
}

void script_dependency_compatibility() {
    const auto be=[](std::vector<unsigned char>& b,std::size_t at,std::uint32_t n){for(unsigned i=0;i<4;++i)b[at+i]=static_cast<unsigned char>(n>>(24-i*8));};
    constexpr std::uint32_t entry=0x12345678,script=0x87654321;
    std::vector<unsigned char> qb(84);be(qb,4,84);be(qb,28,0x00200700);be(qb,32,script);be(qb,36,entry);be(qb,40,48);
    be(qb,48,0xbabeface);be(qb,52,4);be(qb,56,4);qb[60]=1;qb[61]=2;qb[62]=3;qb[63]=4;
    be(qb,64,0x00200100);be(qb,68,0x11223344);be(qb,72,entry);be(qb,76,42);
    const auto digest=payload_sha256(std::span<const unsigned char>(qb).subspan(48,16));
    const std::array<compat::ScriptDependency,1> dependencies{{{entry,script,digest.c_str(),16}}};
    check(payload_sha256(std::span<const unsigned char>(reinterpret_cast<const unsigned char*>("abc"),3))==
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "compatibility digest matches established SHA256 functional vector");
    check(required_script_payload(qb,dependencies[0]),"exact required function payload is compatible");
    auto changed=qb;be(changed,76,999);
    check(required_script_payload(changed,dependencies[0]),"unrelated global change in the same QB remains compatible");
    changed=qb;changed[60]^=1;
    check(!required_script_payload(changed,dependencies[0]),"actual required function token change is rejected");
    changed=qb;be(changed,40,49);
    check(!required_script_payload(changed,dependencies[0]),"malformed required function pointer is rejected");
    changed=qb;be(changed,56,0xffffffffu);
    check(!required_script_payload(changed,dependencies[0]),"out-of-bounds compressed payload length is rejected");
    changed=qb;changed.resize(120);std::copy(qb.begin()+28,qb.begin()+64,changed.begin()+84);be(changed,96,104);be(changed,4,120);
    check(!required_script_payload(changed,dependencies[0]),"duplicate required script records cannot ambiguously satisfy a pin");
    auto folder=scratch/L"script-containers";std::filesystem::create_directories(folder/L"DATA"/L"PAK");
    const auto write=[&](const wchar_t* name,const std::vector<unsigned char>& bytes){std::ofstream f(folder/L"DATA"/L"PAK"/name,std::ios::binary);f.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));check(f.good(),"write own compatibility container fixture");};
    std::vector<unsigned char> pak(96),pab=qb;pab.resize(qb.size()+16,0x5a);
    be(pak,0,checksum(".qb"));be(pak,4,96);be(pak,8,static_cast<std::uint32_t>(qb.size()));be(pak,16,entry);
    be(pak,32,checksum(".qb"));be(pak,36,static_cast<std::uint32_t>(96+qb.size()-32));be(pak,40,16);be(pak,48,0x11111111);be(pak,64,checksum(".last"));
    write(L"tb.pak.xen",pak);write(L"tb.pab.xen",pab);
    check(check_script_dependencies(folder.wstring(),dependencies),"production reader handles relative-offset split PAK/PAB");
    pab.back()^=0xff;be(pab,76,999);write(L"tb.pab.xen",pab);
    check(check_script_dependencies(folder.wstring(),dependencies),"unrelated archive entry and same-QB global edits remain compatible");
    pab[60]^=1;write(L"tb.pab.xen",pab);
    check(!check_script_dependencies(folder.wstring(),dependencies),"runtime container validation rejects a changed required function");
    pab=qb;pab.resize(qb.size()+16,0x5a);be(pak,4,0);be(pak,36,static_cast<std::uint32_t>(qb.size()));write(L"tb.pak.xen",pak);write(L"tb.pab.xen",pab);
    check(check_script_dependencies(folder.wstring(),dependencies),"production reader handles absolute PAB offsets");
    be(pak,4,96);be(pak,36,static_cast<std::uint32_t>(96+qb.size()-32));auto combined=pak;combined.insert(combined.end(),pab.begin(),pab.end());write(L"tb.pak.xen",combined);
    check(check_script_dependencies(folder.wstring(),dependencies),"production reader handles combined uncompressed PAK data");
    be(pak,8,0xffffffffu);write(L"tb.pak.xen",pak);
    check(!check_script_dependencies(folder.wstring(),dependencies),"entry extending beyond the companion file fails safely");
    std::copy_n(reinterpret_cast<const unsigned char*>("CHNK"),4,pak.begin());write(L"tb.pak.xen",pak);
    check(!check_script_dependencies(folder.wstring(),dependencies),"unsupported compressed container receives explicit rejection");
}
} // namespace

void setup_scratch() {
    wchar_t executable[32768]{};
    check(GetModuleFileNameW(nullptr, executable, 32768) != 0, "find test executable");
    const auto base = std::filesystem::path(executable).parent_path();
    scratch = base / (L"runtime-offline-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
    check(std::filesystem::create_directory(scratch), "create unique test-owned scratch beside executable");
    logPath = (scratch / "runtime.log").wstring();
}
bool check_dependencies(const std::wstring& path) {setup_scratch();const auto good=check_script_dependencies(path);std::cout<<"script dependencies "<<(good?"compatible":"incompatible")<<"; diagnostic log: "<<std::filesystem::path(logPath).string()<<'\n';return good;}
void run() {
    setup_scratch();
    snapshots(); pause_flag_reads(); paused_song_translation();
    reconnect_inputs(); uninterrupted_initial_tilt(); native_service_claims();
    candidate_binding_semantics(); numeric_component_writes(); bridge_startup_lifecycle();
    wrong_thread_forwarding(); native_recovery_hotkey(); bridge_generations_and_requests();
    commit_and_resume_guards(); pause_and_failover(); profiles_and_explicit_save();
    hot_path_measurement();
    candidate_publication_changes(); immediate_loss_and_native_resume(); manual_pause_loss_lifecycle(); authoritative_scoring_context();
    authoritative_missing_reader_context(); coherent_score_epoch(); pending_removal_precedes_score(); bounded_service_work();
    four_player_mixed_snapshots(); four_player_single_losses(); participant_mapping_faults(); sdl_reclaim_ownership();
    private_ui_lifecycle_guards(); initialization_and_allocation_faults(); profile_inventory_boundaries();
    accepted_resume_bridge_loss();
    private_ui_bridge_fallback_after_native_menu(); manual_alias_keeps_registered_records(); unassigned_sdl_claims_are_preserved();
    script_dependency_compatibility();
    check(bridgeReplacementCalls == 0 && temporaryReplacementCalls > 0,
          "all production bridge scenarios avoid native SetIntItem while temporary native-menu parameter structures still use it");
}
} // namespace gcr::runtime_test

int main(int argc,char** argv) {
    try {
        if(argc==3&&std::string_view(argv[1])=="--check-script-dependencies")return gcr::runtime_test::check_dependencies(std::filesystem::path(argv[2]).wstring())?0:1;
        gcr::runtime_test::run();
        std::cout << "runtime tests passed (own memory and fake APIs; no game or real controllers)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "runtime test failed: " << error.what() << '\n';
        return 1;
    }
}
