#include <jni.h>
#include <link.h>
#include <cstring>
#include <cstdio>
#include <memory>
#include <atomic>
#include <mutex>
#include <chrono>
#include <deque>
#include <string>
#include <vector>
#include <iterator>
#include "pl/Gloss.h"
#include "BlockFaces.h"
#include "SelectionProjection.h"

namespace {
struct Range{uintptr_t begin,end,offset;bool exec;std::string name;};
std::vector<Range> maps(){
 std::vector<Range> result;FILE* f=fopen("/proc/self/maps","r");if(!f)return result;
 char line[2048],perm[5],name[1536];unsigned long a,b,offset;
 while(fgets(line,sizeof(line),f)){name[0]=0;if(sscanf(line,"%lx-%lx %4s %lx %*s %*s %1535[^\n]",&a,&b,perm,&offset,name)>=4 && perm[0]=='r')result.push_back({a,b,offset,perm[2]=='x',name});}fclose(f);return result;
}
const std::vector<Range>& cachedMaps(){
 thread_local auto last=std::chrono::steady_clock::time_point{};
 thread_local std::vector<Range> ranges;
 auto now=std::chrono::steady_clock::now();
 if(now-last>std::chrono::milliseconds(40)){ranges=maps();last=now;}
 return ranges;
}
}
namespace pladdr {
bool readable(const void* ptr,size_t length){
 uintptr_t a=reinterpret_cast<uintptr_t>(ptr)&0x00FFFFFFFFFFFFFFULL;if(!a||a+length<a)return false;
 const auto& ranges=cachedMaps();
 auto it=std::upper_bound(ranges.begin(),ranges.end(),a,[](uintptr_t n,const Range&r){return n<r.begin;});if(it==ranges.begin())return false;--it;return a>=it->begin&&a+length<=it->end;
}
uintptr_t base(){for(auto&r:maps())if(r.name.find("libminecraftpe.so")!=std::string::npos)return r.begin-r.offset;return 0;}
uintptr_t end(){uintptr_t e=0;for(auto&r:maps())if(r.name.find("libminecraftpe.so")!=std::string::npos)e=std::max(e,r.end);return e;}
bool inModule(const void*p){auto a=reinterpret_cast<uintptr_t>(p)&0x00FFFFFFFFFFFFFFULL;for(auto&r:cachedMaps())if(a>=r.begin&&a<r.end)return r.name.find("libminecraftpe.so")!=std::string::npos;return false;}
}

