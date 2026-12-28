// SPDX-License-Identifier: GPL-3.0-or-later
#include "gcr/platform.hpp"
#include "gcr/core.hpp"
#include "gcr/protocol.hpp"
#include "gcr/sdl_api.hpp"
#include "gcr/script_dependencies.hpp"
#include <MinHook.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <cstdio>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include <Xinput.h>
#include <tlhelp32.h>
#include <bcrypt.h>

namespace gcr { namespace {
constexpr unsigned capacity=32;
HMODULE de{},exe{},selfModule{};
SdlApi sdl;
DWORD inputThread{};
bool installed=false,installAttempted=false,failed=false,serviceBusy=false;
std::atomic<bool> topologyDirty{true};
std::atomic<std::uint32_t> removedRecords{};
std::array<std::atomic<int>,capacity> watchedIds{};
std::uint32_t topologyGeneration=1,lossSequence=0,nativeSequence=0,cookie=1;
std::uint32_t lastRequest=0,lastScriptSequence=0;
ULONGLONG lastHeartbeat=0,lastInventory=0;
ULONGLONG lastServiceMicros=0,lastSdlMicros=0;
bool serviceTimeValid=false,sdlSampled=false,candidatePublicationValid=false;
bool scoringContextSeen=false;
void* candidatePublicationBridge{};
std::array<int,capacity*5> publishedCandidates{};
void* lastBridge{};
void* rejectedBridge{};
bool bridgeReady=false,playing=false,networkGame=false,practice=false,uiSafe=false,pauseEligible=true;
int lastUiPhase=0;
std::uint32_t activeMask=0,missingMask=0,ambiguousMask=0,recoveredMask=0;
bool barrier=false,pauseOwned=false,pauseFailed=false,resumeAccepted=false;
bool nativeResumePending=false;
std::uint32_t nativeResumeLoss=0;
// A loss observed inside somebody else's pause can be synchronized without
// permission to create a new pause. A later loss during an unpaused countdown
// must not reuse the earlier Resume, even if the controller returns at once.
bool observedUserPause=false,newPauseRequired=false;
bool lossPending=false,failoverSent=false,freshDiscoveryBlocked=false,registryFullLogged=false;
bool privateFallbackSent=false;
bool profileInventoryTruncatedLogged=false;
bool publicationDirty=false;
int bridgeStartupStage=0;
int nativePhase=0,ackResult=0,ackSeq=0;

template<class T> T& at(void* p,std::size_t o){return *reinterpret_cast<T*>(static_cast<unsigned char*>(p)+o);}
void* address(std::size_t r){return reinterpret_cast<unsigned char*>(de)+r;}
void* game_address(std::size_t va){return reinterpret_cast<unsigned char*>(exe)+(va-0x400000);}
template<class T> T fn(std::size_t r){return reinterpret_cast<T>(address(r));}
using Read=void(__thiscall*)(void*,LogicalState*);
using Member=void(__thiscall*)(void*);
using IndexMember=void(__thiscall*)(void*,unsigned);
using Poll=void(__cdecl*)();
using NativeState=DWORD(WINAPI*)(DWORD,LogicalState*);
using NativeCaps=DWORD(WINAPI*)(DWORD,DWORD,void*);
using GetGlobal=void*(__cdecl*)(std::uint32_t);
using GetInt=bool(__thiscall*)(void*,std::uint32_t,int*);
using SetInt=void(__thiscall*)(void*,std::uint32_t,int);
using Component=void*(__thiscall*)(void*,std::uint32_t);
using SetChecksum=void(__thiscall*)(void*,std::uint32_t,std::uint32_t);
using SetStruct=void(__thiscall*)(void*,std::uint32_t,void*);
using Run=void(__cdecl*)(std::uint32_t);
using RunParams=void(__cdecl*)(std::uint32_t,void*);
using CreateStruct=void*(__cdecl*)();
using FreeStruct=void(__cdecl*)(void*);
using Register=void*(__cdecl*)(bool);
using PairSDL=void(__thiscall*)(void*,unsigned,void*);
using Pair=void(__cdecl*)(int,void*);
using GetString=void(__cdecl*)(const char*,const char*,const char*,char*,const char*);
using DeviceName=const char*(__cdecl*)(int);
using PairFunc=bool(__cdecl*)(void*,void*);
const volatile unsigned char* pauseFlag{};
using GlobalInt=int(__cdecl*)(std::uint32_t);
GlobalInt globalInteger{};
Read originalRead{},originalNativeRead{};
Poll originalUpdate{},originalPoll{};
NativeState originalState{};
Member originalGrab{},originalDefaults{};
GetString originalString{};
IndexMember originalSaveKey{},originalSaveAxis{};
using SetType=void(__thiscall*)(void*,int);
SetType originalType{};
PairFunc originalPairFunc{};
NativeState rawState{};NativeCaps rawCaps{};
std::array<Member,6> originalScores{};
GetGlobal getGlobal{};GetInt getInteger{};SetInt setInteger{};
Component findComponent{};
SetChecksum setChecksum{};SetStruct setStructure{};
Run runScript{};RunParams runParams{};CreateStruct createStruct{};FreeStruct freeStruct{};Member initStruct{};
const char* inputPath{};
DeviceName mappedDeviceName{};
using RecoveryKeyState=SHORT(WINAPI*)(int);
using RecoveryForegroundWindow=HWND(WINAPI*)();
using RecoveryWindowProcess=DWORD(WINAPI*)(HWND,LPDWORD);
RecoveryKeyState recoveryKeyState=&GetAsyncKeyState;
RecoveryForegroundWindow recoveryForegroundWindow=&GetForegroundWindow;
RecoveryWindowProcess recoveryWindowProcess=&GetWindowThreadProcessId;
// Require an observed release even if F10 was already held during startup.
bool recoveryHotkeyHeld=true;

struct Sample {
 bool connected=false;
 DWORD error=ERROR_DEVICE_NOT_CONNECTED;
 void* controller{};void* joystick{};
 int instance=-1,axes=0,buttons=0,hats=0;
 std::array<short,32> rawAxes{};
 std::array<unsigned char,64> rawButtons{},rawHats{};
 std::array<short,6> mappedAxes{};
 std::array<unsigned char,21> mappedButtons{};
 LogicalState xi{};
};
struct Record {
 void* object{};RecordId id{};Route route{};Layout layout{};Identity identity;
 int instance=-1,source=-1,slot=-1;std::uint64_t generation=1;
 bool present=false,ever=false,created=false,prime=false,eligible=true;
 std::string profile,name;
 PacketTracker packets;ReleaseGate gate,menuGate;
 std::optional<float> tiltThreshold;
 Sample sample;
 std::uint64_t sampleEpoch=0;
};
struct Candidate {
 EndpointView view;int index=-1,instance=-1,source=-1;
 void* controller{};void* joystick{};
};
std::vector<Record> records;
std::vector<Candidate> candidates;
std::vector<int> lastTopology;
std::uint32_t xinputMask=0;
std::array<std::uint64_t,4> nativeGenerations{1,1,1,1};
std::array<bool,4> nativeConnected{};
thread_local unsigned epochDepth=0,translationDepth=0;
std::uint64_t inputEpoch=0;
thread_local Record* translating=nullptr;
thread_local bool capturing=false;
struct FreshContext {void* object{};std::string key,name;unsigned ordinal{};bool overlay=false;};
thread_local FreshContext* fresh=nullptr;
int challengeSlot=-1,challengeStage=0,proposalSlot=-1;
std::uint32_t challengeTopology=0,proposalToken=0;
std::uint32_t challengeToken=0;
int challengeError=0;
std::array<std::uint64_t,capacity> challengeOwnedBaseline{};
std::uint32_t proposalSequence=0;
std::array<unsigned char,capacity> challengeStates{};
std::vector<std::pair<std::uint32_t,EndpointToken>> tokenTable;
std::uint32_t nextToken=1;

// The script GameIsPaused CFunc writes to its script context on its true path.
// Native code must only read the exact flag used by that predicate/scoring.
bool is_paused(){return pauseFlag&&*pauseFlag!=0;}
void log_modules(){
 auto snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,GetCurrentProcessId());
 if(snapshot==INVALID_HANDLE_VALUE)return;
 MODULEENTRY32W entry{};entry.dwSize=sizeof(entry);
 if(Module32FirstW(snapshot,&entry))do{log("module base=%p size=%lu name=%ls",entry.modBaseAddr,entry.modBaseSize,entry.szModule);}while(Module32NextW(snapshot,&entry));
 CloseHandle(snapshot);
}
std::string payload_sha256(std::span<const unsigned char> bytes){
 BCRYPT_ALG_HANDLE alg{};BCRYPT_HASH_HANDLE hash{};std::string result;
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return result;
 if(BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0){
  std::array<unsigned char,32> digest{};
  if(BCryptHashData(hash,const_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),0)>=0&&BCryptFinishHash(hash,digest.data(),32,0)>=0){constexpr char hex[]="0123456789abcdef";for(auto byte:digest){result+=hex[byte>>4];result+=hex[byte&15];}}
  BCryptDestroyHash(hash);
 }
 BCryptCloseAlgorithmProvider(alg,0);return result;
}
std::uint32_t archive_be32(const unsigned char* p){return (std::uint32_t(p[0])<<24)|(std::uint32_t(p[1])<<16)|(std::uint32_t(p[2])<<8)|p[3];}
struct CompatibilityFile {
 FILE* file{};std::uint64_t size{};std::wstring path;
 explicit CompatibilityFile(std::wstring name):path(std::move(name)){
  if(_wfopen_s(&file,path.c_str(),L"rb")||!file)return;
  if(_fseeki64(file,0,SEEK_END)){std::fclose(file);file=nullptr;return;}const auto length=_ftelli64(file);
  if(length<0){std::fclose(file);file=nullptr;return;}size=static_cast<std::uint64_t>(length);
 }
 ~CompatibilityFile(){if(file)std::fclose(file);}
 bool read(std::uint64_t offset,std::size_t count,std::vector<unsigned char>& out){
  if(!file||offset>size||count>size-offset||count>16*1024*1024)return false;
  out.resize(count);return !_fseeki64(file,static_cast<__int64>(offset),SEEK_SET)&&std::fread(out.data(),1,count,file)==count;
 }
 bool raw(){std::vector<unsigned char> magic;if(!read(0,4,magic)){log("script compatibility: cannot read %ls",path.c_str());return false;}if(!std::memcmp(magic.data(),"CHNK",4)){log("script compatibility: compressed CHNK container unsupported: %ls; use an uncompressed PAK/PAB export",path.c_str());return false;}return true;}
};
bool required_script_payload(std::span<const unsigned char> qb,const compat::ScriptDependency& dependency){
 if(qb.size()<28){log("script compatibility: entry=%08x invalid QB header",dependency.entry);return false;}
 const auto length=archive_be32(qb.data()+4);
 if(length<28||length>qb.size()){log("script compatibility: entry=%08x invalid QB length",dependency.entry);return false;}
 unsigned matches=0;std::span<const unsigned char> payload;
 for(std::size_t at=28;at+20<=length;at+=4){const auto p=qb.data()+at;
  if(archive_be32(p)!=0x00200700u||archive_be32(p+4)!=dependency.script)continue;
  if(archive_be32(p+8)!=dependency.entry){log("script compatibility: entry=%08x function=%08x filename key mismatch",dependency.entry,dependency.script);return false;}
  ++matches;const auto body=archive_be32(p+12);
  if(body!=at+20||archive_be32(p+16)!=0||body>length||length-body<12){log("script compatibility: entry=%08x function=%08x malformed script record",dependency.entry,dependency.script);return false;}
  const auto rawBytes=archive_be32(qb.data()+body+4),storedBytes=archive_be32(qb.data()+body+8);
  if(!rawBytes||rawBytes>16*1024*1024||!storedBytes||storedBytes>rawBytes||storedBytes>length-body-12){log("script compatibility: entry=%08x function=%08x invalid payload length",dependency.entry,dependency.script);return false;}
  payload=qb.subspan(body,12+storedBytes);
 }
 if(matches!=1){log("script compatibility: entry=%08x function=%08x expected one script record; found=%u",dependency.entry,dependency.script,matches);return false;}
 const auto actual=payload_sha256(payload);
 if(payload.size()!=dependency.bytes||actual!=dependency.sha256){log("script compatibility: entry=%08x function=%08x payload mismatch expected=%s actual=%s",dependency.entry,dependency.script,dependency.sha256,actual.c_str());return false;}
 return true;
}
bool check_script_dependencies(const std::wstring& root,std::span<const compat::ScriptDependency> dependencies=compat::script_dependencies){
 if(dependencies.empty()){log("script compatibility: required function manifest is empty; no game hooks installed");return false;}
 CompatibilityFile pak(root+L"\\DATA\\PAK\\tb.pak.xen"),pab(root+L"\\DATA\\PAK\\tb.pab.xen");
 if(!pak.raw())return false;
 std::vector<unsigned char> header;if(!pak.read(0,static_cast<std::size_t>(std::min<std::uint64_t>(pak.size,16*1024*1024)),header)){log("script compatibility: cannot read PAK entry table: %ls",pak.path.c_str());return false;}
 struct Entry {std::uint32_t key,offset,bytes;std::size_t header;};std::vector<Entry> entries;bool terminated=false;
 for(std::size_t at=0;at+32<=header.size();){const auto p=header.data()+at;const auto type=archive_be32(p);
  if(type==checksum(".last")||type==checksum("last")||type==0x2cb3ef3bu){terminated=true;break;}
  entries.push_back({archive_be32(p+16),archive_be32(p+4),archive_be32(p+8),at});const auto step=(archive_be32(p+28)&0x20)?192u:32u;
  if(step>header.size()-at)break;at+=step;
 }
 if(!terminated||entries.empty()){log("script compatibility: unterminated entry table: %ls",pak.path.c_str());return false;}
 const auto first=entries.front().offset;bool split=first==0;
 for(const auto& e:entries)if(std::uint64_t(e.header)+e.offset+e.bytes>pak.size)split=true;
 if(split){if(!pab.raw())return false;if(first&&first>pak.size){log("script compatibility: invalid split boundary=%u in %ls",first,pak.path.c_str());return false;}}
 std::uint32_t cachedKey=0;bool cached=false;std::vector<unsigned char> qb;
 for(const auto& dependency:dependencies){
  if(!cached||cachedKey!=dependency.entry){const Entry* selected=nullptr;for(const auto& e:entries)if(e.key==dependency.entry){if(selected){log("script compatibility: duplicate entry=%08x in %ls",dependency.entry,pak.path.c_str());return false;}selected=&e;}
   if(!selected){log("script compatibility: missing entry=%08x in %ls",dependency.entry,pak.path.c_str());return false;}
   const auto absolute=std::uint64_t(selected->header)+selected->offset;
   const bool inCompanion=split&&(!first||absolute>=first);
   if(split&&first&&!inCompanion&&selected->bytes>first-absolute){log("script compatibility: entry=%08x crosses PAK/PAB boundary",dependency.entry);return false;}
   const auto offset=inCompanion?(first?absolute-first:selected->offset):absolute;
   auto& file=inCompanion?pab:pak;if(!file.read(offset,selected->bytes,qb)){log("script compatibility: entry=%08x outside %ls",dependency.entry,file.path.c_str());return false;}
   cached=true;cachedKey=dependency.entry;
  }
  if(!required_script_payload(qb,dependency))return false;
 }
 log("script compatibility: verified %zu required function payloads",dependencies.size());return true;
}
bool check_binary_pin(const std::wstring& path,const char* expected){const auto actual=sha256_file(path);if(actual==expected)return true;log("unsupported binary: %ls expected SHA256=%s actual=%s; no game hooks installed",path.c_str(),expected,actual.empty()?"<unreadable>":actual.c_str());return false;}
bool writable_integer(void* value){
 const auto p=reinterpret_cast<std::uintptr_t>(value);if(!p||(p&3u))return false;
 MEMORY_BASIC_INFORMATION memory{};
 if(!VirtualQuery(value,&memory,sizeof(memory))||memory.State!=MEM_COMMIT||(memory.Protect&PAGE_GUARD))return false;
 const DWORD access=memory.Protect&0xffu;
 if(access!=PAGE_READWRITE&&access!=PAGE_WRITECOPY&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY)return false;
 const auto end=reinterpret_cast<std::uintptr_t>(memory.BaseAddress)+memory.RegionSize;
 return end>=p&&end-p>=sizeof(int);
}
bool set(void* st,std::uint32_t key,int value){
 if(!st||st==rejectedBridge)return false;
 static const auto privateKeys=[](){std::array<std::uint32_t,protocol::fields.size()> keys{};for(std::size_t i=0;i<keys.size();++i)keys[i]=protocol::fields[i].key;std::sort(keys.begin(),keys.end());return keys;}();
 const bool privateKey=std::binary_search(privateKeys.begin(),privateKeys.end(),key);
 int current=0;if(privateKey&&getInteger(st,key,&current)&&current==value)return true;
 auto node=privateKey&&findComponent?findComponent(st,key):nullptr;
 // SetIntItem replaces/frees a component. The private bridge already declares
 // every integer: update only its payload, preserving ownership and links.
 if(!node||(reinterpret_cast<std::uintptr_t>(node)&3u)||!memory_readable(node,16)||
    at<unsigned char>(node,2)!=1||at<std::uint32_t>(node,4)!=key||
    !writable_integer(static_cast<unsigned char*>(node)+8)){
  log("bridge write rejected key=%08x structure=%p component=%p; recovery UI disabled until reload",key,st,node);
  rejectedBridge=st;bridgeReady=false;lastBridge=nullptr;return false;
 }
 auto& previous=at<int>(node,8);if(previous==value)return true;
 if(bridgeStartupStage>0&&bridgeStartupStage<6)log("bridge first publication: update integer key=%08x value=%d structure=%p component=%p",key,value,st,node);
 previous=value;publicationDirty=true;return true;
}
int get(void* st,std::uint32_t key,int fallback=0){int v=fallback;if(st)getInteger(st,key,&v);return v;}
std::string bounded(const char* p,std::size_t n=255){if(!p)return {};std::string out;for(std::size_t i=0;i<n&&memory_readable(p+i,1)&&p[i];++i)out+=p[i];return out;}
Record* record_for(void* obj){for(auto& r:records)if(r.object==obj)return &r;return nullptr;}
Record* record_slot(int slot){for(auto& r:records)if(r.slot==slot&&r.eligible)return &r;return nullptr;}
int player_controller_slot(int controller){
 if(controller<0)return -1;
 int found=-1;unsigned count=0;
 for(auto& r:records)if(r.eligible&&r.slot>=0&&r.slot<4){auto sio=at<void*>(r.object,0x33c);if(sio&&controller==at<int>(sio,0x10)){found=r.slot;++count;}}
 if(count)return count==1?found:-1;
 for(auto& r:records)if(r.eligible&&r.slot==controller){found=r.slot;++count;}
 return count==1?found:-1;
}
void* joystick(const Record& r){return r.route==Route::sdl_gamecontroller?sdl.controllerJoystick(at<void*>(r.object,0)):at<void*>(r.object,4);}
bool valid_counts(int a,int b,int h){return a>=0&&a<=32&&b>=0&&b<=64&&h>=0&&h<=64;}
bool actual_eligible(void* object){void* sio=at<void*>(object,0x33c);return !at<unsigned char>(object,0xa)&&(!sio||at<int>(sio,0x1f4)!=2);}
int slot_of(void* object){auto p=at<void*>(object,0x33c);if(!p)return -1;int v=at<int>(object,0x22c);return v>=0&&v<4?v:-1;}
std::uint32_t token_for(EndpointToken token) {
 for(auto& p:tokenTable)if(p.second==token)return p.first;
 if(tokenTable.size()>256)tokenTable.clear();
 std::uint32_t id=0;do{id=nextToken++ & 0x7fffffffu;}while(!id);
 tokenTable.push_back({id,token});return id;
}
Candidate* find_token(std::uint32_t token){for(auto& c:candidates)if(token_for(c.view.token)==token)return &c;return nullptr;}
RecordView view(const Record& r){return {r.id,r.generation,r.route,r.layout,r.identity,r.present,r.ever,r.present?std::optional<EndpointToken>(EndpointToken{r.route==Route::xinput?0x100000000ull+static_cast<unsigned>(r.source):static_cast<std::uint64_t>(static_cast<unsigned>(r.instance)+1)*4+static_cast<unsigned>(r.route),r.route==Route::xinput?nativeGenerations[r.source]:1}):std::nullopt};}
std::vector<RecordView> views(bool pairedOnly=false){std::vector<RecordView> out;for(auto& r:records)if(r.eligible&&(!pairedOnly||r.slot>=0)&&!(r.route==Route::xinput&&r.slot<0))out.push_back(view(r));return out;}
bool same_endpoint(const Record& r,const Candidate& c){return c.view.route==Route::xinput?r.route==Route::xinput&&r.source==c.source:r.route!=Route::xinput&&r.instance==c.instance;}
bool assigned_endpoint_owner(const Candidate& c,RecordId ignored=~RecordId{0}){for(auto& r:records)if(r.id!=ignored&&r.present&&r.slot>=0&&same_endpoint(r,c))return true;return false;}
bool unassigned_endpoint_owner(const Candidate& c){if(c.view.claimed_by)for(auto& r:records)if(r.id==*c.view.claimed_by)return r.present&&r.slot<0&&same_endpoint(r,c);return false;}
// Automatic recovery retains unassigned records' claims. Only a verified
// manual reclaim may open another owning reference, without retiring them.
bool manual_candidate_available(const Candidate& c){return !assigned_endpoint_owner(c)&&(!c.view.claimed_by||unassigned_endpoint_owner(c));}
std::vector<EndpointView> endpoint_views(bool manual=false){std::vector<EndpointView> out;for(auto& c:candidates){auto endpoint=c.view;if(manual&&manual_candidate_available(c)&&unassigned_endpoint_owner(c))endpoint.claimed_by.reset();out.push_back(std::move(endpoint));}return out;}

