// SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>
#include <dinput.h>
#include <cstdio>
#include <array>
int wmain(int argc,wchar_t** argv){
 if(argc!=2)return 1;HMODULE m=LoadLibraryW(argv[1]);if(!m){std::printf("Load failed %lu\n",GetLastError());return 2;}
 const char* names[]={"DirectInput8Create","DllCanUnloadNow","DllGetClassObject","DllRegisterServer","DllUnregisterServer","GetdfDIJoystick"};
 for(int i=0;i<6;++i)if(!GetProcAddress(m,names[i])||GetProcAddress(m,names[i])!=GetProcAddress(m,MAKEINTRESOURCEA(i+1)))return 3;
 auto format=reinterpret_cast<LPCDIDATAFORMAT(WINAPI*)()>(GetProcAddress(m,"GetdfDIJoystick"));auto p=format();if(!p||p->dwSize!=sizeof(DIDATAFORMAT))return 4;
 // Export inspection only for COM registration functions: never invoke them.
 auto can=reinterpret_cast<HRESULT(WINAPI*)()>(GetProcAddress(m,"DllCanUnloadNow"));if(can()!=S_FALSE)return 5;
 // The helper is not named GHWT_Definitive.exe; bootstrap must remain inert.
 // No sleeps or worker timing assumptions: release the caller's reference
 // immediately and verify the image stays pinned for queued code/callbacks.
 if(!FreeLibrary(m))return 6;
 HMODULE pinned{};
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(format),&pinned)||pinned!=m)return 7;
 for(unsigned i=0;i<16;++i){HMODULE again=LoadLibraryW(argv[1]);if(again!=pinned||!FreeLibrary(again))return 8;}
 auto retained=reinterpret_cast<LPCDIDATAFORMAT(WINAPI*)()>(GetProcAddress(pinned,"GetdfDIJoystick"));
 if(!retained||!retained()||can()!=S_FALSE)return 9;
 std::puts("proxy exports, real forwarding, process-lifetime pin and absent-game behavior passed");return 0;
}
