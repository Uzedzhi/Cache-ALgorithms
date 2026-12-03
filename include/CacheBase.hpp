#pragma once

#include <cstddef>
#include <unordered_map>

#include "CacheTypes.h"

template <typename KeyType, typename PageType, typename EntryType>
class TCacheBase {
    public:
        explicit TCacheBase(std::size_t Capacity) : Capacity_(Capacity) {}


        virtual ECacheAlgorithm GetAlgorithm() const = 0;
        
        const PageType* GetPage(const KeyType& Key) const {
            const auto It = Entries_.find(Key);
            if (It == Entries_.end() || !It->second.Page.has_value()) {
                return nullptr;
            }
            return &It->second.Page.value();
        }

        bool Contains(const KeyType& Key) const {
            return GetPage(Key) != nullptr;
        }

    protected:
        using TEntry = EntryType;
        using TMap = std::unordered_map<KeyType, TEntry>;

        TMap Entries_;
        std::size_t Capacity_;
};