void mark_loss(Record& r) {
 if(!r.present)return;
 r.present=false;r.prime=true;topologyDirty=true;
 if(r.slot>=0&&(activeMask&(1u<<r.slot))&&playing&&!networkGame){
  const bool alreadyPaused=is_paused();
  const bool protectedPause=barrier&&alreadyPaused;
  if(barrier&&!alreadyPaused)newPauseRequired=true;
  ++lossSequence;if(!lossSequence)++lossSequence;
  lossPending=true;recoveredMask=0;resumeAccepted=false;nativeResumePending=false;pauseFailed=false;
  if(!protectedPause){failoverSent=false;privateFallbackSent=false;}
  if(options.autoPause&&alreadyPaused&&!barrier){
   barrier=true;pauseOwned=false;observedUserPause=true;newPauseRequired=false;
   log("controller loss adopted existing user pause loss=%u; no pause or menu requested",lossSequence);
  }
 }
 log("lost record=%u sio=%d route=%u instance=%d source=%d loss=%u active=0x%x",r.id,r.slot,unsigned(r.route),r.instance,r.source,lossSequence,activeMask);
}
int __cdecl watch(void*,SdlEvent* event) {
 if(event->type==0x605||event->type==0x606||event->type==0x653||event->type==0x654||event->type==0x655)topologyDirty.store(true,std::memory_order_relaxed);
 if(event->type==0x606||event->type==0x654){std::uint32_t bits=0;for(unsigned i=0;i<capacity;++i)if(watchedIds[i].load(std::memory_order_relaxed)==event->which)bits|=1u<<i;removedRecords.fetch_or(bits,std::memory_order_relaxed);}return 1;
}
Sample capture(const Record& r) {
 Sample sample;
 if(!r.eligible)return sample;
 if(r.route==Route::xinput){sample.error=rawState(static_cast<DWORD>(r.source),&sample.xi);sample.connected=sample.error==ERROR_SUCCESS;
  if(nativeConnected[r.source]!=sample.connected){nativeConnected[r.source]=sample.connected;++nativeGenerations[r.source];++topologyGeneration;topologyDirty=true;challengeSlot=-1;proposalToken=0;tokenTable.clear();}
  return sample;}
 sample.controller=r.route==Route::sdl_gamecontroller?at<void*>(r.object,0):nullptr;
 sample.joystick=joystick(r);if(!sample.joystick||!sdl.attached(sample.joystick))return sample;
 sample.instance=sdl.instanceId(sample.joystick);sample.axes=sdl.numAxes(sample.joystick);sample.buttons=sdl.numButtons(sample.joystick);sample.hats=sdl.numHats(sample.joystick);
 if(!valid_counts(sample.axes,sample.buttons,sample.hats))return sample;
 for(int i=0;i<sample.axes;++i)sample.rawAxes[i]=sdl.axis(sample.joystick,i);
 for(int i=0;i<sample.buttons;++i)sample.rawButtons[i]=sdl.button(sample.joystick,i);
 for(int i=0;i<sample.hats;++i)sample.rawHats[i]=sdl.hat(sample.joystick,i);
 if(sample.controller){for(int i=0;i<6;++i)sample.mappedAxes[i]=sdl.controllerAxis(sample.controller,i);for(int i=0;i<21;++i)sample.mappedButtons[i]=sdl.controllerButton(sample.controller,i);}
 sample.connected=sdl.attached(sample.joystick)&&sdl.instanceId(sample.joystick)==sample.instance&&sample.instance==r.instance;
 sample.error=sample.connected?ERROR_SUCCESS:ERROR_DEVICE_NOT_CONNECTED;return sample;
}
ULONGLONG monotonic_micros(){
 static const LONGLONG frequency=[](){LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return f.QuadPart;}();
 LARGE_INTEGER tick{};QueryPerformanceCounter(&tick);
 return static_cast<ULONGLONG>((tick.QuadPart/frequency)*1000000+(tick.QuadPart%frequency)*1000000/frequency);
}
void update_sdl_once(){const auto now=monotonic_micros();if(sdlSampled&&now-lastSdlMicros<1000)return;sdlSampled=true;lastSdlMicros=now;sdl.controllerUpdate();sdl.joystickUpdate();}
void sample_one(Record& r){
 if(epochDepth&&r.sampleEpoch==inputEpoch)return;
 capturing=true;update_sdl_once();sdl.lock();r.sample=capture(r);r.sampleEpoch=epochDepth?inputEpoch:0;
 if(removedRecords.load(std::memory_order_relaxed)&(1u<<r.id))r.sample.connected=false;
 if(r.present&&!r.sample.connected)mark_loss(r);sdl.unlock();capturing=false;
}
void sample_all(){capturing=true;update_sdl_once();sdl.lock();for(auto& r:records){r.sample=capture(r);r.sampleEpoch=0;if(r.present&&!r.sample.connected)mark_loss(r);}sdl.unlock();capturing=false;}
void refresh_missing_mask(){missingMask=0;for(auto& r:records)if(r.slot>=0&&r.eligible&&!r.present)missingMask|=1u<<r.slot;ambiguousMask&=missingMask;}
void check_active_health(){
 if(!activeMask)return;
 update_sdl_once();
 for(auto& r:records)if(r.eligible&&r.present&&r.slot>=0&&(activeMask&(1u<<r.slot))){
  sample_one(r);
 }
 refresh_missing_mask();
}

