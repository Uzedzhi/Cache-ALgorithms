#pragma once

#include <algorithm>
#include <cstddef>
#include <list>
#include <unordered_map>
#include <optional>
#include <vector>

#include "RealCacheBase.hpp"

template <typename KeyType, typename PageType>
struct SLfuEntry {
    std::size_t Frequency = 0;
    typename std::list<KeyType>::iterator PositionInFrequencyList;

    std::optional<PageType> Page = std::nullopt;
    std::size_t LastAccess = 0;
};

//   - Entries_         : ключ -> {частота, позиция в списке частоты};
//   - FrequencyToKeys_ : частота -> ключи с этой частотой, голова списка —
//                        самый свежий, хвост — самый давний (tie-break);
//   - MinFrequency_    : минимальная частота среди лежащих в кеше ключей,
//                        из её списка и берётся жертва.
template <typename KeyType, typename PageType>
class TLfuCache : public TRealCacheBase<KeyType, PageType, SLfuEntry<KeyType, PageType>> {
    using Base = TRealCacheBase<KeyType, PageType, SLfuEntry<KeyType, PageType>>;
    using typename Base::Eviction;
    using typename Base::TEntry;
    using TKeyList = typename std::list<KeyType>;

    static constexpr std::size_t AccessesPerSlotBeforeAging = 8;
    std::size_t AccessCount_ = 0;
    std::size_t LastAging_ = 0;
    std::size_t MinFrequency_ = 0;
    std::unordered_map<std::size_t, TKeyList> FrequencyToKeys_;
public:
    ECacheAlgorithm GetAlgorithm() const override { return ECacheAlgorithm::Lfu; }

    TLfuCache(std::size_t Capacity) : Base(Capacity) {}

    // Обращение к Key: при хите повышает частоту, при промахе вставляет
    // ключ (вытеснив наименее часто используемый, если кеш полон).
    template <typename F>  Eviction Insert(const KeyType& Key, F SlowGetPage) {
        ++AccessCount_;
        if ((AccessCount_ - LastAging_) / AccessesPerSlotBeforeAging >= this->Capacity_) {
            AgeFrequencies();
            LastAging_ = AccessCount_;
        }

        const auto FoundIt = this->Entries_.find(Key);
        if (FoundIt != this->Entries_.end()) { // hit
            IncrementFrequency(FoundIt);
            return {};
        }

        Eviction Result;
        if (this->Entries_.size() >= this->Capacity_) { // miss
            Result = EvictLeastFrequent();
        }

        AddNewKey(Key, SlowGetPage);
        return Result;
    }

private:
    static std::size_t AgedFrequency(std::size_t Frequency) {
        return std::max<std::size_t>(1, Frequency / 2);
    }

    void AgeFrequencies() {
        std::vector<TEntry*> ByAccess;
        ByAccess.reserve(this->Entries_.size());
        decltype(FrequencyToKeys_) AgedLists;

        for (auto& [Key, Entry] : this->Entries_) {
            ByAccess.push_back(&Entry);
            AgedLists.try_emplace(AgedFrequency(Entry.Frequency));
        }

        // После слияния групп частот порядок в каждой группе остаётся по давности.
        std::sort(ByAccess.begin(), ByAccess.end(), [](const TEntry* Left, const TEntry* Right) {
            return Left->LastAccess < Right->LastAccess;
        });

        for (TEntry* Entry : ByAccess) {
            const std::size_t NewFrequency = AgedFrequency(Entry->Frequency);
            auto& NewList = AgedLists.at(NewFrequency);
            auto& OldList = FrequencyToKeys_.at(Entry->Frequency);
            NewList.splice(NewList.begin(), OldList, Entry->PositionInFrequencyList);
            Entry->Frequency = NewFrequency;
        }

        FrequencyToKeys_.swap(AgedLists);
        MinFrequency_ = AgedFrequency(MinFrequency_);
    }

    void IncrementFrequency(typename Base::TMap::iterator FoundIt) {
        TEntry& Entry = FoundIt->second;
        const std::size_t OldFrequency = Entry.Frequency;

        TKeyList& NewList = FrequencyToKeys_[OldFrequency + 1];
        TKeyList& OldList = FrequencyToKeys_[OldFrequency];

        NewList.splice(NewList.begin(), OldList, Entry.PositionInFrequencyList);
        Entry.Frequency = OldFrequency + 1;
        Entry.LastAccess = AccessCount_;

        if (OldList.empty()) {
            FrequencyToKeys_.erase(OldFrequency);
            if (MinFrequency_ == OldFrequency) {
                MinFrequency_ = OldFrequency + 1;
            }
        }
    }

    Eviction EvictLeastFrequent() {
        const auto MinListIt = FrequencyToKeys_.find(MinFrequency_);

        TKeyList& VictimList = MinListIt->second;
        Eviction Result = this->ExtractEviction(VictimList.back());

        VictimList.pop_back();
        if (VictimList.empty()) {
            FrequencyToKeys_.erase(MinListIt);
        }
        this->Entries_.erase(Result.EvictedKey);
        return Result;
    }

    template <typename F> void AddNewKey(const KeyType& Key, F SlowGetPage) {
        TKeyList& FirstList = FrequencyToKeys_[1];
        FirstList.push_front(Key);
        this->Entries_[Key] = TEntry{1, FirstList.begin(), SlowGetPage(Key), AccessCount_};
        MinFrequency_ = 1;

    }
};
