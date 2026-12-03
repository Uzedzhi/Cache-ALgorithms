// maintest.cpp — Google Test для cache_sim.
//
// Сборка и запуск:
//   cmake -S . -B build && cmake --build build
//   build/maintest                     (или ctest --test-dir build)
//   build/maintest --gtest_filter='Lru.*'

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include <gtest/gtest.h>

#include "CacheTypes.h"
#include "InputReader.h"
#include "MultiLevelCache.h"

// ===================== хелперы =====================

// "Медленная" загрузка страницы: страницей служит сам ключ.
int SlowGetPage(const int& Key) {
    return Key;
}

// Прогоняет поток через кеш и считает попадания: Contains до Insert.
template <typename CacheType>
std::size_t CountHits(CacheType& Cache, const std::vector<int>& DataStream) {
    std::size_t Hits = 0;
    for (int Key : DataStream) {
        if (Cache.Contains(Key)) {
            ++Hits;
        }
        Cache.Insert(Key, SlowGetPage);
    }
    return Hits;
}

// Сколько ключей из диапазона [0, KeyRange) сейчас лежит в кеше.
template <typename CacheType>
std::size_t CountResident(const CacheType& Cache, int KeyRange) {
    std::size_t Count = 0;
    for (int Key = 0; Key < KeyRange; ++Key) {
        if (Cache.Contains(Key)) {
            ++Count;
        }
    }
    return Count;
}

std::vector<int> MakeRandomStream(std::size_t Length, int KeyRange, unsigned Seed) {
    std::mt19937 Generator(Seed);
    std::uniform_int_distribution<int> Distribution(0, KeyRange - 1);

    std::vector<int> DataStream(Length);
    for (int& Key : DataStream) {
        Key = Distribution(Generator);
    }
    return DataStream;
}

std::size_t CountIdealHits(std::size_t Capacity, const std::vector<int>& DataStream) {
    TCacheIdealHierarchy<int, int> Ideal(Capacity, DataStream);
    for (std::size_t Position = 0; Position < DataStream.size(); ++Position) {
        Ideal.FindInsert(DataStream[Position], Position, SlowGetPage);
    }
    return Ideal.HitCount_;
}

template <typename CacheType>
void CheckBasicContract(std::size_t Capacity, ECacheAlgorithm Algorithm) {
    SCOPED_TRACE("capacity = " + std::to_string(Capacity) + "cache = " + std::string(CacheAlgorithmToString(Algorithm)));

    CacheType Cache(Capacity);

    Cache.Insert(1, SlowGetPage);
    EXPECT_TRUE(Cache.Contains(1)) << "только что вставленный ключ должен быть в кеше";

    const SCacheEviction<int> Repeated = Cache.Insert(1, SlowGetPage);
    EXPECT_TRUE(Cache.Contains(1));
    EXPECT_FALSE(Repeated.WasEvicted) << "повторное обращение не должно ничего вытеснять";

    const int KeyRange = 50;
    for (int Key : MakeRandomStream(2000, KeyRange, 42)) {
        const SCacheEviction<int> Result = Cache.Insert(Key, SlowGetPage);
        ASSERT_LE(CountResident(Cache, KeyRange), Capacity) << "в кеше больше ключей, чем ёмкость";
        if (Result.WasEvicted && Result.EvictedKey != Key) {
            ASSERT_FALSE(Cache.Contains(Result.EvictedKey)) << "вытесненный ключ остался в кеше";
        }
    }
}

// Пишет Text во временный файл и возвращает путь к нему.
std::string WriteTempConfig(const std::string& Text) {
    const std::filesystem::path FilePath =
        std::filesystem::temp_directory_path() / "cache_sim_maintest_config.txt";
    std::ofstream File(FilePath);
    File << Text;
    return FilePath.string();
}

// ===================== конструкторы =====================

TEST(Constructor, TwoQRejectsTooSmallCapacity) {
    EXPECT_THROW((TTwoQCache<int, int>(0)), std::invalid_argument);
    EXPECT_THROW((TTwoQCache<int, int>(1)), std::invalid_argument);
    EXPECT_NO_THROW((TTwoQCache<int, int>(2)));
}

TEST(Constructor, LirsRejectsTooSmallCapacity) {
    EXPECT_THROW((TLirsCache<int, int>(0)), std::invalid_argument);
    EXPECT_THROW((TLirsCache<int, int>(1)), std::invalid_argument);
    EXPECT_NO_THROW((TLirsCache<int, int>(2)));
}

