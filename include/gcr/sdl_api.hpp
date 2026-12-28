// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
#include <cstdint>
namespace gcr {
struct SdlGuid {unsigned char bytes[16];};
struct SdlEvent {std::uint32_t type,timestamp;std::int32_t which;unsigned char rest[44];};
static_assert(sizeof(SdlEvent)==56);
struct SdlApi {
 int(__cdecl* count)(){};
 int(__cdecl* deviceId)(int){};
 int(__cdecl* instanceId)(void*){};
 SdlGuid(__cdecl* deviceGuid)(int){};
 void(__cdecl* guidString)(SdlGuid,char*,int){};
 const char*(__cdecl* name)(int){};
 const char*(__cdecl* path)(int){};
 const char*(__cdecl* serial)(void*){};
 int(__cdecl* isController)(int){};
 void*(__cdecl* openController)(int){};
 void(__cdecl* closeController)(void*){};
 void*(__cdecl* openJoystick)(int){};
 void(__cdecl* closeJoystick)(void*){};
 void*(__cdecl* controllerJoystick)(void*){};
 int(__cdecl* attached)(void*){};
 int(__cdecl* numAxes)(void*){};
 int(__cdecl* numButtons)(void*){};
 int(__cdecl* numHats)(void*){};
 void(__cdecl* joystickUpdate)(){};
 void(__cdecl* controllerUpdate)(){};
 short(__cdecl* axis)(void*,int){};
 unsigned char(__cdecl* button)(void*,int){};
 unsigned char(__cdecl* hat)(void*,int){};
 short(__cdecl* controllerAxis)(void*,int){};
 unsigned char(__cdecl* controllerButton)(void*,int){};
 void(__cdecl* addWatch)(int(__cdecl*)(void*,SdlEvent*),void*){};
 void(__cdecl* lock)(){};
 void(__cdecl* unlock)(){};
 bool bind(HMODULE m) {
#define SDL_BIND(field,symbol) field=reinterpret_cast<decltype(field)>(GetProcAddress(m,"SDL_" symbol));if(!field)return false
  SDL_BIND(count,"NumJoysticks");SDL_BIND(deviceId,"JoystickGetDeviceInstanceID");SDL_BIND(instanceId,"JoystickInstanceID");
  SDL_BIND(deviceGuid,"JoystickGetDeviceGUID");SDL_BIND(guidString,"JoystickGetGUIDString");SDL_BIND(name,"JoystickNameForIndex");
  SDL_BIND(path,"JoystickPathForIndex");SDL_BIND(serial,"JoystickGetSerial");SDL_BIND(isController,"IsGameController");
  SDL_BIND(openController,"GameControllerOpen");SDL_BIND(closeController,"GameControllerClose");
  SDL_BIND(openJoystick,"JoystickOpen");SDL_BIND(closeJoystick,"JoystickClose");SDL_BIND(controllerJoystick,"GameControllerGetJoystick");
  SDL_BIND(attached,"JoystickGetAttached");SDL_BIND(numAxes,"JoystickNumAxes");SDL_BIND(numButtons,"JoystickNumButtons");SDL_BIND(numHats,"JoystickNumHats");
  SDL_BIND(joystickUpdate,"JoystickUpdate");SDL_BIND(controllerUpdate,"GameControllerUpdate");
  SDL_BIND(axis,"JoystickGetAxis");SDL_BIND(button,"JoystickGetButton");SDL_BIND(hat,"JoystickGetHat");
  SDL_BIND(controllerAxis,"GameControllerGetAxis");SDL_BIND(controllerButton,"GameControllerGetButton");
  SDL_BIND(addWatch,"AddEventWatch");SDL_BIND(lock,"LockJoysticks");SDL_BIND(unlock,"UnlockJoysticks");
#undef SDL_BIND
  return true;
 }
};
}
