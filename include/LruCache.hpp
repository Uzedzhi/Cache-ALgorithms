#pragma once

#include <list>
#include <optional>

#include "RealCacheBase.hpp"

// Запись LRU: позиция в списке давности и данные страницы.
// Призрачных записей нет — всё, что лежит в таблице, резидентно.
template <typename KeyType, typename PageType>
struct SLruEntry {
    typename std::list<KeyType>::iterator Position;

    std::optional<PageType> Page = std::nullopt;
};

// Классическая реализация LRU на стандартных контейнерах:
// список хранит порядок использования (голова — самый свежий элемент),
// хеш-таблица базы даёт O(1) доступ к итератору элемента в списке.
template <typename KeyType, typename PageType>
class TLruCache : public TRealCacheBase<KeyType, PageType, SLruEntry<KeyType, PageType>> {
    using Base = TRealCacheBase<KeyType, PageType, SLruEntry<KeyType, PageType>>;
    using typename Base::Eviction;
    std::list<KeyType> RecencyList_;
public:
    explicit TLruCache(std::size_t Capacity) : Base(Capacity) {}


    ECacheAlgorithm GetAlgorithm() const override { return ECacheAlgorithm::Lru; }

    template <typename F>Eviction Insert(const KeyType& Key, F SlowGetPage) {
        Eviction Result{};
        const auto FoundIt = this->Entries_.find(Key);
        if (FoundIt != this->Entries_.end()) { // hit
            RecencyList_.splice(RecencyList_.begin(), RecencyList_, FoundIt->second.Position);
            return Result;
        }

        // miss
        if (RecencyList_.size() >= this->Capacity_) {
            const KeyType VictimKey = RecencyList_.back();
            Result = this->ExtractEviction(VictimKey);
            this->Entries_.erase(VictimKey);
            RecencyList_.pop_back();
        }

        PageType Page = SlowGetPage(Key);
        RecencyList_.emplace_front(Key);
        this->Entries_[Key] = SLruEntry<KeyType, PageType>{RecencyList_.begin(), Page};
        return Result;
    }
};