// These import shims only affect the exact original reader under a snapshot.
Sample* selected(void* handle){if(!translationDepth||!translating)return nullptr;auto& p=translating->sample;return handle==p.controller||handle==p.joystick?&p:nullptr;}
void __cdecl shim_cupdate(){if(!translationDepth)sdl.controllerUpdate();}
void __cdecl shim_jupdate(){if(!translationDepth)sdl.joystickUpdate();}
short __cdecl shim_caxis(void* h,int a){auto p=selected(h);return p?(a>=0&&a<6?p->mappedAxes[a]:0):sdl.controllerAxis(h,a);}
unsigned char __cdecl shim_cbutton(void* h,int b){auto p=selected(h);return p?(b>=0&&b<21?p->mappedButtons[b]:0):sdl.controllerButton(h,b);}
void* __cdecl shim_cjoystick(void* h){auto p=selected(h);return p?p->joystick:sdl.controllerJoystick(h);}
short __cdecl shim_jaxis(void* h,int a){auto p=selected(h);return p?(a>=0&&a<p->axes?p->rawAxes[a]:0):sdl.axis(h,a);}
unsigned char __cdecl shim_jbutton(void* h,int b){auto p=selected(h);return p?(b>=0&&b<p->buttons?p->rawButtons[b]:0):sdl.button(h,b);}
unsigned char __cdecl shim_jhat(void* h,int a){auto p=selected(h);return p?(a>=0&&a<p->hats?p->rawHats[a]:0):sdl.hat(h,a);}
int __cdecl shim_axes(void* h){auto p=selected(h);return p?p->axes:sdl.numAxes(h);}
int __cdecl shim_buttons(void* h){auto p=selected(h);return p?p->buttons:sdl.numButtons(h);}
int __cdecl shim_hats(void* h){auto p=selected(h);return p?p->hats:sdl.numHats(h);}
DWORD WINAPI state_hook(DWORD index,LogicalState* out){if(translationDepth&&translating&&translating->route==Route::xinput&&index==static_cast<DWORD>(translating->source)){*out=translating->sample.xi;return translating->sample.error;}return originalState(index,out);}

void bridge_publish();void bridge_consume();void service(bool force=false);bool protect_scoring();void recalc_masks();
struct Epoch {
 // A scoring body's nested readers reuse its active-controller snapshots.
 // A standalone read still captures only its own target, without bridge work.
 Epoch(){if(!epochDepth&&++inputEpoch==0)++inputEpoch;++epochDepth;}
 ~Epoch(){--epochDepth;}
};
void publish_translation(Record& r,LogicalState* out){
 *out=r.packets.publish(*out);
 if(auto cache=at<LogicalState*>(r.object,0x228);cache&&memory_readable(cache,16))*cache=*out;
 at<std::uint16_t>(r.object,0x234)=out->buttons;
}
void translate(Record& r,LogicalState* out,Read original){
 if(translationDepth){original(r.object,out);return;}
 Epoch epoch;
 sample_one(r);
 const int instrument=at<int>(r.object,0x340);
 if(!r.sample.connected||!r.present){refresh_missing_mask();protect_scoring();*out=neutral_for_instrument(0,instrument);publish_translation(r,out);return;}
 Record* previous=translating;translating=&r;++translationDepth;
 original(r.object,out);--translationDepth;translating=previous;
 auto levels=one_shot_action_levels(*out,instrument,r.tiltThreshold);
 if(r.prime){r.gate.reset(levels);r.menuGate.reset(out->buttons&0xf100u);r.prime=false;std::memcpy(static_cast<char*>(r.object)+0xe8,static_cast<char*>(r.object)+0xa8,64);std::memcpy(static_cast<char*>(r.object)+0x168,static_cast<char*>(r.object)+0x128,64);std::memcpy(static_cast<char*>(r.object)+0x1e8,static_cast<char*>(r.object)+0x1a8,64);}
 *out=suppress_reconnect_actions(*out,levels&~r.gate.filter(levels),instrument,r.tiltThreshold);
 auto menuLevels=out->buttons&0xf100u;auto menuAllowed=r.menuGate.filter(menuLevels);
 if(!playing||is_paused())out->buttons&=static_cast<std::uint16_t>(~(menuLevels&~menuAllowed));
 publish_translation(r,out);
}
void __fastcall read_hook(void* obj,void*,LogicalState* out){if(GetCurrentThreadId()!=inputThread||!installed){originalRead(obj,out);return;}auto r=record_for(obj);if(!r||!r->eligible){originalRead(obj,out);return;}translate(*r,out,originalRead);}
void __fastcall native_read_hook(void* obj,void*,LogicalState* out){if(GetCurrentThreadId()!=inputThread||!installed){originalNativeRead(obj,out);return;}auto r=record_for(obj);if(!r||!r->eligible){originalNativeRead(obj,out);return;}if(translationDepth){originalNativeRead(obj,out);return;}translate(*r,out,originalNativeRead);}

Identity identity_from(int index,void* joy){Identity id;char guid[33]{};sdl.guidString(sdl.deviceGuid(index),guid,33);id.model=guid;id.serial=bounded(sdl.serial(joy));id.physical_path=bounded(sdl.path(index));id.physical_path_verified=false;return id;}
Identity native_identity(int index,Layout& layout){Identity id;std::array<unsigned char,20> caps{};if(rawCaps(index,0,caps.data())==ERROR_SUCCESS){char model[48]{};std::snprintf(model,sizeof(model),"xinput:%02x:%02x",caps[0],caps[1]);id.model=model;layout.semantic_id=(unsigned(caps[0])<<8)|caps[1];}id.route_hint="XInput#"+std::to_string(index);return id;}
void adopt(){
 auto count=*static_cast<int*>(address(0x26a7e8));auto list=static_cast<void**>(address(0x26a800));
 if(count<0||count>32){failed=true;log("registry invalid count=%d",count);return;}
 for(int i=0;i<count;++i){void* obj=list[i];if(!memory_readable(obj,0x344)||record_for(obj))continue;
  bool native=at<unsigned char>(obj,8)!=0;void* gc=at<void*>(obj,0);void* raw=at<void*>(obj,4);
  if(!native&&!gc&&!raw)continue;
  Record r;r.object=obj;r.id=static_cast<RecordId>(i);r.route=native?Route::xinput:at<unsigned char>(obj,9)?Route::sdl_joystick:Route::sdl_gamecontroller;
  r.slot=slot_of(obj);r.eligible=actual_eligible(obj);r.source=native?at<int>(obj,0x230):-1;r.profile=bounded(at<char*>(obj,0x88));r.name=bounded(at<char*>(obj,0x90));
  if(native){if(r.source<0||r.source>3)continue;r.layout={4,14,0,0};r.identity=native_identity(r.source,r.layout);LogicalState state{};r.present=rawState(r.source,&state)==ERROR_SUCCESS;}
  else {auto joy=gc?sdl.controllerJoystick(gc):raw;if(!joy)continue;r.instance=sdl.instanceId(joy);r.present=sdl.attached(joy)!=0;int a=sdl.numAxes(joy),b=sdl.numButtons(joy),h=sdl.numHats(joy);if(!valid_counts(a,b,h))continue;r.layout={static_cast<std::uint16_t>(r.route==Route::sdl_gamecontroller?6:a),static_cast<std::uint16_t>(b),static_cast<std::uint16_t>(h),0};int idx=at<int>(obj,0x9c);if(idx>=0&&idx<sdl.count()&&sdl.deviceId(idx)==r.instance)r.identity=identity_from(idx,joy);else r.identity.model=bounded(at<char*>(obj,0x84));watchedIds[i].store(r.instance);}
  r.ever=r.present;records.push_back(std::move(r));log("adopt record=%d sio=%d route=%u present=%d profile=%s",i,records.back().slot,unsigned(records.back().route),records.back().present,records.back().profile.c_str());
 }
}

