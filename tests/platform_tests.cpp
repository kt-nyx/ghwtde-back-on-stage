// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone production-helper checks. Only owned memory/files are changed.
// No game image, real controller, UI, registration, or game library is used.
#include "gcr/platform.hpp"
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
struct Pages {
 unsigned char* memory{};std::size_t page{};
 Pages(){SYSTEM_INFO info{};GetSystemInfo(&info);page=info.dwPageSize;memory=static_cast<unsigned char*>(VirtualAlloc(nullptr,page*2,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));check(memory!=nullptr,"allocate owned pages");}
 ~Pages(){if(memory)VirtualFree(memory,0,MEM_RELEASE);}
 void protect(void* at,DWORD access){DWORD before{};check(VirtualProtect(at,page,access,&before)!=0,"protect owned page");}
};
void readability_and_atomic_import(){
 Pages p;
 check(gcr::memory_readable(p.memory,p.page*2),"committed readable range covers both pages");
 check(!gcr::memory_readable(nullptr,1),"null range rejected");
 const auto last=std::numeric_limits<std::uintptr_t>::max()-3;
 check(!gcr::memory_readable(reinterpret_cast<void*>(last),16),"overflowed range rejected");
 p.protect(p.memory+p.page,PAGE_NOACCESS);
 check(!gcr::memory_readable(p.memory+p.page-8,16),"range crossing into noaccess page rejected");
 p.protect(p.memory,PAGE_READONLY);
 check(gcr::memory_readable(p.memory,16),"readonly memory remains readable");
 p.protect(p.memory,PAGE_READWRITE|PAGE_GUARD);
 check(!gcr::memory_readable(p.memory,16),"guard page rejected without reading it");
 MEMORY_BASIC_INFORMATION queried{};check(VirtualQuery(p.memory,&queried,sizeof(queried))!=0&&(queried.Protect&PAGE_GUARD),"readability probe did not consume guard");
 p.protect(p.memory,PAGE_READWRITE);
 int first=1,second=2;
 auto slot=reinterpret_cast<void**>(p.memory+64);*slot=&first;
 p.protect(p.memory,PAGE_READONLY);
 void* old{};
 check(gcr::swap_import_slot(slot,&second,&old)&&old==&first&&*slot==&second,"production atomic swap returns displaced pointer");
 check(VirtualQuery(slot,&queried,sizeof(queried))!=0&&(queried.Protect&0xffu)==PAGE_READONLY,"successful IAT swap restores protection");
 check(gcr::swap_import_slot(slot,&first,&old)&&old==&second&&*slot==&first,"production swap restores original pointer");
 check(VirtualFree(p.memory+p.page,p.page,MEM_DECOMMIT)!=0,"decommit owned second page");
 old=&second;
 check(!gcr::swap_import_slot(reinterpret_cast<void**>(p.memory+p.page),&first,&old)&&old==&second,"uncommitted swap fails before changing output or memory");
}
void import_lookup(){
 std::array<unsigned char,8192> image{};
 auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(image.data());dos->e_magic=IMAGE_DOS_SIGNATURE;dos->e_lfanew=0x100;
 auto nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(image.data()+0x100);nt->Signature=IMAGE_NT_SIGNATURE;nt->OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR32_MAGIC;
 nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress=0x300;
 auto desc=reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(image.data()+0x300);desc->Name=0x400;desc->OriginalFirstThunk=0x500;desc->FirstThunk=0x600;
 std::strcpy(reinterpret_cast<char*>(image.data()+0x400),"SDL2.dll");
 auto names=reinterpret_cast<IMAGE_THUNK_DATA32*>(image.data()+0x500);names[0].u1.Ordinal=IMAGE_ORDINAL_FLAG32|5;names[1].u1.AddressOfData=0x700;
 auto slots=reinterpret_cast<IMAGE_THUNK_DATA32*>(image.data()+0x600);slots[0].u1.Function=0x11111111;slots[1].u1.Function=0x22222222;
 auto name=reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(image.data()+0x700);std::strcpy(name->Name,"SDL_TestOwned");
 const auto module=reinterpret_cast<HMODULE>(image.data());
 check(gcr::find_import_slot(module,"SDL_TestOwned")==reinterpret_cast<void**>(&slots[1].u1.Function),"name lookup skips ordinal entry and returns exact slot");
 check(!gcr::find_import_slot(module,"SDL_AbsentOwned"),"unknown import rejected");
 desc->OriginalFirstThunk=0;
 check(!gcr::find_import_slot(module,"SDL_TestOwned"),"missing original name table is not guessed from live pointers");
 nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress=0;
 check(!gcr::find_import_slot(module,"SDL_TestOwned"),"absent import directory rejected");
}
void hashes_and_paths(){
 const auto executable=gcr::module_path(nullptr);check(!executable.empty(),"find standalone executable path");
 const auto parent=std::filesystem::path(executable).parent_path();
 check(gcr::directory(executable)==parent.wstring(),"module directory preserves absolute parent");
 const auto scratch=parent/(L"platform-offline-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
 check(std::filesystem::create_directory(scratch),"create own small hash fixture directory");
 const auto write=[&](const wchar_t* name,const char* bytes,std::size_t count){const auto path=scratch/name;std::ofstream f(path,std::ios::binary);f.write(bytes,static_cast<std::streamsize>(count));f.close();check(static_cast<bool>(f),"write own hash fixture");return path.wstring();};
 check(gcr::sha256_file(write(L"empty.bin","",0))=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855","empty-file SHA256");
 check(gcr::sha256_file(write(L"abc.bin","abc",3))=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","known ABC SHA256");
 std::array<char,65792> chunks{};for(std::size_t i=0;i<chunks.size();++i)chunks[i]=static_cast<char>(i&255u);
 check(gcr::sha256_file(write(L"chunks.bin",chunks.data(),chunks.size()))=="120c518a83325c66464701a6ee080302f332bc768ea3f60473b209f1bfb091df","hash crosses the production 64KiB read boundary");
 check(gcr::sha256_file((scratch/L"does-not-exist.bin").wstring()).empty(),"missing file fails closed");
 check(gcr::checksum("native_cookie")==0x216dd724u,"native checksum matches script protocol constant");
 check(gcr::checksum("GAME/CONTROLLER")==gcr::checksum("game\\controller"),"checksum normalizes ASCII case and path separators");
 std::cout<<"own platform fixtures: "<<scratch<<'\n';
}
}
int main(){try{readability_and_atomic_import();import_lookup();hashes_and_paths();std::cout<<"production platform helpers passed (owned pages/files only)\n";return 0;}catch(const std::exception& e){std::cerr<<"platform test failed: "<<e.what()<<'\n';return 1;}}