namespace {
struct BlockPos { int x,y,z; };
struct Vec3 { float x,y,z; };
using CreatePacketFunction = std::shared_ptr<void>(*)(int);
using BlockSourceIsSolidBlockingFunction = bool(*)(void*,const BlockPos*);
using GetBlock = const void*(*)(void*,const BlockPos*,int);
uintptr_t g_libraryBase;
GetBlock g_getBlock;
BlockSourceIsSolidBlockingFunction g_isSolidBlockingBlock;
std::atomic<void*> g_localPlayerPtr{};
std::mutex g_weMutex;
bool g_weHasPos1=false, g_weHasPos2=false;
BlockPos g_wePos1{},g_wePos2{};
constexpr int FILL_MAX_VOLUME=32768;
constexpr size_t ACTOR_STATE_VECTOR_OFFSET=0x230, BLOCK_TYPE_OFFSET=0x68,
    BLOCK_TYPE_NAME_INFO_OFFSET=0x88, NAME_INFO_FULL_NAME_OFFSET=0x48, HASHED_STRING_STR_OFFSET=8;
int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();
}
template <class T>
T ReadMem(const void* base, size_t offset) {
    return *reinterpret_cast<const T*>(
        reinterpret_cast<const uint8_t*>(base) + offset
    );
}
bool GetLocalPlayerPos(Vec3& outPos) {
    void* player = g_localPlayerPtr.load(std::memory_order_relaxed);
    if (!player || reinterpret_cast<uintptr_t>(player) < 0x1000)
        return false;

    uintptr_t svc = ReadMem<uintptr_t>(player, ACTOR_STATE_VECTOR_OFFSET);
    if (!svc || svc < 0x1000)
        return false;

    Vec3 pos = ReadMem<Vec3>(reinterpret_cast<const void*>(svc), 0);
    if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z))
        return false;

    outPos = pos;
    return true;
}
bool IsSolidAt(void* blockSource, const BlockPos& bp) {
    if (!blockSource || !g_isSolidBlockingBlock)
        return false;
    return g_isSolidBlockingBlock(blockSource, &bp);
}
const std::string* GetBlockFullName(const void* block) {
    if (!block || reinterpret_cast<uintptr_t>(block) < 0x1000)
        return nullptr;

    uintptr_t blockType = ReadMem<uintptr_t>(block, BLOCK_TYPE_OFFSET);
    if (!blockType || blockType < 0x1000)
        return nullptr;

    uintptr_t hashed = blockType + BLOCK_TYPE_NAME_INFO_OFFSET + NAME_INFO_FULL_NAME_OFFSET;
    if (!pladdr::readable(reinterpret_cast<void*>(hashed), 48)) return nullptr;
    const auto kind = *reinterpret_cast<const uint32_t*>(hashed + 32);
    std::string_view view;
    if (kind == 0) view = *reinterpret_cast<const std::string*>(hashed + HASHED_STRING_STR_OFFSET);
    else if (kind == 1) view = *reinterpret_cast<const std::string_view*>(hashed + HASHED_STRING_STR_OFFSET);
    else return nullptr;
    if (view.size() > 128 || (!view.empty() && !pladdr::readable(view.data(), view.size()))) return nullptr;
    thread_local std::string name;
    name.assign(view);
    return &name;
}
int64_t GetSelectionVolumeLocked() {
    if (!g_weHasPos1 || !g_weHasPos2)
        return 0;
    int64_t dx = static_cast<int64_t>(std::abs(g_wePos2.x - g_wePos1.x)) + 1;
    int64_t dy = static_cast<int64_t>(std::abs(g_wePos2.y - g_wePos1.y)) + 1;
    int64_t dz = static_cast<int64_t>(std::abs(g_wePos2.z - g_wePos1.z)) + 1;
    return dx * dy * dz;
}
bool GetSelectionBounds(BlockPos& outMin, BlockPos& outMax, int64_t& outVolume) {
    std::lock_guard<std::mutex> lock(g_weMutex);
    if (!g_weHasPos1 || !g_weHasPos2)
        return false;

    outMin = {
        std::min(g_wePos1.x, g_wePos2.x),
        std::min(g_wePos1.y, g_wePos2.y),
        std::min(g_wePos1.z, g_wePos2.z)
    };
    outMax = {
        std::max(g_wePos1.x, g_wePos2.x),
        std::max(g_wePos1.y, g_wePos2.y),
        std::max(g_wePos1.z, g_wePos2.z)
    };
    outVolume = GetSelectionVolumeLocked();
    return true;
}

void SetWePos(int index,const BlockPos& pos) {
    std::lock_guard lock(g_weMutex);
    if(index==1){g_wePos1=pos;g_weHasPos1=true;}
    else {g_wePos2=pos;g_weHasPos2=true;}
}
struct TrackedHook {
    GHook handle;
    void** original;
};
// Three tick/render hooks and four WorldEdit action hooks.
TrackedHook trackedHooks[7]{};
size_t trackedHookCount = 0;

void removeInstalledHooks() {
    while (trackedHookCount) {
        const TrackedHook& hook = trackedHooks[--trackedHookCount];
        if (hook.handle) GlossHookDelete(hook.handle);
        if (hook.original) *hook.original = nullptr;
    }
}