void enumerate(){
 candidates.clear();update_sdl_once();std::vector<int> topo;
 int count=sdl.count();for(int i=0;i<count;++i)topo.push_back(sdl.deviceId(i));
 std::uint32_t nativeMask=0;
 for(int i=0;i<4;++i){LogicalState state{};bool up=rawState(i,&state)==ERROR_SUCCESS;if(up)nativeMask|=1u<<i;if(up!=nativeConnected[i]){nativeConnected[i]=up;++nativeGenerations[i];++topologyGeneration;challengeSlot=-1;proposalToken=0;tokenTable.clear();}}
 if(topo!=lastTopology||nativeMask!=xinputMask){++topologyGeneration;lastTopology=topo;xinputMask=nativeMask;challengeSlot=-1;proposalToken=0;tokenTable.clear();log("topology generation=%u SDL=%d XInputmask=%x",topologyGeneration,count,nativeMask);}
 for(int i=0;i<count;++i){auto joy=sdl.openJoystick(i);if(!joy)continue;int a=sdl.numAxes(joy),b=sdl.numButtons(joy),h=sdl.numHats(joy);if(!valid_counts(a,b,h)){sdl.closeJoystick(joy);continue;}auto identity=identity_from(i,joy);int id=sdl.instanceId(joy);sdl.closeJoystick(joy);
  bool mapped=sdl.isController(i)!=0;
  for(int mode=0;mode<2;++mode){if(mode==0&&!mapped)continue;if(mode==1&&*static_cast<unsigned char*>(address(0x26a884)))continue;
   Candidate c;c.index=i;c.instance=id;c.view.route=mode==0?Route::sdl_gamecontroller:Route::sdl_joystick;c.view.layout={static_cast<std::uint16_t>(mode==0?6:a),static_cast<std::uint16_t>(b),static_cast<std::uint16_t>(h),0};c.view.identity=identity;c.view.connected=true;c.view.token={static_cast<std::uint64_t>(static_cast<unsigned>(id)+1)*4+static_cast<unsigned>(c.view.route),1};
   for(auto& r:records)if(r.route!=Route::xinput&&r.present&&r.instance==id&&(!c.view.claimed_by||r.slot>=0))c.view.claimed_by=r.id;
   candidates.push_back(std::move(c));
  }
 }
 for(int i=0;i<4;++i)if(nativeMask&(1u<<i)){Candidate c;c.source=i;c.view.route=Route::xinput;c.view.layout={4,14,0,0};c.view.identity=native_identity(i,c.view.layout);c.view.connected=true;c.view.token={0x100000000ull+static_cast<unsigned>(i),nativeGenerations[i]};for(auto& r:records)if(r.route==Route::xinput&&r.present&&r.source==i&&r.slot>=0)c.view.claimed_by=r.id;candidates.push_back(std::move(c));}
 *static_cast<int*>(address(0x26a880))=count;
 for(auto& r:records)if(r.route!=Route::xinput){int idx=-1;for(int i=0;i<count;++i)if(topo[i]==r.instance&&r.present){idx=i;break;}at<int>(r.object,0x9c)=idx;}
}

bool commit(Record& r,Candidate& c,bool allowUnassignedAlias=false){
 if(epochDepth)return false;
 if(c.view.claimed_by&&*c.view.claimed_by!=r.id&&!(allowUnassignedAlias&&unassigned_endpoint_owner(c)))return false;
 if(assigned_endpoint_owner(c,r.id))return false;
 if(c.view.route!=Route::xinput&&!allowUnassignedAlias)for(auto& other:records)if(other.id!=r.id&&other.present&&other.route!=Route::xinput&&other.instance==c.instance)return false;
 if(c.view.route==Route::xinput)for(auto& other:records)if(other.id!=r.id&&other.present&&other.route==Route::xinput&&other.slot>=0&&other.source==c.source)return false;
 if(!layout_compatible(r.route,r.layout,c.view.route,c.view.layout))return false;
 if(r.route==Route::xinput){LogicalState state{};if(rawState(c.source,&state)!=ERROR_SUCCESS)return false;Layout actual{4,14,0,0};auto identity=native_identity(c.source,actual);if(identity.model.empty()||(!c.view.identity.model.empty()&&identity.model!=c.view.identity.model)||!layout_compatible(r.route,r.layout,c.view.route,actual))return false;r.source=c.source;at<int>(r.object,0x230)=c.source;}
 else {if(c.index<0||c.index>=sdl.count()||sdl.deviceId(c.index)!=c.instance)return false;
  void* owned=r.route==Route::sdl_gamecontroller?sdl.openController(c.index):sdl.openJoystick(c.index);if(!owned)return false;void* joy=r.route==Route::sdl_gamecontroller?sdl.controllerJoystick(owned):owned;
  int a=joy?sdl.numAxes(joy):-1,b=joy?sdl.numButtons(joy):-1,h=joy?sdl.numHats(joy):-1;
  Layout actual{static_cast<std::uint16_t>(r.route==Route::sdl_gamecontroller?6:std::max(a,0)),static_cast<std::uint16_t>(std::max(b,0)),static_cast<std::uint16_t>(std::max(h,0)),0};
  if(!joy||!sdl.attached(joy)||sdl.instanceId(joy)!=c.instance||!valid_counts(a,b,h)||!layout_compatible(r.route,r.layout,c.view.route,actual)){if(r.route==Route::sdl_gamecontroller)sdl.closeController(owned);else sdl.closeJoystick(owned);return false;}
  void* old=r.route==Route::sdl_gamecontroller?at<void*>(r.object,0):at<void*>(r.object,4);
  if(r.route==Route::sdl_gamecontroller){at<void*>(r.object,0)=owned;at<void*>(r.object,4)=nullptr;}else{at<void*>(r.object,4)=owned;at<void*>(r.object,0)=nullptr;}
  at<int>(r.object,0x9c)=c.index;at<int>(r.object,0x78)=sdl.numAxes(joy);at<int>(r.object,0x7c)=sdl.numButtons(joy);at<int>(r.object,0x80)=sdl.numHats(joy);r.instance=c.instance;watchedIds[r.id].store(r.instance);
  if(old){if(r.route==Route::sdl_gamecontroller)sdl.closeController(old);else sdl.closeJoystick(old);}
 }
 r.present=true;r.ever=true;r.prime=true;++r.generation;r.identity=c.view.identity;c.view.claimed_by=r.id;
 for(auto& alias:candidates)if((c.view.route!=Route::xinput&&alias.view.route!=Route::xinput&&alias.instance==c.instance)||(c.view.route==Route::xinput&&alias.view.route==Route::xinput&&alias.source==c.source))alias.view.claimed_by=r.id;
 if(r.slot>=0)recoveredMask|=1u<<r.slot;
 log("reconnected record=%u sio=%d route=%u instance=%d source=%d generation=%llu",r.id,r.slot,unsigned(r.route),r.instance,r.source,r.generation);return true;
}

std::optional<std::vector<std::string>> saved_keys(){
 std::array<char,65536> names{};std::vector<std::string> result;if(!inputPath)return result;
 const auto written=GetPrivateProfileSectionNamesA(names.data(),static_cast<DWORD>(names.size()),inputPath);
 if(written>=names.size()-2){if(!profileInventoryTruncatedLogged){log("saved controller profile inventory exceeds supported buffer; fresh discovery deferred");profileInventoryTruncatedLogged=true;}return std::nullopt;}
 profileInventoryTruncatedLogged=false;
 for(const char* p=names.data();*p;p+=std::strlen(p)+1)result.emplace_back(p);return result;
}
void __fastcall grab_hook(void* obj,void*){if(fresh&&fresh->object==obj){auto buf=at<char*>(obj,0x88);if(buf&&memory_readable(buf,256)&&fresh->key.size()<256){strcpy_s(buf,256,fresh->key.c_str());at<unsigned>(obj,0x94)=fresh->ordinal;}}originalGrab(obj);}
void __cdecl string_hook(const char* section,const char* key,const char* def,char* dest,const char* fallback){originalString(section,key,def,dest,fallback);if(fresh&&section&&key&&dest&&!_stricmp(section,fresh->key.c_str())&&!_stricmp(key,"DeviceName")&&!dest[0]){strncpy_s(dest,128,fresh->name.c_str(),_TRUNCATE);fresh->overlay=true;}}
void __fastcall defaults_hook(void* obj,void*){if(fresh&&fresh->object==obj){log("suppressed automatic profile defaults section=%s",fresh->key.c_str());return;}originalDefaults(obj);}
bool ensure_metadata(Record& r){
 if(!r.created||!inputPath)return true;
 char buf[256]{};GetPrivateProfileStringA(r.profile.c_str(),"DeviceName","",buf,256,inputPath);
 if(!buf[0]&&!WritePrivateProfileStringA(r.profile.c_str(),"DeviceName",r.name.c_str(),inputPath)){log("explicit profile metadata save failed %lu",GetLastError());return false;}
 GetPrivateProfileStringA(r.profile.c_str(),"Type","",buf,256,inputPath);
 const int type=at<int>(r.object,0x340);const char* name=type==10?"Drums":type==11?"RBDrums":"Guitar";
 if(!buf[0]&&!WritePrivateProfileStringA(r.profile.c_str(),"Type",name,inputPath))return false;
 return true;
}
void __fastcall savekey_hook(void* obj,void*,unsigned id){auto r=record_for(obj);if(!r||ensure_metadata(*r))originalSaveKey(obj,id);}
void __fastcall saveaxis_hook(void* obj,void*,unsigned id){auto r=record_for(obj);if(!r||ensure_metadata(*r))originalSaveAxis(obj,id);}
void __fastcall type_hook(void* obj,void*,int type){auto r=record_for(obj);if(!r||ensure_metadata(*r))originalType(obj,type);}
bool __cdecl pairfunc_hook(void* params,void* script){
 // The ordinary UI persists the profile association. Complete only metadata
 // for module-created records, never write binding defaults here.
 int id=-1;if(!getInteger(params,0xb30d9965u,&id))return originalPairFunc(params,script);
 const auto count=*static_cast<int*>(address(0x26a7e8));
 if(id<0||id>=count||id>=32)return originalPairFunc(params,script);
 auto target=record_for(static_cast<void**>(address(0x26a800))[id]);
 if(target&&target->present)for(auto& other:records)if(other.id!=target->id&&other.present&&other.slot>=0&&((target->route==Route::xinput&&other.route==Route::xinput&&target->source==other.source)||(target->route!=Route::xinput&&other.route!=Route::xinput&&target->instance==other.instance))){log("binding refused: endpoint already assigned to another logical controller");return false;}
 if(target&&target->created&&!ensure_metadata(*target))return false;
 return originalPairFunc(params,script);
}

