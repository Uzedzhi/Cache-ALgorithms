#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <array>
#include <iostream>
#include <map>
#include <string>

#include "../include/CacheTypes.h"
#include "../include/MultiLevelCache.h"

using KeyType  = int;
using PageType = int;

template <typename KeyType, typename PageType>
PageType SlowGetPage(const KeyType &Key) {
    return Key;
}

constexpr int myPow(int base, unsigned int exp) {
    int result = 1;
    while (exp > 0) {
        if (exp % 2 == 1) {
            result *= base;
        }
        base *= base;
        exp /= 2;
    }
    return result;
}

template <typename KeyType>
std::vector<KeyType> ReadDataFromFile(const std::string FilePath) {
    std::ifstream File(FilePath);
    CHECK_EX(File.is_open(), std::runtime_error,
             "Couldnt open file <" + FilePath + ">, please check if it exists\n");

    std::vector<KeyType> DataStream;
    KeyType ReadValue = 0;
    while (File >> ReadValue) {
        DataStream.push_back(ReadValue);
    }
    File.close();

    return DataStream;
}

constexpr int NumOfLevels = 3;
constexpr int NumOfAlgorithms = ECacheAlgorithm::Ideal;
constexpr std::array<size_t, 3> Capacities{10, 20, 40};

// NumOfTests = <Tests per level> ** <Amount of Cache levels>
// ----------------------------------------------------------
constexpr int TestsPerLevel = Capacities.size() * NumOfAlgorithms;
constexpr int NumOfTests    = myPow(TestsPerLevel, NumOfLevels);

// simulation of ideal cache with given total capacity
// ---------------------------------------------------
std::size_t SimulateIdeal(std::size_t TotalCapacity, const std::vector<KeyType>& DataStream) {
    TCacheIdealHierarchy<KeyType, PageType> IdealHierarchy(TotalCapacity, DataStream);

    for (std::size_t i = 0; i < DataStream.size(); ++i) {
        int Key = DataStream[i];

        IdealHierarchy.FindInsert(Key, i, SlowGetPage<KeyType, PageType>);
    }
    return IdealHierarchy.HitCount_;
}

TCacheRealHierarchy<KeyType, PageType> SimulateReal(const std::vector<SCacheLevelConfig> &LevelConfigs,
                                                    const std::vector<KeyType>& DataStream) {
    TCacheRealHierarchy<KeyType, PageType> RealHierarchy{LevelConfigs};
    for (std::size_t j = 0; j < DataStream.size(); ++j) {
        int Key = DataStream[j];

        RealHierarchy.FindInsert(Key, SlowGetPage<KeyType, PageType>);
    }

    return RealHierarchy;
}

std::map<size_t, size_t> GetIdealHitsBySum(std::vector<KeyType> DataStream, std::vector<size_t> TempCapacities) {
    std::map<size_t, size_t> IdealHitsBySum;

    std::set<std::size_t> PossibleSums{0};
    for (int level = 0; level < NumOfLevels; ++level) {
        std::set<std::size_t> NextSums;
        for (std::size_t Sum : PossibleSums) {
            for (std::size_t Cap : Capacities) {
                NextSums.insert(Sum + Cap);
            }
        }
        PossibleSums = std::move(NextSums);
    }

    for (std::size_t Sum : PossibleSums) {
        IdealHitsBySum[Sum] = SimulateIdeal(Sum, DataStream);
    }
    return IdealHitsBySum;
}

std::vector<SCacheLevelConfig> DecodeTestNum(size_t TestNum) {
    std::vector<SCacheLevelConfig> CurrentLevelConfig(NumOfLevels);

    for (int level = NumOfLevels - 1; level >= 0; --level) {
        // getting test variant(unique test identifier which
        // corresponds to capacities and algorithms in a test)
        // ---------------------------------------------------
        size_t TestVariant = TestNum % TestsPerLevel;
        TestNum /= TestsPerLevel;

        size_t cap_idx  = TestVariant / NumOfAlgorithms;
        size_t algo_idx = TestVariant % NumOfAlgorithms;

        CurrentLevelConfig[level] = { Capacities[cap_idx], static_cast<ECacheAlgorithm>(algo_idx) };
    }

    return CurrentLevelConfig;
}