TEST(Constructor, HierarchyRejectsEmptyConfig) {
    EXPECT_THROW((TCacheRealHierarchy<int, int>({})), std::invalid_argument);
}

TEST(Constructor, HierarchyRejectsNonRealAlgorithms) {
    EXPECT_THROW((TCacheRealHierarchy<int, int>({{4, ECacheAlgorithm::Ideal}})), std::runtime_error);
    EXPECT_THROW((TCacheRealHierarchy<int, int>({{4, ECacheAlgorithm::Unknown}})), std::runtime_error);
}

TEST(Constructor, HierarchyBuildsAllAlgorithms) {
    EXPECT_NO_THROW((TCacheRealHierarchy<int, int>({{4, ECacheAlgorithm::Lru},
                                                    {4, ECacheAlgorithm::Lfu},
                                                    {4, ECacheAlgorithm::TwoQ},
                                                    {4, ECacheAlgorithm::Lirs}})));
}

// ===================== LRU =====================

TEST(Lru, BasicContract) {
    CheckBasicContract<TLruCache<int, int>>(2,  ECacheAlgorithm::Lru);
    CheckBasicContract<TLruCache<int, int>>(10, ECacheAlgorithm::Lru);
}

TEST(Lru, EvictsLeastRecentlyUsed) {
    TLruCache<int, int> Cache(2);
    Cache.Insert(1, SlowGetPage);
    Cache.Insert(2, SlowGetPage);
    Cache.Insert(1, SlowGetPage);

    const SCacheEviction<int> Result = Cache.Insert(3, SlowGetPage);
    EXPECT_TRUE(Result.WasEvicted);
    EXPECT_EQ(Result.EvictedKey, 2);
    EXPECT_TRUE(Cache.Contains(1));
    EXPECT_FALSE(Cache.Contains(2));
    EXPECT_TRUE(Cache.Contains(3));
}

TEST(Lru, HitCountOnKnownStream) {
    TLruCache<int, int> Cache(2);
    EXPECT_EQ(CountHits(Cache, {1, 2, 1, 3, 1, 2, 1}), 3u);
}

// ===================== LFU =====================

TEST(Lfu, BasicContract) {
    CheckBasicContract<TLfuCache<int, int>>(2 , ECacheAlgorithm::Lfu);
    CheckBasicContract<TLfuCache<int, int>>(10, ECacheAlgorithm::Lfu);
}

TEST(Lfu, EvictsLeastFrequentlyUsed) {
    TLfuCache<int, int> Cache(2);
    Cache.Insert(1, SlowGetPage);
    Cache.Insert(1, SlowGetPage);                      // частота 1 -> 2
    Cache.Insert(2, SlowGetPage);                      // частота 1

    const SCacheEviction<int> Result = Cache.Insert(3, SlowGetPage);
    EXPECT_TRUE(Result.WasEvicted);
    EXPECT_EQ(Result.EvictedKey, 2);
    EXPECT_TRUE(Cache.Contains(1));
}

TEST(Lfu, EqualFrequencyEvictsOldest) {
    TLfuCache<int, int> Cache(2);
    Cache.Insert(1, SlowGetPage);
    Cache.Insert(2, SlowGetPage);

    const SCacheEviction<int> Result = Cache.Insert(3, SlowGetPage);
    EXPECT_TRUE(Result.WasEvicted);
    EXPECT_EQ(Result.EvictedKey, 1);
}

TEST(Lfu, HitCountOnKnownStream) {
    TLfuCache<int, int> Cache(2);
    EXPECT_EQ(CountHits(Cache, {1, 3, 2, 5, 4, 3}), 0u);
}

TEST(Lfu, AdaptsWhenTheWorkingSetChanges) {
    TLfuCache<int, int> Cache(3);
    for (int i = 0; i < 24; ++i) {
        Cache.Insert(1, SlowGetPage);
        Cache.Insert(2, SlowGetPage);
    }
    for (int i = 0; i < 80; ++i) {
        Cache.Insert(3, SlowGetPage);
        Cache.Insert(4, SlowGetPage);
        Cache.Insert(5, SlowGetPage);
    }
    EXPECT_EQ(CountHits(Cache, {3, 4, 5, 3, 4, 5}), 6u);
}