bool fresh_device_name(const Candidate& c,std::string& name){
 if(c.index<0||c.index>=sdl.count()||sdl.deviceId(c.index)!=c.instance)return false;
 const char* text=c.view.route==Route::sdl_gamecontroller?(mappedDeviceName?mappedDeviceName(c.index):nullptr):sdl.name(c.index);
 name.clear();if(!text)return false;
 for(unsigned i=0;i<256;++i){if(!memory_readable(text+i,1))return false;char ch=text[i];if(!ch){if(name.starts_with("SDL "))name.erase(0,4);return true;}name+=ch;}
 return false; // The original initializer copies into a256-byte buffer.
}
std::pair<std::string,int> saved_association(std::string_view model,const std::vector<std::string>& owned){
 const std::string prefix=std::string(model)+"_";
 std::pair<std::string,int> selected{{},-1};
 for(int slot=1;slot<4;++slot){char pref[256]{},name[16]{};std::snprintf(name,sizeof(name),"Device%d",slot);GetPrivateProfileStringA("Preferences",name,"",pref,256,inputPath);std::string key=pref;
  const bool reserved=std::any_of(owned.begin(),owned.end(),[&](const auto& profile){return !_stricmp(profile.c_str(),key.c_str());});
  if(key.size()>=prefix.size()&&!_strnicmp(key.c_str(),prefix.c_str(),prefix.size())&&!reserved){if(!selected.first.empty())return {{},-1};selected={std::move(key),slot};}
 }
 return selected;
}

void discover(){
 if(epochDepth||freshDiscoveryBlocked)return;
 auto keys=saved_keys();if(!keys)return;std::vector<std::string> owned;for(auto& r:records)owned.push_back(r.profile);
 for(auto& c:candidates){if(c.view.route==Route::xinput||c.view.claimed_by)continue;
  bool known=false,pending=false;for(auto& r:records)if(r.route!=Route::xinput){if(r.instance==c.instance&&r.present)known=true;if(!r.present&&r.slot>=0&&r.identity.model==c.view.identity.model)pending=true;}
  if(known||pending)continue;
  auto count=*static_cast<int*>(address(0x26a7e8));if(count>=32){if(!registryFullLogged){registryFullLogged=true;log("new controller registry full; existing recovery retained");}return;}
  struct JoystickListLock {JoystickListLock(){sdl.lock();}~JoystickListLock(){sdl.unlock();}} listLock;
  std::string displayName;if(!fresh_device_name(c,displayName))continue;
  const bool expectedMapped=sdl.isController(c.index)!=0;if((c.view.route==Route::sdl_gamecontroller)!=expectedMapped)continue;
  auto [saved,savedSlot]=saved_association(c.view.identity.model,owned);
  auto choice=select_profile(c.view.identity.model,saved.empty()?std::nullopt:std::optional<std::string_view>(saved),*keys,owned);if(!choice.selected())continue;
  void* obj=fn<Register>(0x6ee20)(false);if(!obj){freshDiscoveryBlocked=true;log("fresh allocation failed; fresh discovery disabled");return;}
  struct NameList {char* names[32]{};int ordinals[32]{};int count=0;} list;
  FreshContext context{obj,choice.key,displayName,choice.ordinal,false};fresh=&context;
  fn<PairSDL>(0x6a920)(obj,static_cast<unsigned>(c.index),&list);fresh=nullptr;
  void* gc=at<void*>(obj,0),*raw=at<void*>(obj,4);void* joy=gc?sdl.controllerJoystick(gc):raw;
  bool ok=joy&&sdl.attached(joy)&&sdl.instanceId(joy)==c.instance&&(at<unsigned char>(obj,9)!=0)==(c.view.route==Route::sdl_joystick);
  if(ok)ok=valid_counts(sdl.numAxes(joy),sdl.numButtons(joy),sdl.numHats(joy))&&at<unsigned char>(obj,0x14)<=32&&at<unsigned char>(obj,0x15)<=64&&at<unsigned char>(obj,0x16)<=64;
  if(!ok){if(gc)sdl.closeController(gc);else if(raw)sdl.closeJoystick(raw);at<void*>(obj,0)=nullptr;at<void*>(obj,4)=nullptr;freshDiscoveryBlocked=true;log("fresh initialization failed; disabling fresh discovery to bound allocations");return;}
  fn<IndexMember>(0x6a6b0)(obj,count);static_cast<void**>(address(0x26a800))[count]=obj;*static_cast<int*>(address(0x26a7e8))=count+1;
  adopt();auto r=record_for(obj);if(r)r->created=true;
  if(r&&savedSlot>=0){auto existing=static_cast<void**>(address(0x26a7c4))[savedSlot];if(existing&&at<unsigned char>(existing,0xa)){fn<Pair>(0x6eb10)(savedSlot,obj);r->slot=slot_of(obj);}}
  owned.push_back(choice.key);log("new device published registry=%d profile=%s saved_sio=%d",count,choice.key.c_str(),savedSlot);
 }
}

bool cross_api_claim_uncertain(const Candidate& c){for(auto& other:records)if(other.present&&other.slot>=0&&((c.view.route==Route::xinput)!=(other.route==Route::xinput)))return true;return false;}
void recalc_masks(){missingMask=0;ambiguousMask=0;for(auto& r:records)if(r.slot>=0&&r.eligible&&!r.present){missingMask|=1u<<r.slot;auto rs=views();auto es=endpoint_views();auto match=match_candidate(view(r),rs,es,true);bool cross=false;for(auto& c:candidates)if(!c.view.claimed_by&&layout_compatible(r.route,r.layout,c.view.route,c.view.layout)&&cross_api_claim_uncertain(c))cross=true;if(match.kind==MatchKind::ambiguous||cross)ambiguousMask|=1u<<r.slot;}}
void service(bool force){
 if(!installed||serviceBusy||GetCurrentThreadId()!=inputThread)return;
 if(epochDepth)return;
 const auto tick=monotonic_micros();if(!force&&serviceTimeValid&&tick-lastServiceMicros<4000)return;serviceTimeValid=true;lastServiceMicros=tick;
 serviceBusy=true;
 bridge_consume();
 if(!bridgeReady&&globalInteger){playing=globalInteger(checksum("playing_song"))!=0;networkGame=globalInteger(checksum("is_network_game"))!=0;if(!playing){barrier=false;pauseOwned=false;pauseFailed=false;resumeAccepted=false;nativeResumePending=false;observedUserPause=false;newPauseRequired=false;lossPending=false;failoverSent=false;}}
 auto gone=removedRecords.exchange(0);for(auto& r:records){r.slot=slot_of(r.object);r.eligible=actual_eligible(r.object);if(gone&(1u<<r.id))mark_loss(r);}
 const auto now=GetTickCount64();bool scan=force||topologyDirty.exchange(false)||now-lastInventory>100;
 if(scan){lastInventory=now;sample_all();enumerate();
  for(auto& r:records)if(r.eligible&&!r.present){
   // Unassigned native objects are fixed Windows source routes, not players
   // that may migrate into another source merely because it is available.
   if(r.route==Route::xinput&&(r.slot<0||!r.ever)){for(auto& c:candidates)if(c.view.route==Route::xinput&&c.source==r.source){bool claimed=c.view.claimed_by&&*c.view.claimed_by!=r.id;for(auto& other:records)if(other.id!=r.id&&other.slot>=0&&other.present&&other.route==Route::xinput&&other.source==r.source)claimed=true;r.identity=c.view.identity;r.layout=c.view.layout;if(r.slot>=0&&(claimed||cross_api_claim_uncertain(c)))continue;r.present=true;r.ever=true;r.prime=true;if(r.slot>=0)c.view.claimed_by=r.id;}continue;}
   auto rs=views(r.slot>=0);auto es=endpoint_views();auto m=match_candidate(view(r),rs,es,true);
   if(m.endpoint&&(m.kind==MatchKind::strong_identity||m.kind==MatchKind::unique_substitution)){for(auto& c:candidates)if(c.view.token==*m.endpoint){if(!cross_api_claim_uncertain(c))commit(r,c);break;}}}
  discover();
 }
 // Paused gameplay may stop requesting instrument reads. Keep the actual
 // binding translator running for recovered/held controls until they release.
 if(barrier&&is_paused())for(auto& r:records)if(r.present&&r.eligible&&r.slot>=0&&(activeMask&(1u<<r.slot))&&
    (r.prime||resume_blocking_actions(r.gate.blocked(),r.tiltThreshold)||r.menuGate.blocked())){
  auto reader=r.route==Route::xinput?originalNativeRead:originalRead;if(reader){LogicalState ignored{};translate(r,&ignored,reader);}
 }
 recalc_masks();bridge_publish();serviceBusy=false;
}

