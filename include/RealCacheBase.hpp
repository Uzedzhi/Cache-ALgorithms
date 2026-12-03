#pragma once

#include <utility>

#include "CacheBase.hpp"
#include "CacheLevel.h"

template <typename KeyType, typename PageType, typename EntryType>
class TRealCacheBase : public TCacheBase<KeyType, PageType, EntryType> {
    public:
        explicit TRealCacheBase(std::size_t Capacity) : TCacheBase<KeyType, PageType, EntryType>(Capacity) {}

    protected:
        using Eviction = SCacheEviction<KeyType, PageType>;

        // Забираем данные; алгоритм сам обновляет списки и решает, удалить запись
        // целиком или сохранить её метаданные как призрачную запись.
        Eviction ExtractEviction(const KeyType& Key) {
            std::optional<PageType>& Page = this->Entries_.at(Key).Page;
            Eviction Result{true, Key, std::move(Page)};
            Page = std::nullopt;
            return Result;
        }
};
