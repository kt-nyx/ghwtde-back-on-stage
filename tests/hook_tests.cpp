// SPDX-License-Identifier: GPL-3.0-or-later
// This helper executes only compiler-generated code owned by this test process.
// It never loads a GHWTDE module, copies game bytes, launches a game or sends input.
#include "gcr/platform.hpp"
#include <MinHook.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>

#if !defined(_M_IX86)
#error These calling-convention tests must run as a 32-bit process.
#endif

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
void status(MH_STATUS result, const char* message) { check(result == MH_OK, message); }

using Cdecl = int(__cdecl*)(int, int);
using Stdcall = int(__stdcall*)(int, int);
struct MemberFixture {
    int bias;
    __declspec(noinline) int apply(int a, int b);
};
using Thiscall = int(__thiscall*)(MemberFixture*, int, int);
using Method = int(MemberFixture::*)(int, int);
static_assert(sizeof(Method) == sizeof(void*));
Cdecl originalCdecl{};
Stdcall originalStdcall{};
Thiscall originalThiscall{};
thread_local unsigned contextDepth = 0;
unsigned maximumDepth = 0, cdeclCalls = 0, stdcallCalls = 0, thiscallCalls = 0;
std::array<int, 2> cdeclArgs{}, stdcallArgs{}, thiscallArgs{};
MemberFixture* seenThis{};
MemberFixture member{17};

struct Context {
    unsigned previous;
    Context() : previous(contextDepth) {
        ++contextDepth;
        if (contextDepth > maximumDepth) maximumDepth = contextDepth;
    }
    ~Context() { contextDepth = previous; }
};
__declspec(noinline) int __cdecl cdecl_target(int a, int b) { return a * 11 - b * 3; }
__declspec(noinline) int __stdcall stdcall_target(int a, int b) { return a * 5 + b * 2; }
__declspec(noinline) int MemberFixture::apply(int a, int b) { return bias + a * 7 - b; }
Cdecl volatile cdeclEntry = &cdecl_target;
Stdcall volatile stdcallEntry = &stdcall_target;
Method volatile methodEntry = &MemberFixture::apply;

__declspec(noinline) int __stdcall stdcall_hook(int a, int b) {
    Context scope;
    ++stdcallCalls;
    stdcallArgs = {a, b};
    return originalStdcall(a, b) + 200;
}
__declspec(noinline) int __fastcall thiscall_hook(MemberFixture* object, void*, int a, int b) {
    Context scope;
    ++thiscallCalls;
    thiscallArgs = {a, b};
    seenThis = object;
    return originalThiscall(object, a, b) + 300;
}
__declspec(noinline) int __cdecl cdecl_hook(int a, int b) {
    Context scope;
    ++cdeclCalls;
    cdeclArgs = {a, b};
    // Exercise nested hooks while the outer trampoline context remains live.
    const int nestedStdcall = stdcallEntry(a + 10, b + 20);
    check(contextDepth == 1, "nested stdcall restored outer thread context");
    const Method entry = methodEntry;
    const int nestedThiscall = (member.*entry)(a - 2, b + 2);
    check(contextDepth == 1, "nested thiscall restored outer thread context");
    return originalCdecl(a, b) + nestedStdcall + nestedThiscall + 100;
}
void* member_address() {
    Method method = &MemberFixture::apply;
    void* address{};
    std::memcpy(&address, &method, sizeof(address));
    return address;
}
void* pointer(Cdecl entry) { return reinterpret_cast<void*>(entry); }
void* pointer(Stdcall entry) { return reinterpret_cast<void*>(entry); }

