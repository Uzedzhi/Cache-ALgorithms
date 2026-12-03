#pragma once

#include <algorithm>
#include <list>
#include <stdexcept>
#include <optional>
#include <utility>

#include "../MyCppLibs/sassert.h"
#include "RealCacheBase.hpp"

enum class ETwoQLocation { A1in, A1out, Am };
template <typename KeyType, typename PageType>
struct STwoQEntry {
    ETwoQLocation Location = ETwoQLocation::A1in;
    typename std::list<KeyType>::iterator Position;

    std::optional<PageType> Page = std::nullopt;
};
template <typename KeyType, typename PageType>
class TTwoQCache : public TRealCacheBase<KeyType, PageType, STwoQEntry<KeyType, PageType>> {
    using Base = TRealCacheBase<KeyType, PageType, STwoQEntry<KeyType, PageType>>;
    using typename Base::Eviction;
    using typename Base::TEntry;

    std::size_t A1inThreshold_  = 0;
    std::size_t A1outCapacity_  = 0;

    std::list<KeyType> A1inList_; //FIFO
    std::list<KeyType> A1outList_;
    std::list<KeyType> AmList_; //LRU
public:
    ECacheAlgorithm GetAlgorithm() const override { return ECacheAlgorithm::TwoQ; }

    explicit TTwoQCache(std::size_t Capacity) : Base(Capacity) {
        CHECK_EX(Capacity >= 2, std::invalid_argument,  "Ошибка создания 2Q кеша: "
                                                        "нельзя создать кеш с емкостью меньше 2");

        A1inThreshold_ = std::max<std::size_t>(1, Capacity / 4);
        A1outCapacity_ = Capacity / 2;
    }

    template <typename F> Eviction Insert(const KeyType& Key, F SlowGetPage) {
        const auto FoundIt = this->Entries_.find(Key);
        if (FoundIt == this->Entries_.end())
            return LoadNewPageIntoA1in(Key, SlowGetPage);

        const auto& Entry = FoundIt->second;
        switch(Entry.Location) {
            case ETwoQLocation::A1in:  return {}; // хит не меняет порядок FIFO
            case ETwoQLocation::Am:    MoveToFrontOfAm(Entry); return {};
            default:                   return ReloadPageAndPromoteToAm(Key, Entry, SlowGetPage);
        }
    }

private:
    void MoveToFrontOfAm(const TEntry& Entry) {
        AmList_.splice(AmList_.begin(), AmList_, Entry.Position);
    }

    template <typename F>
    Eviction LoadNewPageIntoA1in(const KeyType& Key, F& SlowGetPage) {
        KeyType RequestedKey = Key;
        PageType Page = SlowGetPage(RequestedKey);
        return InsertResidentPage(A1inList_, ETwoQLocation::A1in,
                                  std::move(RequestedKey), std::move(Page));
    }

    template <typename F>
    Eviction ReloadPageAndPromoteToAm(const KeyType& Key, const TEntry& HistoryEntry, F& SlowGetPage) {
        KeyType RequestedKey = Key;
        PageType Page = SlowGetPage(RequestedKey);
        // Убираем ключ из истории до того, как вытеснение добавит туда новую запись.
        A1outList_.erase(HistoryEntry.Position);
        return InsertResidentPage(AmList_, ETwoQLocation::Am,
                                  std::move(RequestedKey), std::move(Page));
    }

    Eviction InsertResidentPage(std::list<KeyType>& List, ETwoQLocation Location,
                                KeyType&& Key, PageType&& Page) {
        Eviction Result = ReclaimIfFull();
        List.push_front(std::move(Key));
        this->Entries_.insert_or_assign(List.front(), TEntry{Location, List.begin(), std::move(Page)});
        return Result;
    }

    Eviction ReclaimIfFull() {
        if (A1inList_.size() + AmList_.size() < this->Capacity_) {
            return {};
        }

        if (A1inList_.size() > A1inThreshold_) {
            return EvictFromA1in();
        }

        // Буфер полон, а A1in не превышает порог. Значит, Am не пуста.
        const KeyType& Victim = AmList_.back();
        Eviction Result = this->ExtractEviction(Victim);
        this->Entries_.erase(Victim);
        AmList_.pop_back();
        return Result;
    }

    Eviction EvictFromA1in() {
        const KeyType& Victim = A1inList_.back();
        auto& Entry = this->Entries_.at(Victim);
        Eviction Result = this->ExtractEviction(Victim);
        Entry.Location = ETwoQLocation::A1out;
        A1outList_.splice(A1outList_.begin(), A1inList_, Entry.Position);

        if (A1outList_.size() > A1outCapacity_) {
            this->Entries_.erase(A1outList_.back());
            A1outList_.pop_back();
        }
        return Result;
    }
};
