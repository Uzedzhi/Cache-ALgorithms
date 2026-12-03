#pragma once

#include <deque>
#include <iterator>
#include <limits>
#include <set>
#include <unordered_map>
#include <vector>
#include <optional>

#include "CacheBase.hpp"
#include "CacheLevel.h"

template <typename PageType> struct SIdealEntry {
    std::size_t NextUse = 0;
    std::optional<PageType> Page = std::nullopt;
};

template <typename KeyType, typename PageType>
class TIdealCache : public TCacheBase<KeyType, PageType, SIdealEntry<PageType>> {
    using Eviction = SCacheEviction<KeyType>;
    using TNextUseOrder = std::set<std::pair<std::size_t, KeyType>>;
    static constexpr std::size_t kNeverAgain = std::numeric_limits<std::size_t>::max();

    TNextUseOrder                                        OrderedByNextUse_;
    std::unordered_map<KeyType, std::deque<std::size_t>>    FutureOccurrences_;
public:
    ECacheAlgorithm GetAlgorithm() const override { return ECacheAlgorithm::Ideal; }

    TIdealCache(std::size_t Capacity, const std::vector<KeyType>& DataStream)
        : TCacheBase<KeyType, PageType, SIdealEntry<PageType>>(Capacity) {
        for (std::size_t Index = 0; Index < DataStream.size(); ++Index) {
            FutureOccurrences_[DataStream[Index]].push_back(Index);
        }
    }

    template <typename F> Eviction Insert(const KeyType& Key, std::size_t Position, F SlowGetPage) {
        const std::size_t NextUse = AdvanceAndGetNextUse(Key, Position);
        const auto FoundIt = this->Entries_.find(Key);
        if (FoundIt != this->Entries_.end()) { // hit
            UpdateNextUseOnHit(Key, FoundIt->second, NextUse);
            return {};
        }

        if (this->Entries_.size() < this->Capacity_) { // miss
            LoadPageIntoCache(Key, NextUse, SlowGetPage);
            return {};
        }

        // miss and eviction
        const auto FarthestIt = std::prev(OrderedByNextUse_.end());
        if (NextUse >= FarthestIt->first) {
            return Eviction{true, Key}; // skip insert
        }

        Eviction Result = EvictPage(FarthestIt);
        LoadPageIntoCache(Key, NextUse, SlowGetPage);
        return Result;
    }

private:
    std::size_t AdvanceAndGetNextUse(const KeyType& Key, std::size_t Position) {
        auto& FutureUses = FutureOccurrences_[Key];
        if (!FutureUses.empty() && FutureUses.front() <= Position) {
            FutureUses.pop_front();
        }
        if (FutureUses.empty()) {
            return kNeverAgain;
        }
        return FutureUses.front();
    }

    void UpdateNextUseOnHit(const KeyType& Key, SIdealEntry<PageType>& Entry, std::size_t NextUse) {
        OrderedByNextUse_.erase({Entry.NextUse, Key});
        OrderedByNextUse_.insert({NextUse, Key});
        Entry.NextUse = NextUse;
    }

    Eviction EvictPage(typename TNextUseOrder::const_iterator VictimIt) {
        const KeyType VictimKey = VictimIt->second;
        OrderedByNextUse_.erase(VictimIt);
        this->Entries_.erase(VictimKey);
        return Eviction{true, VictimKey};
    }

    template <typename F>
    void LoadPageIntoCache(const KeyType& Key, std::size_t NextUse, F& SlowGetPage) {
        this->Entries_[Key] = SIdealEntry<PageType>{NextUse, SlowGetPage(Key)};
        OrderedByNextUse_.insert({NextUse, Key});
    }
};