TEST(Lfu, AgingBreaksNewFrequencyTiesByRecency) {
    TLfuCache<int, int> Cache(3);
    for (int i = 0; i < 3; ++i) Cache.Insert(1, SlowGetPage);
    for (int i = 0; i < 2; ++i) Cache.Insert(2, SlowGetPage);
    for (int i = 0; i < 18; ++i) Cache.Insert(3, SlowGetPage);

    // On access 24, frequencies 3 and 2 both become 1. Key 1 is older.
    const auto Result = Cache.Insert(4, SlowGetPage);
    ASSERT_TRUE(Result.WasEvicted);
    EXPECT_EQ(Result.EvictedKey, 1);
    EXPECT_TRUE(Cache.Contains(2));
}

// ===================== 2Q =====================

TEST(TwoQ, BasicContract) {
    CheckBasicContract<TTwoQCache<int, int>>(2 , ECacheAlgorithm::TwoQ);
    CheckBasicContract<TTwoQCache<int, int>>(10, ECacheAlgorithm::TwoQ);
}

TEST(TwoQ, FillsSharedCapacityBeforeEvicting) {
    TTwoQCache<int, int> Cache(8);
    for (int Key = 1; Key <= 8; ++Key) {
        EXPECT_FALSE(Cache.Insert(Key, SlowGetPage).WasEvicted) << Key;
    }
    for (int Key = 1; Key <= 8; ++Key) {
        EXPECT_TRUE(Cache.Contains(Key)) << Key;
    }

    EXPECT_FALSE(Cache.Insert(1, SlowGetPage).WasEvicted);
    const auto Result = Cache.Insert(9, SlowGetPage);
    ASSERT_TRUE(Result.WasEvicted);
    EXPECT_EQ(Result.EvictedKey, 1) << "Попадание не меняет порядок FIFO в A1in";
    EXPECT_EQ(Result.EvictedPage, 1);
}

TEST(TwoQ, KeyFromA1outIsNotResidentButPromotedOnRepeat) {
    TTwoQCache<int, int> Cache(4);
    for (int Key = 1; Key <= 5; ++Key) {
        Cache.Insert(Key, SlowGetPage);
    }
    EXPECT_FALSE(Cache.Contains(1));
    EXPECT_EQ(Cache.GetPage(1), nullptr);

    int Loads = 0;
    const auto Result = Cache.Insert(1, [&Loads](int Key) {
        ++Loads;
        return Key + 10;
    });
    ASSERT_TRUE(Result.WasEvicted);
    EXPECT_EQ(Result.EvictedKey, 2);
    EXPECT_EQ(Loads, 1);
    ASSERT_NE(Cache.GetPage(1), nullptr);
    EXPECT_EQ(*Cache.GetPage(1), 11);
}

TEST(TwoQ, EvictsLruFromAmWhenA1inIsAtItsThreshold) {
    TTwoQCache<int, int> Cache(4);
    for (int Key : {1, 2, 3, 4, 5, 1, 2, 3, 1}) {
        Cache.Insert(Key, SlowGetPage);
    }

    // A1in = {5}, Am in MRU order = {1, 3, 2}. K_in = 1.
    const auto Result = Cache.Insert(6, SlowGetPage);
    ASSERT_TRUE(Result.WasEvicted);
    EXPECT_EQ(Result.EvictedKey, 2);
    EXPECT_EQ(Result.EvictedPage, 2);
    EXPECT_TRUE(Cache.Contains(5));
    EXPECT_TRUE(Cache.Contains(1));

    // A victim from Am has no ghost record, so key 2 returns to A1in.
    ASSERT_EQ(Cache.Insert(2, SlowGetPage).EvictedKey, 5);
    EXPECT_EQ(Cache.Insert(7, SlowGetPage).EvictedKey, 6);
}

TEST(TwoQ, RepeatedKeyInA1inIsHit) {
    TTwoQCache<int, int> Cache(8);
    EXPECT_EQ(CountHits(Cache, {1, 1, 1}), 2u);
}

// ===================== LIRS =====================

TEST(Lirs, BasicContract) {
    CheckBasicContract<TLirsCache<int, int>>(2 , ECacheAlgorithm::Lirs);
    CheckBasicContract<TLirsCache<int, int>>(10, ECacheAlgorithm::Lirs);
}