template<class T> bool installHook(uintptr_t offset,T handler,T& original) {
    GHook handle = GlossHook(reinterpret_cast<void*>(g_libraryBase+offset),
        reinterpret_cast<void*>(handler),reinterpret_cast<void**>(&original));
    if (!handle || !original) {
        if (handle) GlossHookDelete(handle);
        original = nullptr;
        return false;
    }
    if (trackedHookCount >= std::size(trackedHooks)) {
        GlossHookDelete(handle);
        original = nullptr;
        return false;
    }
    trackedHooks[trackedHookCount++] = {handle, reinterpret_cast<void**>(&original)};
    return true;
}
std::mutex hostMutex;
std::atomic<uint64_t> localId{};
uint64_t serverPlayerId{};
int64_t serverTime{};
using Tick=uintptr_t(*)(void*);
Tick localOriginal{}, serverOriginal{};
uint64_t playerId(void* player) {
    return reinterpret_cast<uint64_t(*)(void*)>(g_libraryBase+0xF58C50C)(player);
}
bool worldEditHost(void* player) {
    std::lock_guard lock(hostMutex);
    return serverTime>0 && NowMs()-serverTime<2000 && playerId(player)==serverPlayerId;
}
#include "WorldEditActions.inc"
#include "SelectionFrame.inc"
uintptr_t serverTick(void* player) {
    if (!serverOriginal) return 0;
    auto result=serverOriginal(player);
    if(player && we::on && g_localPlayerPtr.load()){
        auto id=playerId(player);
        std::lock_guard lock(hostMutex);
        if(id==localId.load()){serverPlayerId=id; serverTime=NowMs();}
    }
    return result;
}
uintptr_t localTick(void* player) {
    if (!localOriginal) return 0;
    auto result=localOriginal(player);
    if(player && (we::on || we::reset)) {
        g_localPlayerPtr=player;
        localId=playerId(player);
        we::tick(player);
    }
    return result;
}
void (*renderOriginal)(void*,void*,void*);
void render(void* renderer,void* context,void* arg) {
    if (!renderOriginal) return;
    renderOriginal(renderer,context,arg);
    if(!we::on)return;
    std::lock_guard lock(g_weMutex);
    if(g_weHasPos1 || g_weHasPos2)
        selectionframe::render(renderer,context,true,g_weHasPos1?g_wePos1:g_wePos2,g_weHasPos2?g_wePos2:g_wePos1);
}
// Minecraft 1.26.71 ARM64: fe42af0577971740c92ff18cd32978ef4287d824.
// Addresses and layouts ported from the local WorldEdit 1.26.71 project.
int locate(dl_phdr_info* info,size_t,void*) {
    if(!std::string_view(info->dlpi_name).ends_with("/libminecraftpe.so"))return 0;
    constexpr unsigned char id[]={0xfe,0x42,0xaf,0x05,0x77,0x97,0x17,0x40,0xc9,0x2f,0xf1,0x8c,0xd3,0x29,0x78,0xef,0x42,0x87,0xd8,0x24};
    for(int i=0;i<info->dlpi_phnum;i++) {
        const auto& ph=info->dlpi_phdr[i];
        if(ph.p_type!=PT_NOTE)continue;
        auto p=reinterpret_cast<const unsigned char*>(info->dlpi_addr+ph.p_vaddr);
        auto end=p+ph.p_memsz;
        while(end-p>=sizeof(Elf64_Nhdr)) {
            auto n=reinterpret_cast<const Elf64_Nhdr*>(p);p+=sizeof(*n);
            size_t names=(size_t(n->n_namesz)+3)&~size_t(3);
            size_t desc=(size_t(n->n_descsz)+3)&~size_t(3);
            if(names+desc>size_t(end-p))break;
            if(n->n_type==NT_GNU_BUILD_ID && n->n_namesz==4 && !memcmp(p,"GNU",4) &&
               n->n_descsz==sizeof(id) && !memcmp(p+names,id,sizeof(id)))g_libraryBase=info->dlpi_addr;
            p+=names+desc;
        }
    }
    return 1;
}
bool initialize() {
    dl_iterate_phdr(locate,nullptr);
    if(!g_libraryBase)return false;
    // Validate the complete profile before installing any hook.
    const std::pair<uintptr_t, const char*> checks[] = {
        {0xfcc5b6c, "\xff\x03\x01\xd1\xfd\x7b\x01\xa9\xf6\x57\x02\xa9\xf4\x4f\x03\xa9"},
        {0xad69980, "\xff\x83\x07\xd1\xee\xab\x00\xfd\xed\xb3\x15\x6d\xeb\xab\x16\x6d"},
        {0xf58c50c, "\xfd\x7b\xbf\xa9\xfd\x03\x00\x91\x09\x08\x40\xf9\xaa\x76\x97\x52"},
        {0xed02078, "\xff\xc3\x03\xd1\xfd\x7b\x0a\xa9\xf9\x5b\x00\xf9\xf8\x5f\x0c\xa9"},
        {0x10010420, "\xff\x43\x01\xd1\xfd\x7b\x02\xa9\xf5\x1b\x00\xf9\xf4\x4f\x04\xa9"},
        {0xc369670, "\x1f\xc0\x05\x71\x08\x01\x00\x54\xe9\x03\x00\x2a\xca\x0f\xfb\xb0"},
        {0xfcc7ea0, "\x09\x00\x40\xf9\x23\x08\x40\xb9\x28\x08\x40\x29\x24\xe1\x40\xf9"},
        {0xf9c2b40, "\xff\x83\x01\xd1\xfd\x7b\x01\xa9\xf9\x13\x00\xf9\xf8\x5f\x03\xa9"},
        {0xf9c6d88, "\x08\x20\x43\x39\x68\x01\x00\x34\xe8\x49\x02\x90\x08\x21\x7f\x39"},
        {0xf9c3d94, "\x08\x00\x40\xf9\x1f\x40\x00\xb9\xe4\x03\x1f\x2a\x05\x1d\x40\xf9"},
        {0xf9c6f30, "\x08\x20\x43\x39\x68\x01\x00\x34\xe8\x49\x02\x90\x08\x21\x7f\x39"},
    };
    for (auto [rva, expected] : checks) {
        auto address = reinterpret_cast<void*>(g_libraryBase + rva);
        if (!pladdr::readable(address, 16) || std::memcmp(address, expected, 16)) return false;
    }
    GlossInit(false);
    g_getBlock=reinterpret_cast<GetBlock>(g_libraryBase+0xFCC5B6C);
    const bool installed = installHook(0xA4F8D0C,localTick,localOriginal) &&
           installHook(0xED02078,serverTick,serverOriginal) &&
           installHook(0xAD69980,render,renderOriginal) && we::install();
    if (!installed) removeInstalledHooks();
    return installed;
}
}
#define WORLD_JNI(name) Java_com_origin_launcher_dialogs_WorldEdit_##name
extern "C" JNIEXPORT jboolean JNICALL WORLD_JNI(enable)(JNIEnv*,jclass,jboolean value) {
    static const bool ready=initialize();
    we::installed=ready;
    if(ready){we::reset=true;we::on=value;}
    return ready;
}
extern "C" JNIEXPORT void JNICALL WORLD_JNI(action)(JNIEnv*,jclass,jint action) {
    if(we::on && action>=1 && action<=3)we::request=action;
}
extern "C" JNIEXPORT jstring JNICALL WORLD_JNI(status)(JNIEnv* env,jclass) {
    auto text=we::status();
    return env->NewStringUTF(text.c_str());
}
extern "C" JNIEXPORT jint JNICALL WORLD_JNI(lines)(JNIEnv* env,jclass,jfloatArray array) {
    std::lock_guard lock(selectionframe::mutex);
    if(!we::on || NowMs()-selectionframe::stamp>250 || env->GetArrayLength(array)<48)return 0;
    env->SetFloatArrayRegion(array,0,selectionframe::count,selectionframe::lines.data());
    return selectionframe::count;
}
