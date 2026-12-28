// SPDX-License-Identifier: GPL-3.0-or-later
// The fixture build links the real ASI entry to fake runtime/platform services.
// The executable loads only our own DLLs in isolated child processes, never a
// game DLL. Its renamed fixture images exercise the real duplicate classifier.
#include "gcr/platform.hpp"
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

#if defined(GCR_ASI_TEST_MODULE)
namespace {
volatile LONG runtimeCalls=0,readyCalls=0,modulesReady=1;
char lastLog[2048]{};
}
namespace gcr {
void log(const char* format,...) noexcept {
 va_list args;va_start(args,format);vsnprintf_s(lastLog,sizeof(lastLog),_TRUNCATE,format,args);va_end(args);
}
std::wstring module_path(HMODULE module) {
 std::wstring path(32768,L'\0');auto n=GetModuleFileNameW(module,path.data(),static_cast<DWORD>(path.size()));path.resize(n);
 // Simulate the supported host name, retaining the child's private directory.
 if(!module)path=directory(path)+L"\\GHWT_Definitive.exe";
 return path;
}
std::wstring directory(const std::wstring& path){const auto n=path.find_last_of(L"\\/");return n==path.npos?L"":path.substr(0,n);}
std::string sha256_file(const std::wstring& path) {
 // Hash primitives are covered by platform tests. These fake known digests
 // exercise the production legacy-hash branches with files we created.
 FILE* file=nullptr;if(_wfopen_s(&file,path.c_str(),L"rb")||!file)return {};
 char prefix[32]{};std::fread(prefix,1,sizeof(prefix)-1,file);std::fclose(file);
 if(!std::strcmp(prefix,"known-0.1.7"))return "680ba2606378840eebe219d625d4fd1a2aa114fe9834c697a08dfc47cd59d31e";
 if(!std::strcmp(prefix,"known-0.2.0"))return "22aec783e702254759bbcc335174e19ab6bc8a1c841163788990cc7f144ac160";
 return std::string(64,'0');
}
bool runtime_modules_ready() noexcept {InterlockedIncrement(&readyCalls);return InterlockedCompareExchange(&modulesReady,0,0)!=0;}
void start_runtime(HMODULE) noexcept {InterlockedIncrement(&runtimeCalls);}
}
extern "C" int __cdecl GcrAsiTestCalls(){return InterlockedCompareExchange(&runtimeCalls,0,0);}
extern "C" int __cdecl GcrAsiTestReadyCalls(){return InterlockedCompareExchange(&readyCalls,0,0);}
extern "C" void __cdecl GcrAsiTestSetReady(int ready){InterlockedExchange(&modulesReady,ready);}
extern "C" const char* __cdecl GcrAsiTestLog(){return lastLog;}
// Keep the identifiers of a rebuilt old proxy in this own fixture image.
// Returning literals preserves contiguous strings in optimized DLL builds.
extern "C" const void* __cdecl GcrAsiTestLegacyMarker(int wide){return wide?static_cast<const void*>(L"GHWTDEControllerRecovery.ini"):static_cast<const void*>("controller recovery ready:");}
#pragma comment(linker, "/EXPORT:GcrAsiTestCalls=_GcrAsiTestCalls")
#pragma comment(linker, "/EXPORT:GcrAsiTestReadyCalls=_GcrAsiTestReadyCalls")
#pragma comment(linker, "/EXPORT:GcrAsiTestSetReady=_GcrAsiTestSetReady")
#pragma comment(linker, "/EXPORT:GcrAsiTestLog=_GcrAsiTestLog")
#pragma comment(linker, "/EXPORT:GcrAsiTestLegacyMarker=_GcrAsiTestLegacyMarker")
#else
namespace {
namespace fs=std::filesystem;
void check(bool good,const char* message){if(!good)throw std::runtime_error(message);}
fs::path own_path(){std::wstring p(32768,L'\0');auto n=GetModuleFileNameW(nullptr,p.data(),static_cast<DWORD>(p.size()));check(n&&n<p.size(),"find test executable");p.resize(n);return p;}
template<class T>T entry(HMODULE module,const char* name){auto p=GetProcAddress(module,name);check(p!=nullptr,"required named export missing");return reinterpret_cast<T>(p);}
using Init=void(__cdecl*)();using Count=int(__cdecl*)();using SetReady=void(__cdecl*)(int);using LastLog=const char*(__cdecl*)();
template<class Predicate>void await(Predicate good){auto deadline=GetTickCount64()+3000;while(!good()&&GetTickCount64()<deadline)Sleep(1);check(good(),"own ASI fixture worker did not reach expected state");}
void write(const fs::path& path,const std::string& contents){std::ofstream out(path,std::ios::binary);out.write(contents.data(),contents.size());check(out.good(),"write own legacy fixture");}
std::string config_marker(){constexpr wchar_t name[]=L"GHWTDEControllerRecovery.ini";return {reinterpret_cast<const char*>(name),sizeof(name)-sizeof(wchar_t)};}
void child(const std::string& scenario,const fs::path& fixture,const fs::path& production) {
 const auto root=own_path().parent_path(),legacy=root/L"dinput8.dll";
 if(scenario=="production"){
  check(!GetModuleHandleW(L"GHWTDE.dll")&&!GetModuleHandleW(L"SDL2.dll"),"standalone child has no game modules");
  auto module=LoadLibraryW(production.c_str());check(module!=nullptr,"load own production ASI");
  auto init=entry<Init>(module,"InitializeASI");init();init();
  check(!GetModuleHandleW(L"GHWTDE.dll")&&!GetModuleHandleW(L"SDL2.dll"),"production ASI is inert outside the game and never loads game modules");
  FreeLibrary(module);check(GetModuleHandleW(production.c_str())==module,"production ASI remains pinned after its public initializer");return;
 }
 if(scenario=="known17")write(legacy,"known-0.1.7");
 else if(scenario=="known20")write(legacy,"known-0.2.0");
 else if(scenario=="rebuilt")fs::copy_file(fixture,legacy);
 else if(scenario=="compound")write(legacy,std::string(65520,'x')+config_marker()+"\nBack on Stage ready:");
 else if(scenario=="config-only")write(legacy,config_marker());
 else if(scenario=="ready-only")write(legacy,"controller recovery ready:");
 else if(scenario=="unrelated")write(legacy,"An unrelated proxy DLL must be left alone.");
 else if(scenario=="unreadable")write(legacy,"An unreadable file must be reported without changing it.");
 const auto original=fs::exists(legacy)?fs::file_size(legacy):0;
 HANDLE locked=INVALID_HANDLE_VALUE;
 if(scenario=="unreadable"){locked=CreateFileW(legacy.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);check(locked!=INVALID_HANDLE_VALUE,"lock own file for read-failure fixture");}
 auto module=LoadLibraryW(fixture.c_str());check(module!=nullptr,"load own ASI fixture");
 auto init=entry<Init>(module,"InitializeASI");auto calls=entry<Count>(module,"GcrAsiTestCalls");
 auto readyCalls=entry<Count>(module,"GcrAsiTestReadyCalls");auto setReady=entry<SetReady>(module,"GcrAsiTestSetReady");
 auto lastLog=entry<LastLog>(module,"GcrAsiTestLog");
 check(calls()==0&&readyCalls()==0,"DllMain must not initialize runtime or wait for modules");
 const bool refused=scenario=="known17"||scenario=="known20"||scenario=="rebuilt"||scenario=="compound"||scenario=="unreadable";
 if(scenario=="late")setReady(0);
 if(scenario=="basic"){
  std::array<std::thread,8> threads;
  for(auto& thread:threads)thread=std::thread([=]{for(unsigned i=0;i<16;++i)init();});
  for(auto& thread:threads)thread.join();
 }else{init();init();}
 if(refused){
  check(calls()==0&&readyCalls()==0,"legacy/refused file must prevent worker and runtime initialization");
  check(std::strstr(lastLog(),scenario=="unreadable"?"cannot inspect":"legacy Controller Recovery")!=nullptr,"refused legacy file must have an actionable diagnostic");
 }else{
  if(scenario=="late"){await([=]{return readyCalls()>0;});check(calls()==0,"entry must return before late module readiness rather than synchronously waiting");setReady(1);}
  await([=]{return calls()==1;});init();check(calls()==1,"InitializeASI must initialize runtime once");
  if(scenario=="duplicate"){
   const auto second=root/L"plugins"/L"A renamed second copy.asi";fs::copy_file(fixture,second);
   auto other=LoadLibraryW(second.c_str());check(other!=nullptr,"load renamed own second ASI");
   entry<Init>(other,"InitializeASI")();
   check(entry<Count>(other,"GcrAsiTestCalls")()==0&&entry<Count>(other,"GcrAsiTestReadyCalls")()==0,
         "process-lifetime gate must reject another image before starting its worker");
   check(std::strstr(entry<LastLog>(other,"GcrAsiTestLog")(),"another Back on Stage copy")!=nullptr,"duplicate copy must identify its refusal");
   FreeLibrary(other);
  }
 }
 if(locked!=INVALID_HANDLE_VALUE)CloseHandle(locked);
 if(fs::exists(legacy))check(fs::file_size(legacy)==original,"legacy detection must preserve every existing file");
 FreeLibrary(module);check(GetModuleHandleW(fixture.c_str())==module,"ASI must stay pinned for outstanding callbacks/worker after FreeLibrary");
}
void spawn(const fs::path& executable,const std::string& scenario,const fs::path& fixture,const fs::path& production) {
 std::wstring command=L"\""+executable.wstring()+L"\" --child "+std::wstring(scenario.begin(),scenario.end())+L" \""+fixture.wstring()+L"\" \""+production.wstring()+L"\"";
 STARTUPINFOW info{};info.cb=sizeof(info);PROCESS_INFORMATION process{};
 check(CreateProcessW(executable.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,executable.parent_path().c_str(),&info,&process)!=0,"start own isolated test child");
 CloseHandle(process.hThread);auto wait=WaitForSingleObject(process.hProcess,10000);
 if(wait!=WAIT_OBJECT_0){TerminateProcess(process.hProcess,99);WaitForSingleObject(process.hProcess,1000);CloseHandle(process.hProcess);throw std::runtime_error("own isolated ASI test child timed out");}
 DWORD code=1;GetExitCodeProcess(process.hProcess,&code);CloseHandle(process.hProcess);
 if(code)throw std::runtime_error("ASI scenario failed: "+scenario);
}
}
int wmain(int argc,wchar_t** argv){
 try{
  if(argc==5&&std::wstring_view(argv[1])==L"--child"){
   std::string scenario;for(wchar_t ch:std::wstring_view(argv[2])){check(ch<128,"scenario name must be ASCII");scenario.push_back(static_cast<char>(ch));}
   child(scenario,fs::absolute(argv[3]),fs::absolute(argv[4]));return 0;
  }
  check(argc==3,"usage: gcr_asi_tests <own production ASI> <own fixture DLL>");
  auto executable=own_path(),production=fs::absolute(argv[1]),fixture=fs::absolute(argv[2]);
  auto scratch=executable.parent_path()/(L"asi-offline-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
  for(const std::string scenario:{"basic","late","duplicate","known17","known20","rebuilt","compound","config-only","ready-only","unrelated","unreadable","production"}){
   auto root=scratch/fs::path(scenario);fs::create_directories(root/L"plugins");auto ownExe=root/L"gcr_asi_tests.exe",ownDll=root/L"plugins"/L"BackOnStage-fixture.asi";
   fs::copy_file(executable,ownExe);fs::copy_file(fixture,ownDll);spawn(ownExe,scenario,ownDll,production);
  }
  std::cout<<"ASI tests passed (12 isolated own-process scenarios; no game or real controllers)\n";return 0;
 }catch(const std::exception& error){std::cerr<<"ASI test failed: "<<error.what()<<'\n';return 1;}
}
#endif