TEST(Lirs, HitCountOnKnownStream) {
    TLirsCache<int, int> Cache(2);                          // 1 LIR-кадр + 1 HIR-кадр
    EXPECT_EQ(CountHits(Cache, {1, 2, 1, 2}), 2u);
}

// ===================== идеальный кеш =====================

TEST(Ideal, HitCountOnKnownStreams) {
    EXPECT_EQ(CountIdealHits(2, {1, 3, 2, 5, 4, 3}), 1u);
    EXPECT_EQ(CountIdealHits(2, {1, 2, 1, 3, 2, 1}), 3u);
    EXPECT_EQ(CountIdealHits(3, {1, 2, 3, 1, 2, 3}), 3u);
}

TEST(Ideal, DoesNotInsertKeyThatNeverRepeats) {
    const std::vector<int> DataStream = {1, 2, 1};
    TIdealCache<int, int> Cache(1, DataStream);

    Cache.Insert(1, 0, SlowGetPage);
    const SCacheEviction<int> Result = Cache.Insert(2, 1, SlowGetPage);   // 2 больше не встретится

    EXPECT_TRUE(Result.WasEvicted);
    EXPECT_EQ(Result.EvictedKey, 2);
    EXPECT_FALSE(Cache.Contains(2));
    EXPECT_TRUE(Cache.Contains(1));
}

TEST(Ideal, EvictsKeyUsedFarthestInFuture) {
    const std::vector<int> DataStream = {1, 2, 3, 2, 3, 1};
    TIdealCache<int, int> Cache(2, DataStream);

    Cache.Insert(1, 0, SlowGetPage);
    Cache.Insert(2, 1, SlowGetPage);
    const SCacheEviction<int> Result = Cache.Insert(3, 2, SlowGetPage);   // 1 нужен позже всех (позиция 5)

    EXPECT_TRUE(Result.WasEvicted);
    EXPECT_EQ(Result.EvictedKey, 1);
    EXPECT_TRUE(Cache.Contains(2));
}

// ===================== иерархия =====================

TEST(Hierarchy, EvictedKeyIsFoundOnSecondLevel) {
    TCacheRealHierarchy<int, int> Hierarchy({{1, ECacheAlgorithm::Lru}, {1, ECacheAlgorithm::Lru}});

    EXPECT_FALSE(Hierarchy.FindInsert(1, SlowGetPage));
    EXPECT_FALSE(Hierarchy.FindInsert(2, SlowGetPage));             // 1 уходит на уровень 2
    EXPECT_TRUE(Hierarchy.FindInsert(1, SlowGetPage));

    const std::vector<std::size_t> Expected = {0, 1};
    EXPECT_EQ(Hierarchy.GetHitCounts(), Expected);
}

TEST(Hierarchy, SumOfCapacities) {
    TCacheRealHierarchy<int, int> Hierarchy({{3, ECacheAlgorithm::Lru},
                                        {5, ECacheAlgorithm::Lfu},
                                        {10, ECacheAlgorithm::Lirs}});
    EXPECT_EQ(Hierarchy.GetSumCapacities(), 18u);
}

TEST(Hierarchy, HitOnFirstLevelIsCountedOnce) {
    TCacheRealHierarchy<int, int> Hierarchy({{2, ECacheAlgorithm::Lfu}, {2, ECacheAlgorithm::Lru}});

    Hierarchy.FindInsert(7, SlowGetPage);
    EXPECT_TRUE(Hierarchy.FindInsert(7, SlowGetPage));

    const std::vector<std::size_t> Expected = {1, 0};
    EXPECT_EQ(Hierarchy.GetHitCounts(), Expected);
}

// ===================== свойства на случайных данных =====================

TEST(Hierarchy, LoadsOnlyOnGlobalMissDuringEvictionAndPromotion) {
    TCacheRealHierarchy<int, std::string> Hierarchy({{3, Lru}, {3, Lru}, {3, Lru}});
    std::vector<int> Loaded;
    auto Loader = [&](int Key) {
        Loaded.push_back(Key);
        return "page:" + std::to_string(Key);
    };
    for (int Key : {1, 2, 3, 4}) EXPECT_FALSE(Hierarchy.FindInsert(Key, Loader));
    EXPECT_TRUE(Hierarchy.FindInsert(1, Loader)); // hit on L2, promotion to L1
    EXPECT_EQ(Loaded, (std::vector<int>{1, 2, 3, 4}));
    EXPECT_EQ(Hierarchy.GetHitCounts(), (std::vector<std::size_t>{0, 1, 0}));
}