void native_menu_failover(bool replace=true){
 if(!is_paused())return;
 auto p=createStruct(),child=createStruct();if(!p||!child){if(p)freeStruct(p);if(child)freeStruct(child);return;}initStruct(p);initStruct(child);
 setChecksum(child,checksum("state"),checksum("Uistate_pausemenu"));setInteger(child,checksum("for_practice"),practice?1:0);
 setChecksum(p,checksum("event"),checksum(replace?"menu_replace":"menu_change"));setInteger(p,checksum("object"),1);setStructure(p,checksum("data"),child);freeStruct(child);runParams(checksum("ui_event_wait"),p);freeStruct(p);
 log("native pause menu failover requested; gameplay remains paused");
}
bool protect_scoring(){
 if(globalInteger){playing=globalInteger(checksum("playing_song"))!=0;networkGame=globalInteger(checksum("is_network_game"))!=0;}
 if(!playing||networkGame){barrier=false;pauseOwned=false;pauseFailed=false;resumeAccepted=false;nativeResumePending=false;observedUserPause=false;newPauseRequired=false;lossPending=false;failoverSent=false;if(!playing)scoringContextSeen=false;return false;}
 if(!options.autoPause)return false;
 if(barrier){
  const bool pausedNow=is_paused();
  if(pausedNow)newPauseRequired=false;
  if(!pausedNow){
   bool ready=!(missingMask&activeMask);for(auto& r:records)if(r.slot>=0&&(activeMask&(1u<<r.slot))&&(r.prime||resume_blocking_actions(r.gate.blocked(),r.tiltThreshold)))ready=false;
   // Respect a pre-existing native pause owner's deliberate normal resume,
   // or the native menu escape used after the private bridge failed.
   if(ready&&!newPauseRequired&&(resumeAccepted||!pauseOwned||failoverSent)){
    if(!nativeResumePending||nativeResumeLoss!=lossSequence){nativeResumePending=true;nativeResumeLoss=lossSequence;log("native Resume accepted for loss=%u; waiting for countdown",lossSequence);}
    if(globalInteger&&globalInteger(checksum("winport_in_countdown"))!=0)return true;
    barrier=false;lossPending=false;pauseOwned=false;failoverSent=false;resumeAccepted=false;nativeResumePending=false;observedUserPause=false;newPauseRequired=false;recoveredMask=0;log("native pause owner resumed with all active controllers synchronized");return false;
   }
   // Observing a user's pause does not grant permission to pause an excluded
   // game state (for example, while focus-related suspension is still active).
   if(observedUserPause&&!pauseEligible)return false;
   nativeResumePending=false;
   runScript(checksum("do_gh3_pause"));if(!is_paused()){barrier=false;pauseOwned=false;observedUserPause=false;newPauseRequired=false;pauseFailed=true;log("AutoPauseFailed external unpause; recovery-only for episode");return false;}
   pauseOwned=true;observedUserPause=false;newPauseRequired=false;native_menu_failover(false);failoverSent=true;log("unapproved resume re-paused with native menu restored");
  }
  return true;
 }
 if(!bridgeReady||!pauseEligible)return false;
 auto activeMissing=missingMask&activeMask;
 if(lossPending&&!pauseFailed&&!resumeAccepted){
  bool previous=is_paused();barrier=true;pauseOwned=!previous;observedUserPause=previous;newPauseRequired=false;
  if(!previous)runScript(checksum("do_gh3_pause"));
  if(!is_paused()){barrier=false;pauseOwned=false;observedUserPause=false;newPauseRequired=false;pauseFailed=true;nativePhase=int(protocol::Phase::failed);log("AutoPauseFailed loss=%u; continuing safe recovery-only scoring",lossSequence);return false;}
  log("pause barrier established loss=%u missing=0x%x already_paused=%d",lossSequence,activeMissing,previous);
  if(!previous&&!failoverSent){native_menu_failover(false);failoverSent=true;log("normal native pause menu opened for controller loss");}
 }
 return barrier;
}
void refresh_scoring_context(){
 if(!globalInteger)return;
 const bool actualPlaying=globalInteger(checksum("playing_song"))!=0;
 const bool actualNetwork=globalInteger(checksum("is_network_game"))!=0;
 if(!epochDepth&&(actualPlaying!=playing||actualNetwork!=networkGame||(actualPlaying&&!scoringContextSeen)))bridge_consume();
 playing=actualPlaying;networkGame=actualNetwork;scoringContextSeen=actualPlaying;
 if(!playing||networkGame){barrier=false;pauseOwned=false;pauseFailed=false;resumeAccepted=false;nativeResumePending=false;observedUserPause=false;newPauseRequired=false;lossPending=false;failoverSent=false;}
}
void score(unsigned index,void* obj){if(!installed||failed||GetCurrentThreadId()!=inputThread){originalScores[index](obj);return;}refresh_scoring_context();Epoch epoch;check_active_health();bool stop=protect_scoring();static ULONGLONG traceUntil=0;static std::uint32_t tracedLoss=0;if(options.diagnostics>=2){if(tracedLoss!=lossSequence){tracedLoss=lossSequence;traceUntil=GetTickCount64()+2000;}if(lossSequence&&GetTickCount64()<traceUntil)log("trace score=%u loss=%u missing=%x active=%x paused=%d stop=%d resume=%d",index,lossSequence,missingMask,activeMask,is_paused(),stop,resumeAccepted);}if(stop)return;originalScores[index](obj);}
void __fastcall score0(void* p,void*){score(0,p);}void __fastcall score1(void* p,void*){score(1,p);}void __fastcall score2(void* p,void*){score(2,p);}void __fastcall score3(void* p,void*){score(3,p);}void __fastcall score4(void* p,void*){score(4,p);}void __fastcall score5(void* p,void*){score(5,p);}

bool candidate_confirm(Candidate& c,Record& target){
 if(c.view.route==Route::xinput){LogicalState state{};if(rawState(c.source,&state)!=ERROR_SUCCESS)return false;
  constexpr unsigned short masks[]={1,2,4,8,0x10,0x20,0x40,0x80,0x100,0x200,0x1000,0x2000,0x4000,0x8000};const short axes[]={state.left_x,state.left_y,state.right_x,state.right_y};
  for(unsigned key:{10u,4u}){auto b=static_cast<char*>(target.object)+0x18+key*6;int index=at<short>(b,0);auto kind=at<unsigned char>(b,2);short threshold=at<short>(b,4);if(kind==0&&index>=0&&index<14&&(state.buttons&masks[index]))return true;
   // Match this build's native reader: axis0 and hat bindings are not used;
   // native axis-as-button comparisons ignore the invert flag.
   if(kind==1&&index>0&&index<4&&axes[index]>=threshold)return true;
  }return false;}
 if(c.index<0||c.index>=sdl.count()||sdl.deviceId(c.index)!=c.instance)return false;
 auto joy=sdl.openJoystick(c.index);if(!joy)return false;
 bool pressed=false;
 // Interpret this record's native Green/Start binding source/index/threshold.
 for(unsigned key:{10u,4u}){auto b=static_cast<char*>(target.object)+0x18+key*6;short index=at<short>(b,0);auto kind=at<unsigned char>(b,2);auto invert=at<unsigned char>(b,3);short threshold=at<short>(b,4);if(index<0)continue;
  if(kind==2&&index<sdl.numHats(joy)&&(threshold==1||threshold==2||threshold==4||threshold==8))pressed|=(sdl.hat(joy,index)&static_cast<unsigned char>(threshold))!=0;
  else if(kind==1){short value=0;bool valid=false;if(c.view.route==Route::sdl_gamecontroller&&index<6){auto gc=sdl.openController(c.index);if(gc){value=sdl.controllerAxis(gc,index);sdl.closeController(gc);valid=true;}}else if(c.view.route==Route::sdl_joystick&&index<sdl.numAxes(joy)){value=sdl.axis(joy,index);valid=true;}if(valid)pressed|=invert?value<=threshold:value>=threshold;}
  else if(kind==0){if(c.view.route==Route::sdl_gamecontroller&&index<21){auto gc=sdl.openController(c.index);if(gc){pressed|=sdl.controllerButton(gc,index)!=0;sdl.closeController(gc);}}else if(c.view.route==Route::sdl_joystick&&index<sdl.numButtons(joy))pressed|=sdl.button(joy,index)!=0;}
 }
 sdl.closeJoystick(joy);return pressed;
}
std::uint64_t control_signature(const Sample& s){
 std::uint64_t h=1469598103934665603ull;auto mix=[&](unsigned v){h^=v;h*=1099511628211ull;};
 mix(s.connected?1u:0u);mix(s.xi.buttons);mix(s.xi.left_trigger/32);mix(s.xi.right_trigger/32);mix(static_cast<unsigned short>(s.xi.left_x)/4096);mix(static_cast<unsigned short>(s.xi.left_y)/4096);mix(static_cast<unsigned short>(s.xi.right_x)/4096);mix(static_cast<unsigned short>(s.xi.right_y)/4096);
 for(auto b:s.rawButtons)mix(b);for(auto b:s.rawHats)mix(b);for(auto a:s.rawAxes)mix(static_cast<unsigned short>(a)/4096);for(auto b:s.mappedButtons)mix(b);return h;
}
void update_challenge(){
 if(challengeSlot<0||challengeTopology!=topologyGeneration|| (playing&&!is_paused()))return;
 auto target=record_slot(challengeSlot);if(!target||target->present){challengeSlot=-1;return;}
 update_sdl_once();
 std::array<std::uint64_t,capacity> ownedNow=challengeOwnedBaseline;bool ownedChanged=false;
 for(auto& owned:records)if(owned.present&&owned.slot>=0){ownedNow[owned.id]=control_signature(capture(owned));if(ownedNow[owned.id]!=challengeOwnedBaseline[owned.id])ownedChanged=true;}
 if(challengeSlot<0||challengeTopology!=topologyGeneration)return;
 const bool hadProposal=proposalToken!=0;
 unsigned completed=0;std::uint32_t winner=0;
 for(unsigned i=0;i<candidates.size()&&i<capacity;++i){auto& c=candidates[i];if(!manual_candidate_available(c)||(challengeToken&&token_for(c.view.token)!=challengeToken)||!layout_compatible(target->route,target->layout,c.view.route,c.view.layout))continue;bool down=candidate_confirm(c,*target);auto& st=challengeStates[i];if(st==0&&!down)st=1;else if(st==1&&down)st=2;else if(st==2&&!down){st=3;++completed;winner=token_for(c.view.token);}}
 bool candidateActivity=completed>0;for(auto stage:challengeStates)if(stage==2)candidateActivity=true;
 if(!hadProposal&&candidateActivity&&ownedChanged){challengeSlot=-1;proposalToken=0;challengeError=1;log("reclaim refused: connected controller also responded; possible API alias");return;}
 if(!hadProposal&&!candidateActivity)challengeOwnedBaseline=ownedNow;
 if(completed==1&&(!proposalToken||proposalToken==winner)){proposalToken=winner;proposalSlot=challengeSlot;++proposalSequence;log("reclaim proposal token=%u sio=%d",winner,proposalSlot);}else if(completed>1||(completed&&proposalToken&&proposalToken!=winner)){proposalToken=0;challengeSlot=-1;challengeError=1;challengeStates.fill(0);log("multiple reclaim controls responded; challenge rejected");}
}

