// SPDX-License-Identifier: GPL-3.0-or-later
// Process-local virtual controllers against the exact installed SDL2 ABI.
// Physical input backends are disabled in this helper. No game or game DLL
// is started/loaded, and no Windows device/driver state is changed.
#include "gcr/platform.hpp"
#include "gcr/sdl_api.hpp"
#include "gcr/core.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> F symbol(HMODULE module,const char* name){auto value=reinterpret_cast<F>(GetProcAddress(module,name));check(value!=nullptr,name);return value;}
struct Session {
 HMODULE module{};gcr::SdlApi sdl;bool initialized=false,watching=false;
 int(__cdecl* init)(unsigned){};void(__cdecl* quit)(){};
 int(__cdecl* hint)(const char*,const char*,int){};
 int(__cdecl* attach)(int,int,int,int){};int(__cdecl* detach)(int){};
 int(__cdecl* setButton)(void*,int,unsigned char){};int(__cdecl* setAxis)(void*,int,short){};
 void(__cdecl* delWatch)(int(__cdecl*)(void*,gcr::SdlEvent*),void*){};
 std::vector<int> ids;std::vector<std::pair<void*,bool>> handles;
 std::mutex eventsMutex;std::vector<std::pair<unsigned,int>> events;
 static int __cdecl watch(void* data,gcr::SdlEvent* event){
  auto& self=*static_cast<Session*>(data);
  if(event->type>=0x600&&event->type<=0x655){std::lock_guard lock(self.eventsMutex);self.events.emplace_back(event->type,event->which);}
  return 1;
 }
 ~Session(){
  if(watching)delWatch(watch,this);
  if(initialized){for(int id:ids){const int i=index(id);if(i>=0)detach(i);}for(auto i=handles.rbegin();i!=handles.rend();++i){if(i->second)sdl.closeController(i->first);else sdl.closeJoystick(i->first);}quit();}
  if(module)FreeLibrary(module);
 }
 void open(const wchar_t* path){
  check(gcr::sha256_file(path)=="25003b5bb2bda0d5b558d357cd8eb6c96fa20d776b815950b46ff3444791d1cf","supported SDL2 file hash");
  module=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);check(module!=nullptr,"load only SDL2 in standalone helper");
  check(sdl.bind(module),"bind production SDL function declarations");
  init=symbol<decltype(init)>(module,"SDL_Init");quit=symbol<decltype(quit)>(module,"SDL_Quit");hint=symbol<decltype(hint)>(module,"SDL_SetHintWithPriority");
  attach=symbol<decltype(attach)>(module,"SDL_JoystickAttachVirtual");detach=symbol<decltype(detach)>(module,"SDL_JoystickDetachVirtual");
  setButton=symbol<decltype(setButton)>(module,"SDL_JoystickSetVirtualButton");setAxis=symbol<decltype(setAxis)>(module,"SDL_JoystickSetVirtualAxis");
  delWatch=symbol<decltype(delWatch)>(module,"SDL_DelEventWatch");
  // SDL_HINT_OVERRIDE wins over inherited environment and normal hints.
  for(const char* name:{"SDL_JOYSTICK_HIDAPI","SDL_JOYSTICK_RAWINPUT","SDL_XINPUT_ENABLED","SDL_DIRECTINPUT_ENABLED"})check(hint(name,"0",2)!=0,"disable physical SDL backend with override priority");
  check(hint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS","1",2)!=0,"enable virtual events without a focused window");
  const int status=init(0x2000);initialized=true;check(status==0,"initialize controller subsystem without a window");
  check(sdl.count()==0,"physical backends must expose zero devices before virtual fixtures");
  sdl.addWatch(watch,this);watching=true;
 }
 int index(int id){for(int i=0;i<sdl.count();++i)if(sdl.deviceId(i)==id)return i;return -1;}
 struct Device {int id;void* joystick;void* controller;gcr::Route route;gcr::Layout layout;gcr::Identity identity;};
 Device add(bool mapped){
  const int i=attach(mapped?1:2,mapped?6:2,mapped?21:11,1);check(i>=0,"attach process-local virtual device");
  const int id=sdl.deviceId(i);ids.push_back(id);
  void* controller=mapped?sdl.openController(i):nullptr;check(!mapped||controller,"open mapped virtual controller");
  void* joystick=mapped?sdl.controllerJoystick(controller):sdl.openJoystick(i);check(joystick!=nullptr,"open virtual joystick");
  handles.emplace_back(mapped?controller:joystick,mapped);
  char guid[33]{};sdl.guidString(sdl.deviceGuid(i),guid,33);gcr::Identity identity;identity.model=guid;
  return {id,joystick,controller,mapped?gcr::Route::sdl_gamecontroller:gcr::Route::sdl_joystick,
   {static_cast<std::uint16_t>(mapped?6:sdl.numAxes(joystick)),static_cast<std::uint16_t>(sdl.numButtons(joystick)),static_cast<std::uint16_t>(sdl.numHats(joystick)),0},identity};
 }
 gcr::EndpointToken token(const Device& d){return {static_cast<std::uint64_t>(static_cast<unsigned>(d.id)+1)*4+static_cast<unsigned>(d.route),1};}
 gcr::EndpointView endpoint(const Device& d,std::optional<gcr::RecordId> owner={}){return {token(d),d.route,d.layout,d.identity,true,owner};}
 bool saw(unsigned type,int id){std::lock_guard lock(eventsMutex);return std::find(events.begin(),events.end(),std::pair<unsigned,int>{type,id})!=events.end();}
 void run(){
  const int baseline=sdl.count();
  const auto a=add(false),b=add(false),c=add(true),d=add(true);
  check(sdl.count()==baseline+4,"four independent virtual endpoints coexist");
  check(a.identity.model==b.identity.model&&c.identity.model==d.identity.model,"identical-model cases use actual SDL GUID ABI");
  const std::array<Device,4> devices={a,b,c,d};
  for(unsigned n=0;n<devices.size();++n){check(setButton(devices[n].joystick,static_cast<int>(n),1)==0,"set only owned virtual button");check(setAxis(devices[n].joystick,0,static_cast<short>(1000+n*1000))==0,"set only owned virtual axis");}
  sdl.controllerUpdate();sdl.joystickUpdate();
  for(unsigned n=0;n<devices.size();++n){
   for(unsigned button=0;button<4;++button)check(sdl.button(devices[n].joystick,button)==(button==n),"button state does not leak across devices");
   check(sdl.axis(devices[n].joystick,0)==1000+static_cast<int>(n)*1000,"axis state remains per-device");
   if(devices[n].controller)check(sdl.controllerAxis(devices[n].controller,0)==sdl.axis(devices[n].joystick,0),"mapped and raw views agree on their shared device");
  }
  auto secondController=sdl.openController(index(c.id));check(secondController&&sdl.controllerJoystick(secondController)==c.joystick,"a second logical owner opens the same physical controller independently");
  sdl.closeController(secondController);check(sdl.attached(c.joystick)&&sdl.controllerAxis(c.controller,0)==3000,"closing a second owning controller reference preserves the first owner");
  auto alias=sdl.openJoystick(index(c.id));check(alias==c.joystick,"mapped controller/raw joystick views share the same physical handle");
  sdl.closeJoystick(alias);check(sdl.attached(c.joystick),"closing extra raw reference does not close controller-owned reference");
  const int oldB=index(b.id);check(detach(index(a.id))==0,"detach only virtual A");sdl.controllerUpdate();sdl.joystickUpdate();
  check(!sdl.attached(a.joystick)&&sdl.attached(b.joystick)&&index(b.id)==oldB-1,"device-index compaction does not change B identity/attachment");
  const auto replacement=add(false);check(replacement.id!=a.id&&replacement.identity.model==a.identity.model,"returning identical virtual device has a new instance id");
  check(sdl.count()==baseline+4&&saw(0x606,a.id),"remove/add with unchanged count still emits old instance removal");
  gcr::RecordView lost{0,1,a.route,a.layout,a.identity,false,true,std::nullopt};
  gcr::RecordView reserved{1,1,b.route,b.layout,b.identity,true,true,token(b)};
  std::array<gcr::RecordView,2> records={lost,reserved};
  std::array<gcr::EndpointView,4> endpoints={endpoint(b,1),endpoint(c,2),endpoint(d,3),endpoint(replacement)};
  auto match=gcr::match_candidate(records[0],records,endpoints,true);
  check(match.kind==gcr::MatchKind::unique_substitution&&match.endpoint==token(replacement),"production matcher reclaims the only unowned compatible actual SDL endpoint");
  check(detach(index(b.id))==0,"detach second identical raw endpoint");sdl.joystickUpdate();
  records[1].connected=false;records[1].endpoint.reset();endpoints[0].connected=false;
  match=gcr::match_candidate(records[0],records,endpoints,true);
  check(match.kind==gcr::MatchKind::ambiguous&&!match.endpoint,"one return cannot be guessed between two missing identical players");
  check(detach(index(c.id))==0,"detach mapped virtual device");sdl.controllerUpdate();
  const auto mappedReturn=add(true);
  check(!sdl.attached(c.joystick)&&sdl.attached(mappedReturn.joystick)&&sdl.attached(d.joystick)&&saw(0x654,c.id),"mapped detach preserves other player and emits physical instance removal");
  std::cout<<"four-device SDL virtual lifecycle/raw-mapped alias/core matching passed; baseline physical visibility="<<baseline<<'\n';
 }
};
}
int wmain(int argc,wchar_t** argv){if(argc!=2)return 2;try{Session session;session.open(argv[1]);session.run();return 0;}catch(const std::exception& e){std::cerr<<"SDL virtual test failed: "<<e.what()<<'\n';return 1;}}
