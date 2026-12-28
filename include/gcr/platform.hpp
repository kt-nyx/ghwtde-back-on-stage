// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
namespace gcr {
struct Options { bool enabled=true, autoPause=true; int diagnostics=1; };
extern Options options;
void log(const char* fmt, ...) noexcept;
std::wstring module_path(HMODULE module);
std::wstring directory(const std::wstring& path);
std::string sha256_file(const std::wstring& path);
std::uint32_t checksum(std::string_view text) noexcept;
void start_runtime(HMODULE self) noexcept;
bool runtime_modules_ready() noexcept;
bool memory_readable(const void* p, std::size_t size) noexcept;
struct HookSpec { void* target; void* replacement; void** original; };
bool install_hooks(const std::vector<HookSpec>& specs) noexcept;
bool patch_import(HMODULE module, const char* name, void* replacement, void** old) noexcept;
void** find_import_slot(HMODULE module,const char* name) noexcept;
bool swap_import_slot(void** slot,void* replacement,void** old) noexcept;
}
