// SPDX-License-Identifier: GPL-3.0-or-later
#include "gcr/platform.hpp"
#include <algorithm>
#include <array>
#include <cstring>

// Ultimate ASI Loader calls this after LoadLibrary has returned. Keep all
// initialization, file inspection and lifetime pinning out of DllMain.
extern "C" void __cdecl InitializeASI();
#if defined(_M_IX86)
#pragma comment(linker, "/EXPORT:InitializeASI=_InitializeASI")
#else
#error Back on Stage requires a Win32/x86 build
#endif

namespace {
HMODULE selfModule{};
INIT_ONCE initializeOnce=INIT_ONCE_STATIC_INIT;
HANDLE processGate{}; // Retained until process exit, as are our pinned callbacks.

enum class LegacyProxy { other, recovery, unreadable };
LegacyProxy inspect_legacy_proxy(const std::wstring& path) {
 const auto attributes=GetFileAttributesW(path.c_str());
 if(attributes==INVALID_FILE_ATTRIBUTES){
  const auto error=GetLastError();
  return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND?LegacyProxy::other:LegacyProxy::unreadable;
 }
 if(attributes&FILE_ATTRIBUTE_DIRECTORY)return LegacyProxy::unreadable;
 const auto digest=gcr::sha256_file(path);
 if(digest=="680ba2606378840eebe219d625d4fd1a2aa114fe9834c697a08dfc47cd59d31e" ||
    digest=="22aec783e702254759bbcc335174e19ab6bc8a1c841163788990cc7f144ac160")return LegacyProxy::recovery;
 auto file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                       nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
 if(file==INVALID_HANDLE_VALUE)return LegacyProxy::unreadable;
 constexpr wchar_t config[]=L"GHWTDEControllerRecovery.ini";
 constexpr char oldReady[]="controller recovery ready:";
 constexpr char brandedReady[]="Back on Stage ready:";
 constexpr std::size_t configBytes=sizeof(config)-sizeof(wchar_t);
 constexpr std::size_t overlap=configBytes-1;
 std::array<unsigned char,65536+overlap> bytes{};
 std::size_t tail=0;bool hasConfig=false,hasReady=false;
 LegacyProxy result=LegacyProxy::other;
 for(;;){
  DWORD count=0;
  if(!ReadFile(file,bytes.data()+tail,65536,&count,nullptr)){result=LegacyProxy::unreadable;break;}
  if(!count)break;
  const auto end=bytes.begin()+tail+count;
  auto contains=[&](const void* data,std::size_t size){auto p=static_cast<const unsigned char*>(data);return std::search(bytes.begin(),end,p,p+size)!=end;};
  hasConfig=hasConfig||contains(config,configBytes);
  hasReady=hasReady||contains(oldReady,sizeof(oldReady)-1)||contains(brandedReady,sizeof(brandedReady)-1);
  if(hasConfig&&hasReady){result=LegacyProxy::recovery;break;}
  tail=std::min<std::size_t>(overlap,tail+count);
  std::memmove(bytes.data(),&*(end-tail),tail);
 }
 CloseHandle(file);return result;
}

DWORD WINAPI start_when_ready(void* module) {
 // ASIs can load before the game's other modules. Waiting on this worker
 // leaves the loader thread free to finish loading them; we never load them.
 for(unsigned attempt=0;attempt<200;++attempt){
  if(gcr::runtime_modules_ready()){gcr::start_runtime(static_cast<HMODULE>(module));return 0;}
  Sleep(50);
 }
 gcr::log("ASI startup timed out waiting for loaded GHWTDE.dll and SDL2.dll; runtime inactive");return 0;
}

BOOL CALLBACK initialize(PINIT_ONCE,void*,void**) {
 try {
  HMODULE lifetime{};
  if(!selfModule||!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                                    reinterpret_cast<LPCWSTR>(&InitializeASI),&lifetime)){
   gcr::log("ASI initialization refused: could not pin module for process lifetime");return TRUE;
  }
  const auto executable=gcr::module_path(nullptr);
  const auto name=executable.substr(executable.find_last_of(L"\\/")+1);
  if(_wcsicmp(name.c_str(),L"GHWT_Definitive.exe"))return TRUE;
  const auto legacyPath=gcr::directory(executable)+L"\\dinput8.dll";
  const auto legacy=inspect_legacy_proxy(legacyPath);
  if(legacy==LegacyProxy::recovery){
   gcr::log("ASI initialization refused: legacy Controller Recovery/Back on Stage proxy remains at %ls; close the game and remove only that old add-on DLL before using the ASI; settings were preserved",legacyPath.c_str());return TRUE;
  }
  if(legacy==LegacyProxy::unreadable){
   gcr::log("ASI initialization refused: cannot inspect %ls for a legacy duplicate; no files changed",legacyPath.c_str());return TRUE;
  }
  wchar_t gateName[128]{};
  swprintf_s(gateName,L"Local\\GHWTDEControllerRecovery.Runtime.%lu",GetCurrentProcessId());
  SetLastError(ERROR_SUCCESS);auto gate=CreateMutexW(nullptr,FALSE,gateName);const auto error=GetLastError();
  if(!gate){gcr::log("ASI initialization refused: process-lifetime gate unavailable error=%lu",error);return TRUE;}
  if(error==ERROR_ALREADY_EXISTS){CloseHandle(gate);gcr::log("ASI initialization refused: another Back on Stage copy already initialized in this process");return TRUE;}
  processGate=gate;
  auto worker=CreateThread(nullptr,0,start_when_ready,selfModule,0,nullptr);
  if(worker)CloseHandle(worker);else gcr::log("ASI startup worker unavailable error=%lu; runtime inactive",GetLastError());
 }catch(...){gcr::log("ASI initialization failed; no additional runtime initialization attempted");}
 return TRUE;
}
}

extern "C" void __cdecl InitializeASI() {InitOnceExecuteOnce(&initializeOnce,initialize,nullptr,nullptr);}
BOOL WINAPI DllMain(HINSTANCE self,DWORD why,LPVOID) {
 if(why==DLL_PROCESS_ATTACH)selfModule=self;
 return TRUE;
}
