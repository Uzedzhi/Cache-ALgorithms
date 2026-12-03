#pragma once

#include <optional>

template <typename KeyType, typename PageType = KeyType>
struct SCacheEviction {
    bool WasEvicted = false;
    KeyType EvictedKey{};
    std::optional<PageType> EvictedPage = std::nullopt;
};