void restore_native_menu_for_bridge_loss(){
 if(!barrier||!is_paused())return;
 const bool ownsPrivate=lastUiPhase>int(protocol::UiPhase::closed)&&lastUiPhase<int(protocol::UiPhase::countdown);
 if(ownsPrivate){if(privateFallbackSent)return;native_menu_failover(true);privateFallbackSent=true;failoverSent=true;}
 else if(pauseOwned&&!failoverSent){native_menu_failover(false);failoverSent=true;}
}
void bridge_consume(){
 using namespace protocol;
 // The QB globals become visible while the mod loader is still parsing files.
 // Visibility is not permission to mutate them. Wait for the after-mods
 // callback AND a completed monitor tick before starting the cookie handshake.
 if(!globalInteger||globalInteger(checksum("gcr_ready"))!=1){
  restore_native_menu_for_bridge_loss();
  bridgeReady=false;lastBridge=nullptr;rejectedBridge=nullptr;candidatePublicationValid=false;
  if(bridgeStartupStage!=1){log("bridge startup: waiting for script post-load readiness; no bridge access");bridgeStartupStage=1;}
  return;
 }
 if(bridgeStartupStage<2){log("bridge startup: script ready; looking up bridge");bridgeStartupStage=2;}
 auto st=getGlobal(checksum("gcr_bridge"));const auto now=GetTickCount64();
 if(bridgeStartupStage==2){log("bridge startup: lookup returned %p; validating schema",st);bridgeStartupStage=3;}
 if(st&&st!=rejectedBridge)rejectedBridge=nullptr;
 if(!st||st==rejectedBridge||get(st,field::schema)!=schema_version){restore_native_menu_for_bridge_loss();bridgeReady=false;lastBridge=nullptr;return;}
 auto seq=static_cast<std::uint32_t>(get(st,field::script_seq));
 if(!seq){restore_native_menu_for_bridge_loss();bridgeReady=false;lastBridge=nullptr;if(bridgeStartupStage<4){log("bridge startup: waiting for first complete script tick; no writes");bridgeStartupStage=4;}return;}
 if(st!=lastBridge||get(st,field::native_cookie)!=static_cast<int>(cookie)){lastBridge=st;candidatePublicationValid=false;cookie=(cookie+static_cast<std::uint32_t>(now&0x3fffffffu)+1)&0x7fffffffu;if(!cookie)cookie=1;lastRequest=0;lastScriptSequence=0;lastHeartbeat=now;bridgeReady=false;ackSeq=0;ackResult=int(Result::none);challengeSlot=-1;proposalToken=0;proposalSlot=-1;resumeAccepted=false;log("bridge startup: begin cookie write bridge=%p seq=%u cookie=%u",st,seq,cookie);if(!set(st,field::native_cookie,cookie))return;log("bridge startup: cookie written; waiting for script echo");bridgeStartupStage=4;}
 if(seq!=lastScriptSequence){lastScriptSequence=seq;lastHeartbeat=now;}
 bridgeReady=get(st,field::script_cookie)==static_cast<int>(cookie)&&seq!=0&&now-lastHeartbeat<2500;
 if(!bridgeReady){if(barrier&&now-lastHeartbeat>=2500)restore_native_menu_for_bridge_loss();return;}
 privateFallbackSent=false;
 if(bridgeStartupStage<5){log("bridge startup: script echo accepted; native publication enabled");bridgeStartupStage=5;}
 playing=get(st,field::playing)!=0;networkGame=get(st,field::network)!=0;practice=get(st,field::practice)!=0;uiSafe=get(st,field::ui_safe)!=0;pauseEligible=get(st,field::pause_eligible,1)!=0;lastUiPhase=get(st,field::ui_phase);
 std::uint32_t nextActiveMask=0;
 std::array<int,4> playerSlots{-1,-1,-1,-1};
 std::array<std::optional<float>,4> thresholds{};
 const std::uint32_t ctrKeys[]={field::p0_controller,field::p1_controller,field::p2_controller,field::p3_controller};
 const std::uint32_t botKeys[]={field::p0_bot,field::p1_bot,field::p2_bot,field::p3_bot};
 const std::uint32_t sioKeys[]={field::p0_sio,field::p1_sio,field::p2_sio,field::p3_sio};
 int n=std::clamp(get(st,field::player_count),0,4);
 for(auto& r:records){r.slot=slot_of(r.object);r.eligible=actual_eligible(r.object);}
 for(int i=0;i<4;++i){int found=i<n&&!get(st,botKeys[i])?player_controller_slot(get(st,ctrKeys[i],-100)):-1;playerSlots[i]=found;if(found>=0){nextActiveMask|=1u<<found;
   if(de){char name[32]{};std::snprintf(name,sizeof(name),"player%d_status",i+1);auto status=getGlobal(checksum(name));
    auto component=*static_cast<Component*>(address(0x19ff10));
    auto field=status&&component?component(status,0x16517034u):nullptr;
    if(field&&memory_readable(field,12)&&(at<unsigned char>(field,2)==1||at<unsigned char>(field,2)==2)){using Float=float(__thiscall*)(void*,std::uint32_t);float threshold=fn<Float>(0x8cc20)(status,0x16517034u);if(threshold>=-1.0f&&threshold<=0.0f)thresholds[found]=threshold;}
   }
  }}
 activeMask=nextActiveMask;
 for(auto& r:records)r.tiltThreshold=r.slot>=0&&r.slot<4?thresholds[r.slot]:std::nullopt;
 for(int i=0;i<4;++i)if(!set(st,sioKeys[i],playerSlots[i]))return;
 const bool privateUiActive=lastUiPhase>int(UiPhase::closed)&&lastUiPhase<=int(UiPhase::countdown);
 if(!privateUiActive){challengeSlot=-1;challengeToken=0;proposalToken=0;proposalSlot=-1;challengeStates.fill(0);if(get(st,field::resume_loss_seq)==0||get(st,field::resume_loss_seq)!=static_cast<int>(lossSequence))resumeAccepted=false;}
 if(!playing){barrier=false;pauseOwned=false;pauseFailed=false;resumeAccepted=false;nativeResumePending=false;observedUserPause=false;newPauseRequired=false;lossPending=false;failoverSent=false;}
 bool countdownDone=globalInteger?globalInteger(checksum("winport_in_countdown"))==0:lastUiPhase==int(UiPhase::closed);
 if(barrier&&resumeAccepted&&!newPauseRequired&&!is_paused()&&countdownDone&&get(st,field::resume_loss_seq)==static_cast<int>(lossSequence)&&!(missingMask&activeMask)){barrier=false;pauseOwned=false;resumeAccepted=false;nativeResumePending=false;observedUserPause=false;newPauseRequired=false;lossPending=false;recoveredMask=0;log("explicit resume completed");}
 auto req=static_cast<std::uint32_t>(get(st,field::request_seq));if(!req||req==lastRequest){update_challenge();return;}
 if(!generation_is_newer(req,lastRequest)&&!(lastRequest>=1000000000u&&req==1)){ackSeq=static_cast<int>(req);ackResult=int(Result::stale);update_challenge();return;}
 lastRequest=req;ackSeq=static_cast<int>(req);ackResult=int(Result::invalid);
 bool versions=get(st,field::request_loss_seq)==static_cast<int>(lossSequence)&&get(st,field::request_topology_seq)==static_cast<int>(topologyGeneration);
 int slot=get(st,field::request_slot,-1);auto target=record_slot(slot);auto kind=static_cast<Request>(get(st,field::request_kind));
 if(!versions)ackResult=int(Result::stale);
 else if(kind==Request::challenge&&privateUiActive&&target&&!target->present&&(!playing||is_paused())){auto selectedToken=static_cast<std::uint32_t>(get(st,field::request_token));auto selectedCandidate=selectedToken?find_token(selectedToken):nullptr;
  if(selectedToken&&(!selectedCandidate||!manual_candidate_available(*selectedCandidate)||!layout_compatible(target->route,target->layout,selectedCandidate->view.route,selectedCandidate->view.layout)))ackResult=int(Result::incompatible);
  else{challengeSlot=slot;challengeToken=selectedToken;challengeError=0;challengeTopology=topologyGeneration;challengeStates.fill(0);proposalToken=0;proposalSlot=-1;for(auto& owned:records)if(owned.present&&owned.slot>=0)challengeOwnedBaseline[owned.id]=control_signature(capture(owned));ackResult=int(Result::success);}}
 else if(kind==Request::commit&&privateUiActive&&target&&!target->present&&(!playing||is_paused())){auto token=static_cast<std::uint32_t>(get(st,field::request_token));auto c=find_token(token);if(c&&manual_candidate_available(*c)&&proposalToken==token&&proposalSlot==slot&&get(st,field::request_candidate_list_seq)==static_cast<int>(topologyGeneration)){
   auto rs=views(true);auto es=endpoint_views(true);ReclaimRequest request{target->id,target->generation,c->view.token,req};
   ackResult=validate_reclaim(request,view(*target),es,0,rs)==RequestResult::accepted?(commit(*target,*c,true)?int(Result::success):int(Result::failed)):int(Result::claimed);
   if(ackResult==int(Result::success)){proposalToken=0;challengeSlot=-1;}
  }else ackResult=int(Result::stale);}
 else if(kind==Request::resume&&privateUiActive){recalc_masks();bool gated=false;for(auto& r:records)if(r.slot>=0&&(activeMask&(1u<<r.slot))&&(r.prime||resume_blocking_actions(r.gate.blocked(),r.tiltThreshold)))gated=true;if(!(missingMask&activeMask)&&!gated){resumeAccepted=true;ackResult=int(Result::success);}else ackResult=int(Result::busy);}
 else if(kind==Request::cancel){challengeSlot=-1;proposalToken=0;challengeError=0;ackResult=int(Result::success);}
 update_challenge();
}
void bridge_publish(){
 using namespace protocol;auto st=lastBridge;if(GetCurrentThreadId()!=inputThread||!bridgeReady||!st)return;
 // A script reload can replace the global at the same input boundary. Never
 // publish through a pointer retained from a different global instance.
 if(getGlobal(checksum("gcr_bridge"))!=st){bridgeReady=false;lastBridge=nullptr;return;}
 const auto visible=playing?activeMask:15u;const auto visibleMissing=missingMask&visible,visibleAmbiguous=ambiguousMask&visible;
 set(st,field::native_cookie,cookie);set(st,field::loss_seq,lossSequence);set(st,field::topology_seq,topologyGeneration);set(st,field::missing_mask,visibleMissing);set(st,field::ambiguous_mask,visibleAmbiguous);set(st,field::recovered_mask,recoveredMask&visible);
 nativePhase=pauseFailed?int(Phase::failed):visibleMissing?int(visibleAmbiguous?Phase::ambiguous:Phase::missing):barrier?int(Phase::ready):int(Phase::idle);
 set(st,field::phase,nativePhase);set(st,field::pause_owned,pauseOwned?1:0);set(st,field::pause_ready,bridgeReady&&options.autoPause&&!failoverSent&&!pauseFailed?1:0);set(st,field::ack_seq,ackSeq);set(st,field::ack_result,ackResult);
 set(st,field::proposal_token,proposalToken);set(st,field::proposal_slot,proposalSlot);set(st,field::proposal_seq,proposalSequence);set(st,field::candidate_list_seq,topologyGeneration);set(st,field::challenge_error,challengeError);
 unsigned count=std::min<unsigned>(static_cast<unsigned>(candidates.size()),capacity);set(st,field::candidate_count,count);
 std::array<int,capacity*5> candidateValues{};
 for(unsigned i=0;i<capacity;++i){int token=0,route=0,mask=0,generation=0,challenge=0;if(i<count){auto& c=candidates[i];token=token_for(c.view.token);route=static_cast<int>(c.view.route);generation=static_cast<int>(c.view.token.generation);challenge=challengeStates[i];if(manual_candidate_available(c))for(auto& r:records)if(r.eligible&&r.slot>=0&&!r.present&&layout_compatible(r.route,r.layout,c.view.route,c.view.layout))mask|=1u<<r.slot;}
  const int values[]={token,route,mask,generation,challenge};for(unsigned j=0;j<5;++j)candidateValues[i*5+j]=values[j];}
 if(!candidatePublicationValid||candidatePublicationBridge!=st||candidateValues!=publishedCandidates){
  for(unsigned i=0;i<capacity;++i){const auto& keys=candidate_keys[i];const std::uint32_t keyFields[]={keys.token,keys.route,keys.compatible_mask,keys.generation,keys.challenge};for(unsigned j=0;j<5;++j)if(!set(st,keyFields[j],candidateValues[i*5+j]))return;}
  publishedCandidates=candidateValues;candidatePublicationBridge=st;candidatePublicationValid=true;
 }
 std::uint32_t blocked=0;for(auto& r:records)if(r.slot>=0&&(r.prime||resume_blocking_actions(r.gate.blocked(),r.tiltThreshold)))blocked|=1u<<r.slot;set(st,field::claim_blocked_mask,blocked&visible);
 if(!bridgeReady||st==rejectedBridge)return;
 if(publicationDirty){if(!set(st,field::native_seq,++nativeSequence))return;publicationDirty=false;}
 if(bridgeStartupStage<6){log("bridge startup: first native publication complete");bridgeStartupStage=6;}
}

void __cdecl poll_hook(){if(GetCurrentThreadId()==inputThread)sdlSampled=false;originalPoll();if(installed&&!epochDepth)service();}
bool recovery_open_edge(bool down,bool foreground,bool ready,bool& held){
 const bool rising=down&&!held;held=down;return rising&&foreground&&ready;
}
void sample_recovery_hotkey(){
 const bool down=(recoveryKeyState(VK_F10)&0x8000)!=0;
 auto window=recoveryForegroundWindow();DWORD process=0;
 const bool foreground=window&&recoveryWindowProcess(window,&process)!=0&&process==GetCurrentProcessId();
 const bool ready=bridgeReady&&lastBridge&&lastBridge!=rejectedBridge&&runScript&&!epochDepth&&!serviceBusy;
 if(recovery_open_edge(down,foreground,ready,recoveryHotkeyHeld)){
  runScript(checksum("gcr_open"));log("manual recovery requested by foreground F10 press");
 }
}
bool install_runtime_hooks();
void __cdecl update_hook(){
 if(GetCurrentThreadId()==inputThread)sdlSampled=false;originalUpdate();if(failed)return;
 if(!installed){if(installAttempted)return;if(!*static_cast<unsigned char*>(address(0x26a885))||!*static_cast<unsigned char*>(address(0x26a886)))return;installAttempted=true;inputThread=GetCurrentThreadId();if(!install_runtime_hooks()){log("required hook group unavailable; forwarding only");return;}installed=true;records.reserve(32);adopt();sdl.addWatch(watch,nullptr);log("Back on Stage ready: %zu records",records.size());}
 if(GetCurrentThreadId()==inputThread){service();sample_recovery_hotkey();}
}

