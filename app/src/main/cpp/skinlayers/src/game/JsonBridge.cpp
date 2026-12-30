#include "skinlayers/game/JsonBridge.hpp"

#include <cstring>
#include <dlfcn.h>

namespace skinlayers::game {
namespace {

template <typename Fn>
Fn pick(void* handle, const char* symbol, std::uintptr_t expected, std::string& error) {
    if (!handle) {
        error = "game module handle unavailable";
        return nullptr;
    }
    void* viaDlsym = dlsym(handle, symbol);
    if (!viaDlsym) {
        error = std::string("exported symbol not found: ") + symbol;
        return nullptr;
    }
    if (reinterpret_cast<std::uintptr_t>(viaDlsym) != expected) {
        error = std::string("exported symbol mismatch: ") + symbol;
        return nullptr;
    }
    return reinterpret_cast<Fn>(expected);
}

struct LibStr {
    const char* data;
    std::size_t size;
    bool isLong;
    void* heap;
};

LibStr decode(const void* p) {
    const auto* b = static_cast<const unsigned char*>(p);
    if (b[0] & 1u) {
        std::size_t size = 0;
        const char* data = nullptr;
        std::memcpy(&size, b + 8, sizeof size);
        std::memcpy(&data, b + 16, sizeof data);
        return {data, size, true, const_cast<char*>(data)};
    }
    return {reinterpret_cast<const char*>(b + 1), static_cast<std::size_t>(b[0] >> 1), false, nullptr};
}

} // namespace

std::string readGameString(const void* str, std::size_t maxLen) {
    if (!str) return {};
    const LibStr s = decode(str);
    if (!s.data || s.size > maxLen) return {};
    return std::string(s.data, s.size);
}

bool JsonBridge::init(const GameModule& mod, std::string& error) {
    mReady = false;
    error.clear();
    if (!mod.supported()) {
        error = "unsupported game build";
        return false;
    }
    const GameLayout& l = *mod.layout;
    // The launcher can load libminecraftpe.so by absolute path. Looking it up by
    // its bare SONAME can return null even though GameModule::detect found it.
    const char* path = mod.path.empty() ? "libminecraftpe.so" : mod.path.c_str();
    void* handle = dlopen(path, RTLD_NOW | RTLD_NOLOAD);
    if (!handle) {
        error = std::string("game module handle unavailable: ") + path;
        return false;
    }
    mValueCtor = pick<ValueCtorFn>(handle, "_ZN4Json5ValueC1ENS_9ValueTypeE", mod.addr(l.jsonValueCtorType), error);
    mValueDtor = pick<ValueDtorFn>(handle, "_ZN4Json5ValueD1Ev", mod.addr(l.jsonValueDtor), error);
    mToStyled = pick<ToStyledFn>(handle, "_ZNK4Json5Value14toStyledStringEv", mod.addr(l.jsonToStyledString), error);
    mReaderCtor = pick<ReaderCtorFn>(handle, "_ZN4Json6ReaderC1Ev", mod.addr(l.jsonReaderCtor), error);
    mReaderDtor = pick<ReaderDtorFn>(handle, "_ZN4Json6ReaderD1Ev", mod.addr(l.jsonReaderDtor), error);
    mReaderParse = pick<ReaderParseFn>(handle, "_ZN4Json6Reader5parseEPKcS2_RNS_5ValueEb",
                                       mod.addr(l.jsonReaderParseRange), error);
    dlclose(handle);
    mGameDeleteSlot = reinterpret_cast<const DeleteFn*>(mod.addr(l.gotOperatorDelete));
    mReady = error.empty() && mValueCtor && mValueDtor && mToStyled && mReaderCtor && mReaderDtor && mReaderParse &&
             mGameDeleteSlot && *mGameDeleteSlot;
    if (!mReady && error.empty()) error = "jsoncpp bridge incomplete";
    return mReady;
}

JsonBridge::Value::Value(const JsonBridge& b) : mBridge(b) { mBridge.mValueCtor(mStorage, 0 /* nullValue */); }

JsonBridge::Value::~Value() { mBridge.mValueDtor(mStorage); }

void JsonBridge::freeGameString(RawString& s) const {
    const LibStr d = decode(&s);
    if (d.isLong && d.heap) (*mGameDeleteSlot)(d.heap);
    std::memset(&s, 0, sizeof s);
}

std::optional<std::string> JsonBridge::toText(const void* gameValue) const {
    if (!mReady || !gameValue) return std::nullopt;
    RawString raw = mToStyled(gameValue);
    const LibStr d = decode(&raw);
    std::optional<std::string> out;
    if (d.data && d.size < (64u << 20)) out.emplace(d.data, d.size);
    freeGameString(raw);
    return out;
}

std::unique_ptr<JsonBridge::Value> JsonBridge::parse(std::string_view text) const {
    if (!mReady || text.empty()) return nullptr;
    std::unique_ptr<Value> value(new Value(*this));
    alignas(16) unsigned char reader[1024];
    mReaderCtor(reader);
    const bool ok = mReaderParse(reader, text.data(), text.data() + text.size(), value->mStorage, false);
    mReaderDtor(reader);
    if (!ok) return nullptr;
    return value;
}

} // namespace skinlayers::game
