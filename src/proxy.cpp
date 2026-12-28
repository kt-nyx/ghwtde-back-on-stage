// SPDX-License-Identifier: GPL-3.0-or-later
#include "gcr/platform.hpp"
#include <dinput.h>
#include <array>
namespace {
INIT_ONCE once = INIT_ONCE_STATIC_INIT;
HMODULE realModule=nullptr;
std::array<FARPROC,6> forwards{};
BOOL CALLBACK init(PINIT_ONCE, void*, void**) {
 wchar_t path[MAX_PATH+32]{};
 auto n=GetSystemDirectoryW(path, MAX_PATH);
 if(!n || n>=MAX_PATH) return FALSE;
 wcscat_s(path,L"\\dinput8.dll");
 realModule=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!realModule) return FALSE;
 const char* names[]={"DirectInput8Create","DllCanUnloadNow","DllGetClassObject","DllRegisterServer","DllUnregisterServer","GetdfDIJoystick"};
 for(std::size_t i=0;i<forwards.size();++i) {
  forwards[i]=GetProcAddress(realModule,names[i]);
  if(!forwards[i]) return FALSE;
 }
 return TRUE;
}
template<class T> T get(std::size_t i) { if(!InitOnceExecuteOnce(&once,init,nullptr,nullptr))return nullptr; return reinterpret_cast<T>(forwards[i]); }
DWORD WINAPI boot(void* p) { gcr::start_runtime(static_cast<HMODULE>(p)); return 0; }
}
extern "C" HRESULT WINAPI Gcr_DirectInput8Create(HINSTANCE h,DWORD v,REFIID id,LPVOID* out,LPUNKNOWN outer) {
 auto fn=get<decltype(&DirectInput8Create)>(0); return fn?fn(h,v,id,out,outer):E_FAIL;
}
// Our callbacks, trampolines and deferred worker live until process exit even
// when the real DirectInput server has no COM objects left.
extern "C" HRESULT WINAPI Gcr_DllCanUnloadNow() { return S_FALSE; }
extern "C" HRESULT WINAPI Gcr_DllGetClassObject(REFCLSID c,REFIID i,LPVOID* out) {auto fn=get<HRESULT(WINAPI*)(REFCLSID,REFIID,LPVOID*)>(2);return fn?fn(c,i,out):E_FAIL;}
extern "C" HRESULT WINAPI Gcr_DllRegisterServer() {auto fn=get<HRESULT(WINAPI*)()>(3);return fn?fn():E_FAIL;}
extern "C" HRESULT WINAPI Gcr_DllUnregisterServer() {auto fn=get<HRESULT(WINAPI*)()>(4);return fn?fn():E_FAIL;}
extern "C" LPCDIDATAFORMAT WINAPI Gcr_GetdfDIJoystick() {auto fn=get<LPCDIDATAFORMAT(WINAPI*)()>(5);return fn?fn():nullptr;}
BOOL WINAPI DllMain(HINSTANCE self,DWORD why,LPVOID) {
 if(why==DLL_PROCESS_ATTACH) {
  // Own a process-lifetime reference BEFORE queuing code from this image.
  // Otherwise an explicit LoadLibrary/FreeLibrary caller can unload it before
  // the new thread starts. Pinning also protects installed hook callbacks.
  HMODULE lifetime{};
  if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                      reinterpret_cast<LPCWSTR>(self),&lifetime)){
   HANDLE thread=CreateThread(nullptr,0,boot,self,0,nullptr);if(thread)CloseHandle(thread);
  }
 }
 // Recovery owns game-thread callbacks until process exit; there is no hot-unload.
 return TRUE;
}