TEST(Hierarchy, LoaderFailureDoesNotEvictResidentPages) {
    TCacheRealHierarchy<int, std::string> Hierarchy({{3, Lru}, {3, Lru}});
    auto Loader = [](int Key) { return std::to_string(Key); };
    for (int Key : {1, 2, 3}) Hierarchy.FindInsert(Key, Loader);
    auto FailingLoader = [](int) -> std::string { throw std::runtime_error("load failed"); };
    EXPECT_THROW(Hierarchy.FindInsert(4, FailingLoader), std::runtime_error);
    EXPECT_TRUE(Hierarchy.FindInsert(1, Loader));
    EXPECT_EQ(Hierarchy.GetHitCounts(), (std::vector<std::size_t>{1, 0}));
}

TEST(Hierarchy, AllAlgorithmCombinationsLoadOnceAndPreservePageContents) {
    const std::vector<ECacheAlgorithm> Algorithms = {Lru, Lfu, TwoQ, Lirs};
    for (auto First : Algorithms) for (auto Second : Algorithms) for (auto Third : Algorithms) {
        SCOPED_TRACE(std::string(CacheAlgorithmToString(First)) + "/" +
                     std::string(CacheAlgorithmToString(Second)) + "/" +
                     std::string(CacheAlgorithmToString(Third)));
        TCacheRealHierarchy<int, std::string> Hierarchy({{3, First}, {3, Second}, {3, Third}});
        std::unordered_map<int, std::string> LoadedPages;
        int Calls = 0;
        auto Loader = [&](int Key) {
            std::string Page = std::to_string(Key) + ":load:" + std::to_string(++Calls);
            LoadedPages[Key] = Page;
            return Page;
        };
        for (int Key : MakeRandomStream(500, 20, 52)) {
            const int Before = Calls;
            const bool Hit = Hierarchy.FindInsert(Key, Loader);
            ASSERT_EQ(Calls - Before, Hit ? 0 : 1);
            for (std::size_t Index = 0; Index < 3; ++Index) {
                // Read-only inspection of the copied level; do not mutate its iterators.
                const auto Level = Hierarchy.GetLevel(Index);
                std::visit([&](const auto& Cache) {
                    for (int K = 0; K < 20; ++K) {
                        if (const auto* Page = Cache.GetPage(K)) {
                            EXPECT_EQ(*Page, LoadedPages.at(K));
                        }
                    }
                }, Level);
            }
        }
    }
}

TEST(PageTransfer, MovingCachesPreservesPageStorage) {
    auto CheckMove = []<typename CacheType>(CacheType& Cache) {
        const auto* OriginalPage = Cache.GetPage(1);
        ASSERT_NE(OriginalPage, nullptr);
        CacheType Moved(std::move(Cache));
        ASSERT_EQ(Moved.GetPage(1), OriginalPage) << "move must transfer storage, not copy pages";
        Cache = std::move(Moved);
        ASSERT_EQ(Cache.GetPage(1), OriginalPage);
    };
    auto CheckReal = [&](auto Cache) {
        Cache.Insert(1, SlowGetPage);
        CheckMove(Cache);
        if (::testing::Test::HasFatalFailure()) return;
        Cache.Insert(1, SlowGetPage); // stored list iterators must remain valid
    };
    CheckReal(TLruCache<int, int>(3));
    CheckReal(TLfuCache<int, int>(3));
    CheckReal(TTwoQCache<int, int>(3));
    CheckReal(TLirsCache<int, int>(3));
    TIdealCache<int, int> Ideal(3, {1, 1});
    Ideal.Insert(1, 0, SlowGetPage);
    CheckMove(Ideal);
    Ideal.Insert(1, 1, SlowGetPage);
}