// printing results to file
// format: <levels>, <algorithms>, <capacities>, <hits>, <% of ideal hits>
// ------------------------------------------------------------------------
void PrintResultsToFile(std:: ofstream &OutputFile,
                        const TCacheRealHierarchy<KeyType, PageType> &RealHierarchy,
                        const std::vector<SCacheLevelConfig> &CurrentLevelConfig,
                        const std::map<size_t, size_t> &IdealHitsBySum) {
    const std::vector<std::size_t>& RealHits = RealHierarchy.GetHitCounts();

    std::size_t TotalHits = 0;
    for (std::size_t Hits : RealHits) {
        TotalHits += Hits;
    }

    auto it = IdealHitsBySum.find(RealHierarchy.GetSumCapacities());
    CHECK_EX(it != IdealHitsBySum.end(), std::runtime_error,
             "error: couldnt find key " + std::to_string(RealHierarchy.GetSumCapacities()) + " in map");
    const std::size_t IdealHits = it->second;
    const double Percent = (IdealHits == 0) ? 0.0 : 100.0 * static_cast<double>(TotalHits) / static_cast<double>(IdealHits);

    size_t NumOfLirs = 0;
    for (std::size_t Index = 0; Index < CurrentLevelConfig.size(); ++Index) {
        if (Index != 0) OutputFile << ' ';
        else OutputFile << '\'';
        OutputFile << CacheAlgorithmToString(CurrentLevelConfig[Index].Algorithm);
        if (CurrentLevelConfig[Index].Algorithm == ECacheAlgorithm::Lirs)
            NumOfLirs++;
    }
    OutputFile << "\', ";

    size_t SumCapacities = 0;
    for (std::size_t Index = 0; Index < CurrentLevelConfig.size(); ++Index) {
        if (Index != 0) OutputFile << ' ';
        else OutputFile << '\'';
        OutputFile << CurrentLevelConfig[Index].Capacity;
        SumCapacities += CurrentLevelConfig[Index].Capacity;
    }
    OutputFile << "\', " << SumCapacities << ", " << NumOfLirs << ", " << Percent;
}


int main(int argc, char* argv[]) {
    std::string DataFile1{"cycles_data.txt"};
    std::string DataFile2{"random_data.txt"};
    std::string OutFile{"out.txt"};
    if (argc != 4) {
        std::cout << "Data will be reading from <" << DataFile1
                  << "> and < " << DataFile2 << "> and writing to <" << OutFile << ">\n";
        std::cout << "if you wish to change that run: " << argv[0] << " <cycles data file> <random data file> <output file>\n";
    } else {
        DataFile1 = argv[1];
        DataFile2 = argv[2];
        OutFile  = argv[3];
    }

    // opening output file
    std::ofstream OutputFile(OutFile);
    CHECK_EX(OutputFile.is_open(), std::runtime_error,
             "Couldnt open file <" + OutFile + ">\n");
    OutputFile << "Cache Hierarchy, Capacities, SumCapacities, NumOfLirs, Percentage of Ideal Cache(Cycles), Percentage of Ideal Cache(Random)\n";

    // ideal cache simulation: for every possible sum of capacities
    // ------------------------------------------------------------
    const std::vector<KeyType> DataStream1   = ReadDataFromFile<KeyType>(DataFile1);
    const std::vector<KeyType> DataStream2   = ReadDataFromFile<KeyType>(DataFile2);
    std::map<size_t, size_t> IdealHitsBySum1 = GetIdealHitsBySum(DataStream1, {Capacities.begin(), Capacities.end()});
    std::map<size_t, size_t> IdealHitsBySum2 = GetIdealHitsBySum(DataStream2, {Capacities.begin(), Capacities.end()});

    // testing
    for (size_t i = 0; i < NumOfTests; i++) {
        // creating config for this level, simulating it
        // and printing results to file
        // ---------------------------------------------
        std::vector<SCacheLevelConfig> CurrentLevelConfig = DecodeTestNum(i);
        TCacheRealHierarchy<KeyType, PageType> RealHierarchy1 = SimulateReal(CurrentLevelConfig, DataStream1);
        TCacheRealHierarchy<KeyType, PageType> RealHierarchy2 = SimulateReal(CurrentLevelConfig, DataStream2);


        // printing headers for first file
        // -------------------------------
        PrintResultsToFile(OutputFile, RealHierarchy1,
                           CurrentLevelConfig, IdealHitsBySum1);

        // printing percentage from second file
        // ------------------------------------
        std::size_t TotalHits = 0;
        for (std::size_t Hits : RealHierarchy2.GetHitCounts()) {
            TotalHits += Hits;
        }

        auto it = IdealHitsBySum2.find(RealHierarchy2.GetSumCapacities());
        CHECK_EX(it != IdealHitsBySum2.end(), std::runtime_error,
                 "error: couldnt find key " + std::to_string(RealHierarchy2.GetSumCapacities()) + " in map");
        const double Percent = (it->second == 0) ? 0.0 : 100.0 * static_cast<double>(TotalHits) / static_cast<double>(it->second);

        OutputFile << ", " << Percent << "\n";
    }

    OutputFile.close();
    return 0;
}