void rollback_and_unknown_import() {
    void* provisional{};
    void* invalid{};
    const std::vector<gcr::HookSpec> group = {
        {pointer(&cdecl_target), pointer(&cdecl_hook), &provisional},
        {nullptr, pointer(&cdecl_hook), &invalid}
    };
    check(!gcr::install_hooks(group), "production installer rejects invalid hook group");
    check(cdeclEntry(5, 7) == 34, "failed group leaves owned target unchanged");
    // A second create must succeed: rollback must remove even disabled hooks.
    status(MH_CreateHook(pointer(&cdecl_target), pointer(&cdecl_hook),
                         reinterpret_cast<void**>(&originalCdecl)),
           "failed group removed prior created hook");
    status(MH_RemoveHook(pointer(&cdecl_target)), "remove rollback verification hook");

    void* old = pointer(&cdecl_target);
    check(!gcr::patch_import(GetModuleHandleW(nullptr), "GCR_DefinitelyAbsent_Import_01234",
                            pointer(&cdecl_hook), &old), "unknown import refuses patch");
    check(old == pointer(&cdecl_target), "unknown import preserves forwarding storage");
    check(cdeclEntry(5, 7) == 34, "unknown import leaves existing code intact");
}

void conventions_and_nested_context() {
    const Method before = methodEntry;
    check(cdeclEntry(5, 7) == 34, "cdecl unhooked baseline");
    check(stdcallEntry(15, 27) == 129, "stdcall unhooked baseline");
    check((member.*before)(3, 9) == 29, "thiscall unhooked baseline");

    const std::vector<gcr::HookSpec> group = {
        {pointer(&cdecl_target), pointer(&cdecl_hook), reinterpret_cast<void**>(&originalCdecl)},
        {pointer(&stdcall_target), pointer(&stdcall_hook), reinterpret_cast<void**>(&originalStdcall)},
        {member_address(), reinterpret_cast<void*>(&thiscall_hook), reinterpret_cast<void**>(&originalThiscall)}
    };
    check(gcr::install_hooks(group), "production installer enables complete owned hook group");
    check(originalCdecl(5, 7) == 34, "cdecl trampoline retains original return and arguments");
    check(originalStdcall(15, 27) == 129, "stdcall trampoline retains original return and arguments");
    check(originalThiscall(&member, 3, 9) == 29, "thiscall trampoline retains object and arguments");

    unsigned stackBefore{}, stackAfter{};
    __asm mov stackBefore, esp
    for (unsigned i = 0; i < 512; ++i) {
        check(cdeclEntry(5, 7) == 792, "nested hook/trampoline results preserve arguments");
        check(contextDepth == 0, "outer call restores thread context");
    }
    __asm mov stackAfter, esp
    check(stackBefore == stackAfter, "x86 callee/caller stack cleanup stays balanced");
    check(cdeclCalls == 512 && stdcallCalls == 512 && thiscallCalls == 512,
          "volatile calls reach every enabled hook without compiler elision");
    check(maximumDepth == 2, "nested callbacks entered independent inner context");
    check(cdeclArgs == std::array<int, 2>{5, 7}, "cdecl arguments arrived intact");
    check(stdcallArgs == std::array<int, 2>{15, 27}, "stdcall arguments arrived intact");
    check(thiscallArgs == std::array<int, 2>{3, 9} && seenThis == &member,
          "fastcall shim receives thiscall ECX and stack arguments intact");

    status(MH_DisableHook(MH_ALL_HOOKS), "disable owned hooks");
    const Method after = methodEntry;
    check(cdeclEntry(5, 7) == 34 && stdcallEntry(15, 27) == 129 && (member.*after)(3, 9) == 29,
          "disabled targets retain original behavior");
    for (const auto& item : group) status(MH_RemoveHook(item.target), "remove owned hook");
}
} // namespace

int main() {
    bool initialized = false;
    try {
        status(MH_Initialize(), "initialize MinHook in isolated helper");
        initialized = true;
        rollback_and_unknown_import();
        conventions_and_nested_context();
        status(MH_Uninitialize(), "uninitialize MinHook after synchronous tests");
        initialized = false;
        std::cout << "owned-code hook ABI, nested contexts, transactional rollback and unknown import tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        if (initialized) MH_Uninitialize();
        std::cerr << "owned-code hook test failed: " << error.what() << '\n';
        return 1;
    }
}
