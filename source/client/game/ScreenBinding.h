#pragma once
// The two game types ScreenController::bindString takes (unit 4d-3 of leaving LeviLamina): StringHash (the binding's
// name, hashed) and brstd::move_only_function (the game's own callable box). No SDK header: tests/layout_check_late.h
// checks the size, alignment and the way each is passed against the pinned SDK of each version.
#include <cstddef>
#include <cstdint>
#include <new>
#include <string_view>
#include <type_traits>
#include <utility>

namespace MyClientGame::Ui {

// StringHash: a 32-bit FNV-1a of the name, compared by its value.
struct StringHash {
    std::uint32_t hash = 2166136261u;
    constexpr explicit StringHash(std::string_view name)
    {
        for (char c : name) {
            hash ^= static_cast<std::uint32_t>(c);   // as the game's: the char widened to its unsigned type
            hash *= 16777619u;
        }
    }
    friend constexpr bool operator==(const StringHash& a, const StringHash& b) { return a.hash == b.hash; }
};

// brstd::move_only_function<R(Xs...) const>: a pointer to its table (move, destroy, call; the same table
// client/game/PaperDoll.h calls the third entry of), then 56 bytes where a small callable is kept. Taken by value, so,
// as with the game's type, the function called destroys it; one not passed on is destroyed through its own table.
template <class Signature>
class MoveOnlyFunction;

template <class R, class... Xs>
class MoveOnlyFunction<R(Xs...) const> {
public:
    struct Storage;
    struct Table {
        void (*moveTo)(Storage& from, Storage& to) noexcept;
        void (*destroy)(Storage& self) noexcept;
        R (*invoke)(const Storage& self, Xs&&... args);
    };
    struct Storage {
        const Table* table;
        alignas(8) unsigned char target[56];
    };

    MoveOnlyFunction() noexcept : storage{} {}
    // Only a callable kept in place (as the game keeps one that fits and moves without throwing).
    template <class Fn>
        requires(!std::is_same_v<std::remove_cvref_t<Fn>, MoveOnlyFunction>)
    MoveOnlyFunction(Fn&& fn) : storage{}
    {
        using Kept = std::decay_t<Fn>;
        static_assert(sizeof(Kept) <= sizeof(Storage::target) && alignof(Kept) <= 8 &&
                      std::is_nothrow_move_constructible_v<Kept>);
        ::new (static_cast<void*>(storage.target)) Kept(std::forward<Fn>(fn));
        storage.table = &kTable<Kept>;
    }
    MoveOnlyFunction(MoveOnlyFunction&& other) noexcept : storage{}
    {
        if (other.storage.table) {
            other.storage.table->moveTo(other.storage, storage);
            storage.table = std::exchange(other.storage.table, nullptr);
        }
    }
    MoveOnlyFunction(const MoveOnlyFunction&) = delete;
    MoveOnlyFunction& operator=(const MoveOnlyFunction&) = delete;
    MoveOnlyFunction& operator=(MoveOnlyFunction&&) = delete;
    ~MoveOnlyFunction()
    {
        if (storage.table) storage.table->destroy(storage);
    }

private:
    template <class Kept>
    static Kept& Target(const Storage& self)
    {
        return *std::launder(reinterpret_cast<Kept*>(const_cast<unsigned char*>(self.target)));
    }
    template <class Kept>
    static constexpr Table kTable{
        [](Storage& from, Storage& to) noexcept {
            ::new (static_cast<void*>(to.target)) Kept(std::move(Target<Kept>(from)));
            Target<Kept>(from).~Kept();
        },
        [](Storage& self) noexcept { Target<Kept>(self).~Kept(); },
        [](const Storage& self, Xs&&... args) -> R { return static_cast<const Kept&>(Target<Kept>(self))(std::forward<Xs>(args)...); },
    };

    Storage storage;
};

}  // namespace MyClientGame::Ui
