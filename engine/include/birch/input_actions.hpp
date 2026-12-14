#pragma once
#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

namespace birch {
// The application supplies physical key codes and persists bindings.
// The registry owns a one-to-one map, including during a conflict swap.
template <class Key, std::size_t N> class InputActions {
  public:
    struct Action { std::string_view label; Key key; };
    using Map = std::array<Key, N>;

    constexpr explicit InputActions(std::array<Action, N> actions) : actions_(actions) { reset(); }
    constexpr void reset() {
        for (std::size_t i = 0; i < N; ++i)
            keys_[i] = actions_[i].key;
    }
    // Restore a complete map atomically. Loaders can impose device rules before this check.
    constexpr bool restore(const Map &keys) {
        for (std::size_t i = 0; i < N; ++i) {
            if (keys[i] == Key{})
                return false;
            for (std::size_t j = 0; j < i; ++j)
                if (keys[i] == keys[j])
                    return false;
        }
        keys_ = keys;
        return true;
    }
    constexpr std::optional<std::size_t> find(Key key) const {
        const auto it = std::find(keys_.begin(), keys_.end(), key);
        if (it == keys_.end())
            return {};
        return static_cast<std::size_t>(it - keys_.begin());
    }
    constexpr bool bind(std::size_t action, Key key, bool swap = false) {
        if (action >= N || key == Key{})
            return false;
        if (const auto other = find(key); other && *other != action) {
            if (!swap)
                return false;
            keys_[*other] = keys_[action];
        }
        keys_[action] = key;
        return true;
    }
    // Return the action's default code for edge events. Expose unused input
    // as-is for callers with other controls, except for retired default codes.
    constexpr Key translate(Key key) const {
        if (const auto action = find(key))
            return actions_[*action].key;
        for (const auto &action : actions_)
            if (action.key == key)
                return {};
        return key;
    }
    constexpr Key physical(Key original) const {
        for (std::size_t i = 0; i < N; ++i)
            if (actions_[i].key == original)
                return keys_[i];
        return original;
    }
    template <class Down> constexpr bool held(Key original, Down down) const {
        return down(physical(original));
    }
    constexpr const Map &keys() const { return keys_; }
    constexpr std::string_view label(std::size_t i) const { return actions_.at(i).label; }

  private:
    std::array<Action, N> actions_;
    Map keys_{};
};
} // namespace birch