bool check_code(void* p,std::size_t rva,HMODULE image){
 // Compare on-disk bytes after applying the image's HIGHLOW relocations. Only
 // the first16 bytes are needed; MinHook decodes its full instruction prefix.
 const auto path=module_path(image);HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);if(file==INVALID_HANDLE_VALUE)return false;HANDLE map=CreateFileMappingW(file,nullptr,PAGE_READONLY,0,0,nullptr);if(!map){CloseHandle(file);return false;}auto disk=static_cast<unsigned char*>(MapViewOfFile(map,FILE_MAP_READ,0,0,0));if(!disk){CloseHandle(map);CloseHandle(file);return false;}
 auto nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(disk+reinterpret_cast<IMAGE_DOS_HEADER*>(disk)->e_lfanew);auto sec=IMAGE_FIRST_SECTION(nt);auto offset=[&](DWORD r)->DWORD{for(unsigned i=0;i<nt->FileHeader.NumberOfSections;++i)if(r>=sec[i].VirtualAddress&&r<sec[i].VirtualAddress+sec[i].Misc.VirtualSize)return sec[i].PointerToRawData+r-sec[i].VirtualAddress;return r;};
 std::array<unsigned char,20> bytes{};std::memcpy(bytes.data(),disk+offset(static_cast<DWORD>(rva)),bytes.size());
 auto delta=reinterpret_cast<std::uintptr_t>(image)-nt->OptionalHeader.ImageBase;auto reloc=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
 if(reloc.VirtualAddress&&delta){auto b=reinterpret_cast<IMAGE_BASE_RELOCATION*>(disk+offset(reloc.VirtualAddress));auto end=reinterpret_cast<unsigned char*>(b)+reloc.Size;while(reinterpret_cast<unsigned char*>(b)<end&&b->SizeOfBlock>=8){auto n=(b->SizeOfBlock-8)/2;auto entries=reinterpret_cast<WORD*>(b+1);for(unsigned i=0;i<n;++i)if((entries[i]>>12)==IMAGE_REL_BASED_HIGHLOW){auto atRva=b->VirtualAddress+(entries[i]&0xfff);if(atRva>=rva&&atRva+4<=rva+bytes.size())*reinterpret_cast<DWORD*>(bytes.data()+atRva-rva)+=static_cast<DWORD>(delta);}b=reinterpret_cast<IMAGE_BASE_RELOCATION*>(reinterpret_cast<unsigned char*>(b)+b->SizeOfBlock);}}
 bool ok=memory_readable(p,16)&&!std::memcmp(p,bytes.data(),16);UnmapViewOfFile(disk);CloseHandle(map);CloseHandle(file);if(!ok)log("unsupported in-memory target image=%ls rva=%zx",path.c_str(),rva);return ok;
}

bool install_runtime_hooks(){
 rawState=*static_cast<NativeState*>(address(0x19f8b8));rawCaps=*static_cast<NativeCaps*>(address(0x19f8bc));
 if(!rawState||!rawCaps||!sdl.bind(GetModuleHandleW(L"SDL2.dll")))return false;
 mappedDeviceName=reinterpret_cast<DeviceName>(GetProcAddress(GetModuleHandleW(L"SDL2.dll"),"SDL_GameControllerNameForIndex"));if(!mappedDeviceName)return false;
 if(!check_code(game_address(0x47c280),0x7c280,exe))return false;
 pauseFlag=static_cast<const volatile unsigned char*>(game_address(0xd4ebb4));
 if(!memory_readable(const_cast<const unsigned char*>(pauseFlag),1))return false;
 globalInteger=fn<GlobalInt>(0x8c360);getGlobal=fn<GetGlobal>(0x8c350);getInteger=fn<GetInt>(0x8cbf0);setInteger=fn<SetInt>(0x8ca90);setChecksum=fn<SetChecksum>(0x8caf0);setStructure=fn<SetStruct>(0x8cb20);
 findComponent=*static_cast<Component*>(address(0x19ff10));if(!findComponent)return false;
 runScript=fn<Run>(0x393b0);runParams=fn<RunParams>(0x39370);createStruct=fn<CreateStruct>(0x8c870);freeStruct=fn<FreeStruct>(0x8c8c0);initStruct=fn<Member>(0x8c910);inputPath=static_cast<char*>(address(0x26a9c0));
 std::vector<HookSpec> hooks;
 auto add=[&](std::size_t r,void* replacement,void** out){if(!check_code(address(r),r,de))return false;hooks.push_back({address(r),replacement,out});return true;};
#define HOOK(r,h,o) if(!add(r,reinterpret_cast<void*>(&h),reinterpret_cast<void**>(&o)))return false
 HOOK(0x69300,read_hook,originalRead);HOOK(0x68c50,native_read_hook,originalNativeRead);HOOK(0x70110,state_hook,originalState);HOOK(0x43360,poll_hook,originalPoll);
 HOOK(0x683d0,grab_hook,originalGrab);HOOK(0x680c0,defaults_hook,originalDefaults);HOOK(0x6fbf0,string_hook,originalString);
 HOOK(0x6a230,savekey_hook,originalSaveKey);HOOK(0x6a340,saveaxis_hook,originalSaveAxis);HOOK(0x6a7d0,type_hook,originalType);HOOK(0x6ebf0,pairfunc_hook,originalPairFunc);
#undef HOOK
 void* entries[]={game_address(0x445e10),game_address(0x43b670),game_address(0x474390),game_address(0x4709c0),address(0x666e0),address(0x76be0)};
 void* handlers[]={reinterpret_cast<void*>(&score0),reinterpret_cast<void*>(&score1),reinterpret_cast<void*>(&score2),reinterpret_cast<void*>(&score3),reinterpret_cast<void*>(&score4),reinterpret_cast<void*>(&score5)};
 const std::size_t nativeRvas[]={0x45e10,0x3b670,0x74390,0x709c0};
 for(unsigned i=0;i<6;++i){if(!check_code(entries[i],i<4?nativeRvas[i]:(i==4?0x666e0:0x76be0),i<4?exe:de))return false;hooks.push_back({entries[i],handlers[i],reinterpret_cast<void**>(&originalScores[i])});}
 struct ImportPatch {const char* name;void* replacement;void** slot=nullptr;void* before=nullptr;bool changed=false;};
 ImportPatch imports[]={
 {"SDL_GameControllerUpdate",reinterpret_cast<void*>(&shim_cupdate)},{"SDL_JoystickUpdate",reinterpret_cast<void*>(&shim_jupdate)},
 {"SDL_GameControllerGetAxis",reinterpret_cast<void*>(&shim_caxis)},{"SDL_GameControllerGetButton",reinterpret_cast<void*>(&shim_cbutton)},{"SDL_GameControllerGetJoystick",reinterpret_cast<void*>(&shim_cjoystick)},
 {"SDL_JoystickGetAxis",reinterpret_cast<void*>(&shim_jaxis)},{"SDL_JoystickGetButton",reinterpret_cast<void*>(&shim_jbutton)},{"SDL_JoystickGetHat",reinterpret_cast<void*>(&shim_jhat)},
 {"SDL_JoystickNumAxes",reinterpret_cast<void*>(&shim_axes)},{"SDL_JoystickNumButtons",reinterpret_cast<void*>(&shim_buttons)},{"SDL_JoystickNumHats",reinterpret_cast<void*>(&shim_hats)}};
 // Preflight every import before enabling the body group. Unknown existing
 // IAT interceptors are refused rather than silently bypassed.
 for(auto& p:imports){p.slot=find_import_slot(de,p.name);auto expected=reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"SDL2.dll"),p.name));if(!p.slot||!expected||*p.slot!=expected){log("unsupported import target %s",p.name);return false;}p.before=*p.slot;}
 if(!install_hooks(hooks))return false;
 for(auto& p:imports){void* old{};if(!swap_import_slot(p.slot,p.replacement,&old)){
   for(auto& undo:imports)if(undo.changed&&*undo.slot==undo.replacement){void* ignored{};swap_import_slot(undo.slot,undo.before,&ignored);}
   for(auto& h:hooks){MH_DisableHook(h.target);MH_RemoveHook(h.target);}
   log("import activation rolled back at %s",p.name);return false;
  }p.changed=true;}
 return true;
}
} // namespace

bool runtime_modules_ready() noexcept {return GetModuleHandleW(L"GHWTDE.dll")&&GetModuleHandleW(L"SDL2.dll");}
void start_runtime(HMODULE self) noexcept {
 try {
  selfModule=self;exe=GetModuleHandleW(nullptr);
  auto path=module_path(exe);auto name=path.substr(path.find_last_of(L"\\/")+1);
  if(_wcsicmp(name.c_str(),L"GHWT_Definitive.exe"))return;
  de=GetModuleHandleW(L"GHWTDE.dll");auto s=GetModuleHandleW(L"SDL2.dll");if(!de||!s){log("required loaded module absent: GHWTDE.dll=%p SDL2.dll=%p; forwarding only",de,s);return;}
  const auto root=directory(path);
  auto config=root+L"\\GHWTDEControllerRecovery.ini";
  options.enabled=GetPrivateProfileIntW(L"Recovery",L"Enabled",1,config.c_str())!=0;
  options.autoPause=GetPrivateProfileIntW(L"Recovery",L"AutoPauseOnDisconnect",1,config.c_str())!=0;
  options.diagnostics=GetPrivateProfileIntW(L"Recovery",L"DiagnosticLogging",1,config.c_str());
  if(!options.enabled){log("disabled by own config; forwarding only");return;}
  if(reinterpret_cast<std::uintptr_t>(exe)!=0x400000){log("unsupported executable address=%p expected=00400000; no game hooks installed",exe);return;}
  bool binaries=true;
  binaries=check_binary_pin(path,"ddb3cceafeeaae4084dad39894731829e451b7d0d5c1ec3b6594c9844d97a79a")&&binaries;
  binaries=check_binary_pin(module_path(de),"bbe9b29940fce311e3164d6ed4cc20eb28c11ff22b555f549448c4a6a5a82b84")&&binaries;
  binaries=check_binary_pin(module_path(s),"25003b5bb2bda0d5b558d357cd8eb6c96fa20d776b815950b46ff3444791d1cf")&&binaries;
  if(!binaries||!check_script_dependencies(root))return;
  for(auto& id:watchedIds)id=-1;
  if(!check_code(address(0x703c0),0x703c0,de)||MH_Initialize()!=MH_OK)return;
  if(!install_hooks({{address(0x703c0),reinterpret_cast<void*>(&update_hook),reinterpret_cast<void**>(&originalUpdate)}})){log("bootstrap interception failed");return;}
  log("Back on Stage " GCR_VERSION " modules self=%p de=%p exe=%p SDL=%p",selfModule,de,exe,s);
  log_modules();
  log("supported 1.4.3.5 bootstrap installed; awaiting game-thread input initialization");
 }catch(const std::exception& e){log("bootstrap exception: %s",e.what());}catch(...){log("bootstrap failed");}
}
}