TEST(PageTransfer, EveryRealAlgorithmReturnsEvictedContentsAndHidesGhosts) {
    auto Check = []<typename CacheType>(CacheType Cache) {
        std::unordered_map<int, std::string> ResidentPages;
        int Calls = 0;
        auto Loader = [&](int Key) {
            return std::to_string(Key) + ":load:" + std::to_string(++Calls);
        };
        for (int Key : MakeRandomStream(3000, 260, 42)) {
            const bool Hit = Cache.Contains(Key);
            const int Before = Calls;
            const auto Result = Cache.Insert(Key, Loader);
            ASSERT_EQ(Calls - Before, Hit ? 0 : 1);
            if (Result.WasEvicted) {
                ASSERT_TRUE(Result.EvictedPage.has_value());
                ASSERT_EQ(*Result.EvictedPage, ResidentPages.at(Result.EvictedKey));
                ASSERT_EQ(Cache.GetPage(Result.EvictedKey), nullptr);
                ResidentPages.erase(Result.EvictedKey);
            } else {
                ASSERT_FALSE(Result.EvictedPage.has_value());
            }
            ASSERT_NE(Cache.GetPage(Key), nullptr);
            if (Hit) {
                ASSERT_EQ(*Cache.GetPage(Key), ResidentPages.at(Key));
            } else {
                ASSERT_EQ(*Cache.GetPage(Key), std::to_string(Key) + ":load:" + std::to_string(Calls));
                ResidentPages[Key] = *Cache.GetPage(Key);
            }
        }
    };
    for (std::size_t Capacity : {3u, 8u, 200u}) {
        Check(TLruCache<int, std::string>(Capacity));
        Check(TLfuCache<int, std::string>(Capacity));
        Check(TTwoQCache<int, std::string>(Capacity));
        Check(TLirsCache<int, std::string>(Capacity));
    }
}

// Идеальный кеш по определению не может проиграть ни одному алгоритму той же ёмкости.
TEST(Property, IdealIsNeverWorseThanRealAlgorithms) {
    for (unsigned Seed = 1; Seed <= 5; ++Seed) {
        for (std::size_t Capacity : {2u, 5u, 20u}) {
            SCOPED_TRACE("seed = " + std::to_string(Seed) +
                         ", capacity = " + std::to_string(Capacity));

            const std::vector<int> DataStream = MakeRandomStream(3000, 60, Seed);
            const std::size_t IdealHits = CountIdealHits(Capacity, DataStream);

            TLruCache<int, int>   Lru(Capacity);
            TLfuCache<int, int>   Lfu(Capacity);
            TTwoQCache<int, int>  TwoQ(Capacity);
            TLirsCache<int, int>  Lirs(Capacity);

            EXPECT_LE(CountHits(Lru,  DataStream), IdealHits) << "LRU";
            EXPECT_LE(CountHits(Lfu,  DataStream), IdealHits) << "LFU";
            EXPECT_LE(CountHits(TwoQ, DataStream), IdealHits) << "2Q";
            EXPECT_LE(CountHits(Lirs, DataStream), IdealHits) << "LIRS";
        }
    }
}

// ===================== разбор названий алгоритмов =====================

TEST(Parser, KnownNamesIgnoreCase) {
    EXPECT_EQ(ParseCacheAlgorithm("lru"),   ECacheAlgorithm::Lru);
    EXPECT_EQ(ParseCacheAlgorithm("LfU"),   ECacheAlgorithm::Lfu);
    EXPECT_EQ(ParseCacheAlgorithm("lirs"),  ECacheAlgorithm::Lirs);
    EXPECT_EQ(ParseCacheAlgorithm("2q"),    ECacheAlgorithm::TwoQ);
    EXPECT_EQ(ParseCacheAlgorithm("two-q"), ECacheAlgorithm::TwoQ);
}

TEST(Parser, UnknownNames) {
    EXPECT_EQ(ParseCacheAlgorithm(""),      ECacheAlgorithm::Unknown);
    EXPECT_EQ(ParseCacheAlgorithm("ARC"),   ECacheAlgorithm::Unknown);
    EXPECT_EQ(ParseCacheAlgorithm("LRU2"),  ECacheAlgorithm::Unknown);
}

TEST(Parser, NameRoundTrip) {
    for (ECacheAlgorithm Algorithm : {ECacheAlgorithm::Lru, ECacheAlgorithm::Lfu,
                                      ECacheAlgorithm::TwoQ, ECacheAlgorithm::Lirs}) {
        EXPECT_EQ(ParseCacheAlgorithm(CacheAlgorithmToString(Algorithm)), Algorithm);
    }
}

// ===================== входные данные =====================

