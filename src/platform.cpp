// SPDX-License-Identifier: GPL-3.0-or-later
#include "gcr/platform.hpp"
#include <bcrypt.h>
#include <MinHook.h>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <cstring>
namespace gcr {
Options options;
namespace {std::mutex logMutex; std::wstring logPath;}
std::wstring module_path(HMODULE m) {std::wstring p(32768,L'\0');auto n=GetModuleFileNameW(m,p.data(),static_cast<DWORD>(p.size()));p.resize(n);return p;}
std::wstring directory(const std::wstring& p){auto n=p.find_last_of(L"\\/");return n==p.npos?L"":p.substr(0,n);}
void log(const char* fmt,...) noexcept {
 try {
  std::lock_guard guard(logMutex);
  if(logPath.empty()) {
   wchar_t local[32768]{}; auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
   if(!n||n>=32768)return;
   std::wstring dir=std::wstring(local)+L"\\GHWTDEControllerRecovery";CreateDirectoryW(dir.c_str(),nullptr);
   logPath=dir+L"\\recovery.log";
  }
  WIN32_FILE_ATTRIBUTE_DATA attr{};
  if(GetFileAttributesExW(logPath.c_str(),GetFileExInfoStandard,&attr)&& (attr.nFileSizeHigh||attr.nFileSizeLow>2*1024*1024)) {
   MoveFileExW((logPath+L".1").c_str(),(logPath+L".2").c_str(),MOVEFILE_REPLACE_EXISTING);
   MoveFileExW(logPath.c_str(),(logPath+L".1").c_str(),MOVEFILE_REPLACE_EXISTING);
  }
  FILE* f=nullptr;if(_wfopen_s(&f,logPath.c_str(),L"ab")||!f)return;
  SYSTEMTIME t;GetLocalTime(&t);std::fprintf(f,"%04u-%02u-%02u %02u:%02u:%02u.%03u [%lu] ",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,GetCurrentThreadId());
  va_list args;va_start(args,fmt);std::vfprintf(f,fmt,args);va_end(args);std::fputc('\n',f);std::fclose(f);
 }catch(...){}
}
std::string sha256_file(const std::wstring& path) {
 BCRYPT_ALG_HANDLE alg{};BCRYPT_HASH_HANDLE hash{};FILE* file=nullptr;
 std::string result;
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return result;
 if(BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)<0){BCryptCloseAlgorithmProvider(alg,0);return result;}
 if(!_wfopen_s(&file,path.c_str(),L"rb")&&file) {
  std::array<unsigned char,65536> buf{};std::size_t n=0;bool good=true;
  while((n=std::fread(buf.data(),1,buf.size(),file))!=0)if(BCryptHashData(hash,buf.data(),static_cast<ULONG>(n),0)<0){good=false;break;}
  if(std::ferror(file))good=false;
  std::fclose(file);std::array<unsigned char,32> digest{};
  if(good&&BCryptFinishHash(hash,digest.data(),32,0)>=0) {constexpr char hex[]="0123456789abcdef";for(auto b:digest){result+=hex[b>>4];result+=hex[b&15];}}
 }
 BCryptDestroyHash(hash);BCryptCloseAlgorithmProvider(alg,0);return result;
}
std::uint32_t checksum(std::string_view s) noexcept {std::uint32_t c=0xffffffffu;for(unsigned char ch:s){if(ch=='/')ch='\\';if(ch>='A'&&ch<='Z')ch+=32;c^=ch;for(int j=0;j<8;++j)c=(c>>1)^((c&1)?0xedb88320u:0);}return c;}
bool memory_readable(const void* p,std::size_t size) noexcept {
 auto a=reinterpret_cast<std::uintptr_t>(p),end=a+size;if(!a||end<a)return false;
 while(a<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(a),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;auto next=reinterpret_cast<std::uintptr_t>(m.BaseAddress)+m.RegionSize;if(next<=a)return false;a=next;}return true;
}
bool install_hooks(const std::vector<HookSpec>& specs) noexcept {
 std::vector<void*> created;
 for(auto s:specs) {
  if(MH_CreateHook(s.target,s.replacement,s.original)!=MH_OK){for(auto p:created)MH_RemoveHook(p);return false;}
  created.push_back(s.target);
 }
 for(auto p:created) if(MH_QueueEnableHook(p)!=MH_OK){for(auto t:created){MH_DisableHook(t);MH_RemoveHook(t);}return false;}
 if(MH_ApplyQueued()!=MH_OK){for(auto t:created){MH_DisableHook(t);MH_RemoveHook(t);}return false;}
 return true;
}
void** find_import_slot(HMODULE module,const char* name) noexcept {
 auto b=reinterpret_cast<unsigned char*>(module);auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(b);auto nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(b+dos->e_lfanew);
 auto dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];if(!dir.VirtualAddress)return nullptr;
 for(auto d=reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(b+dir.VirtualAddress);d->Name;++d){
  if(!d->OriginalFirstThunk)continue;
  auto names=reinterpret_cast<IMAGE_THUNK_DATA32*>(b+d->OriginalFirstThunk), slots=reinterpret_cast<IMAGE_THUNK_DATA32*>(b+d->FirstThunk);
  for(;names->u1.AddressOfData;++names,++slots){if(IMAGE_SNAP_BY_ORDINAL32(names->u1.Ordinal))continue;auto n=reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(b+names->u1.AddressOfData);if(std::strcmp(reinterpret_cast<char*>(n->Name),name))continue;
   return reinterpret_cast<void**>(&slots->u1.Function);
  }
 }return nullptr;
}
bool swap_import_slot(void** slot,void* replacement,void** old) noexcept {
 DWORD protect;if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&protect))return false;
 *old=InterlockedExchangePointer(reinterpret_cast<PVOID volatile*>(slot),replacement);DWORD ignored;VirtualProtect(slot,sizeof(void*),protect,&ignored);return true;
}
bool patch_import(HMODULE module,const char* name,void* replacement,void** old) noexcept {
 auto slot=find_import_slot(module,name);return slot&&swap_import_slot(slot,replacement,old);
}
}
