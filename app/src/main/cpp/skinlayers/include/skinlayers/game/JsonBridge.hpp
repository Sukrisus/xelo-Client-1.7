#pragma once
// Bridge to the game's exported jsoncpp. Game-owned objects are always constructed and destroyed
// by game code; strings the game allocates are released through the game's own operator delete
// (its .got.plt slot), so no memory crosses allocators.

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "skinlayers/game/GameModule.hpp"

namespace skinlayers::game {

class JsonBridge {
public:
    bool init(const GameModule& mod, std::string& error);
    [[nodiscard]] bool ready() const noexcept { return mReady; }
    // Entry of Json::Reader::parse(char const*, char const*, Value&, bool) (dlsym-verified).
    [[nodiscard]] std::uintptr_t parseAddress() const noexcept { return reinterpret_cast<std::uintptr_t>(mReaderParse); }

    // Owned Json::Value living in mod memory, constructed/destroyed by the game.
    class Value {
    public:
        ~Value();
        Value(const Value&) = delete;
        Value& operator=(const Value&) = delete;
        [[nodiscard]] const void* get() const noexcept { return mStorage; }

    private:
        friend class JsonBridge;
        explicit Value(const JsonBridge& b);
        const JsonBridge& mBridge;
        alignas(16) unsigned char mStorage[64]{};
    };

    // Json::Value::toStyledString() copied into a mod-owned std::string.
    [[nodiscard]] std::optional<std::string> toText(const void* gameValue) const;
    // Parses text with the game's Json::Reader into a new Json::Value.
    [[nodiscard]] std::unique_ptr<Value> parse(std::string_view text) const;

private:
    struct RawString {  // libc++ (std::__ndk1) string representation, returned via x8
        std::uint64_t w[3];
    };
    using ValueCtorFn = void (*)(void* self, int type);
    using ValueDtorFn = void (*)(void* self);
    using ToStyledFn = RawString (*)(const void* self);
    using ReaderCtorFn = void (*)(void* self);
    using ReaderDtorFn = void (*)(void* self);
    using ReaderParseFn = bool (*)(void* self, const char* begin, const char* end, void* root, bool comments);
    using DeleteFn = void (*)(void*);

    void freeGameString(RawString& s) const;

    bool mReady = false;
    ValueCtorFn mValueCtor = nullptr;
    ValueDtorFn mValueDtor = nullptr;
    ToStyledFn mToStyled = nullptr;
    ReaderCtorFn mReaderCtor = nullptr;
    ReaderDtorFn mReaderDtor = nullptr;
    ReaderParseFn mReaderParse = nullptr;
    const DeleteFn* mGameDeleteSlot = nullptr;
};

// Copies a libc++ std::string stored in game memory (no ownership transfer).
std::string readGameString(const void* str, std::size_t maxLen = 4096);

} // namespace skinlayers::game