TEST(InputReader, ReadsCapacitiesAndData) {
    std::vector<SCacheLevelConfig> LevelConfigs = {{0, ECacheAlgorithm::Lru},
                                                   {0, ECacheAlgorithm::Lfu}};
    std::istringstream Input("3 5\n4\n10 20 10 30");

    const std::vector<KeyType> DataStream = ReadDataAndCapacities(LevelConfigs, Input);

    EXPECT_EQ(LevelConfigs[0].Capacity, 3u);
    EXPECT_EQ(LevelConfigs[1].Capacity, 5u);
    EXPECT_EQ(DataStream, (std::vector<KeyType>{10, 20, 10, 30}));
}

TEST(InputReader, ReadsSingleLevelExample) {
    std::vector<SCacheLevelConfig> LevelConfigs = {{0, ECacheAlgorithm::Lfu}};
    std::istringstream Input("2 6 1 3 2 5 4 3");

    const std::vector<KeyType> DataStream = ReadDataAndCapacities(LevelConfigs, Input);

    EXPECT_EQ(LevelConfigs[0].Capacity, 2u);
    EXPECT_EQ(DataStream, (std::vector<KeyType>{1, 3, 2, 5, 4, 3}));
}

TEST(InputReader, Preserves64BitAddresses) {
    std::vector<SCacheLevelConfig> LevelConfigs = {{0, ECacheAlgorithm::Lru}};
    std::istringstream Input("3 6 1 4294967297 137422180332 1 4294967297 137422180332");
    const auto DataStream = ReadDataAndCapacities(LevelConfigs, Input);
    const std::vector<KeyType> Expected = {
        1, 4294967297ULL, 137422180332ULL, 1, 4294967297ULL, 137422180332ULL
    };
    ASSERT_EQ(DataStream.size(), Expected.size());
    for (std::size_t Index = 0; Index < Expected.size(); ++Index) {
        EXPECT_EQ(DataStream[Index], Expected[Index]);
    }
}

TEST(InputReader, ZeroElementsIsValid) {
    std::vector<SCacheLevelConfig> LevelConfigs = {{0, ECacheAlgorithm::Lru}};
    std::istringstream Input("4 0");
    EXPECT_TRUE(ReadDataAndCapacities(LevelConfigs, Input).empty());
}

TEST(InputReader, BadInputThrows) {
    std::vector<SCacheLevelConfig> LevelConfigs = {{0, ECacheAlgorithm::Lru},
                                                   {0, ECacheAlgorithm::Lru}};

    std::istringstream Empty("");
    EXPECT_THROW(ReadDataAndCapacities(LevelConfigs, Empty), std::runtime_error);

    std::istringstream MissingCapacity("4");
    EXPECT_THROW(ReadDataAndCapacities(LevelConfigs, MissingCapacity), std::runtime_error);

    std::istringstream NotEnoughData("4 4 5 1 2 3");
    EXPECT_THROW(ReadDataAndCapacities(LevelConfigs, NotEnoughData), std::runtime_error);

    std::istringstream NotANumber("4 4 3 1 x 2");
    EXPECT_THROW(ReadDataAndCapacities(LevelConfigs, NotANumber), std::runtime_error);
}

// ===================== конфиг-файл =====================

TEST(ConfigReader, ReadsValidConfig) {
    const std::vector<SCacheLevelConfig> LevelConfigs =
        ReadCacheConfig(WriteTempConfig("3\nLRU\n2Q\nlirs\n"));

    ASSERT_EQ(LevelConfigs.size(), 3u);
    EXPECT_EQ(LevelConfigs[0].Algorithm, ECacheAlgorithm::Lru);
    EXPECT_EQ(LevelConfigs[1].Algorithm, ECacheAlgorithm::TwoQ);
    EXPECT_EQ(LevelConfigs[2].Algorithm, ECacheAlgorithm::Lirs);
}

TEST(ConfigReader, BadConfigThrows) {
    EXPECT_THROW(ReadCacheConfig(WriteTempConfig("0\n")),        std::runtime_error);
    EXPECT_THROW(ReadCacheConfig(WriteTempConfig("")),           std::runtime_error);
    EXPECT_THROW(ReadCacheConfig(WriteTempConfig("2\nLRU\n")),   std::runtime_error);
    EXPECT_THROW(ReadCacheConfig(WriteTempConfig("1\nARC\n")),   std::invalid_argument);
    EXPECT_THROW(ReadCacheConfig("/nonexistent/cache_sim.cfg"), std::runtime_error);
}
