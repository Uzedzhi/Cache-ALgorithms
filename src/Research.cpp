#include <cstddef>
#include <fstream>
#include <numeric>
#include <stdexcept>
#include <vector>
#include <array>
#include <iostream>
#include <map>
#include <string>

#include "../include/CacheTypes.h"
#include "../include/MultiLevelCache.h"

using PageType = KeyType;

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

constexpr std::array<ECacheAlgorithm, 4> Algorithms{
    ECacheAlgorithm::Lru, ECacheAlgorithm::Lfu,
    ECacheAlgorithm::TwoQ, ECacheAlgorithm::Lirs
};
constexpr std::size_t NumOfAlgorithms = Algorithms.size();
constexpr std::array<std::size_t, 3> TotalCapacities{24, 48, 96};
constexpr std::size_t BaseCapacity = 24;

struct SCapacityProfile {
    unsigned int NumOfLevels;
    std::array<std::size_t, 3> Capacities;
};

// Profiles use a total capacity of 24; scale them for each budget.
// Capacities are ordered from the first level to the last level.
constexpr std::array<SCapacityProfile, 12> CapacityProfiles{{
    {1, {24}},
    {2, {12, 12}},
    {2, {6, 18}},
    {2, {18, 6}},
    {2, {2, 22}},
    {2, {22, 2}},
    {3, {8, 8, 8}},
    {3, {4, 8, 12}},
    {3, {12, 8, 4}},
    {3, {2, 4, 18}},
    {3, {18, 4, 2}},
    {3, {4, 16, 4}}
}};

constexpr std::size_t TestsPerBudget = [] {
    std::size_t Count = 0;
    for (const SCapacityProfile& Profile : CapacityProfiles) {
        Count += myPow(NumOfAlgorithms, Profile.NumOfLevels);
    }
    return Count;
}();
constexpr std::size_t NumOfTests = TotalCapacities.size() * TestsPerBudget;

// simulation of ideal cache with given total capacity
// ---------------------------------------------------
std::size_t SimulateIdeal(std::size_t TotalCapacity, const std::vector<KeyType>& DataStream) {
    TCacheIdealHierarchy<KeyType, PageType> IdealHierarchy(TotalCapacity, DataStream);

    for (std::size_t i = 0; i < DataStream.size(); ++i) {
        const KeyType Key = DataStream[i];

        IdealHierarchy.FindInsert(Key, i, SlowGetPage<KeyType, PageType>);
    }
    return IdealHierarchy.HitCount_;
}

TCacheRealHierarchy<KeyType, PageType> SimulateReal(const std::vector<SCacheLevelConfig> &LevelConfigs,
                                                    const std::vector<KeyType>& DataStream) {
    TCacheRealHierarchy<KeyType, PageType> RealHierarchy{LevelConfigs};
    for (std::size_t j = 0; j < DataStream.size(); ++j) {
        const KeyType Key = DataStream[j];

        RealHierarchy.FindInsert(Key, SlowGetPage<KeyType, PageType>);
    }

    return RealHierarchy;
}

std::map<size_t, size_t> GetIdealHitsBySum(const std::vector<KeyType>& DataStream) {
    std::map<size_t, size_t> IdealHitsBySum;

    for (std::size_t Sum : TotalCapacities) {
        IdealHitsBySum[Sum] = SimulateIdeal(Sum, DataStream);
    }
    return IdealHitsBySum;
}

std::vector<SCacheLevelConfig> DecodeTestNum(size_t TestNum) {
    CHECK_EX(TestNum < NumOfTests, std::out_of_range,
             "DecodeTestNum: test number is out of range");

    const std::size_t Scale = TotalCapacities[TestNum / TestsPerBudget] / BaseCapacity;
    TestNum %= TestsPerBudget;

    for (const SCapacityProfile& Profile : CapacityProfiles) {
        const std::size_t NumOfCombinations = myPow(NumOfAlgorithms, Profile.NumOfLevels);
        if (TestNum >= NumOfCombinations) {
            TestNum -= NumOfCombinations;
            continue;
        }

        std::vector<SCacheLevelConfig> CurrentLevelConfig(Profile.NumOfLevels);
        for (std::size_t Level = Profile.NumOfLevels; Level > 0; --Level) {
            CurrentLevelConfig[Level - 1] = {
                Profile.Capacities[Level - 1] * Scale,
                Algorithms[TestNum % NumOfAlgorithms]
            };
            TestNum /= NumOfAlgorithms;
        }
        return CurrentLevelConfig;
    }

    throw std::out_of_range("DecodeTestNum: no matching capacity profile");
}

void PrintHeaders(std::ostream &Stream, const std::vector<std::string> &Files) {
    Stream << "Cache Hierarchy, Capacities, SumCapacities";
    for (const std::string &File : Files) {
        Stream << ", Percentage of Ideal Cache(" << File << ')';
    }
    Stream << '\n';
}

// Print the shared columns once, before the results for individual input files.
void PrintResultsToFile(std::ostream &Stream,
                        const std::vector<SCacheLevelConfig> &CurrentLevelConfig) {
    Stream << '\'';
    for (std::size_t Index = 0; Index < CurrentLevelConfig.size(); ++Index) {
        if (Index != 0) Stream << ' ';
        Stream << CacheAlgorithmToString(CurrentLevelConfig[Index].Algorithm);
    }
    Stream << "', '";

    std::size_t SumCapacities = 0;
    for (std::size_t Index = 0; Index < CurrentLevelConfig.size(); ++Index) {
        if (Index != 0) Stream << ' ';
        Stream << CurrentLevelConfig[Index].Capacity;
        SumCapacities += CurrentLevelConfig[Index].Capacity;
    }
    Stream << "', " << SumCapacities;
}

void PrintPercentageOfIdeal(std::ostream &Stream,
                            const TCacheRealHierarchy<KeyType, PageType> &Simulation,
                            const std::map<size_t, size_t> &IdealHitsBySum) {
    const auto &HitCounts = Simulation.GetHitCounts();
    const std::size_t TotalHits = std::accumulate(HitCounts.begin(), HitCounts.end(), std::size_t{0});

    const auto It = IdealHitsBySum.find(Simulation.GetSumCapacities());
    CHECK_EX(It != IdealHitsBySum.end(), std::runtime_error,
             "error: couldnt find key " + std::to_string(Simulation.GetSumCapacities()) + " in map");
    const double Percent = It->second == 0 ? 0.0 :
        100.0 * static_cast<double>(TotalHits) / static_cast<double>(It->second);
    Stream << ", " << Percent;
}


int main(int argc, char* argv[]) {
    std::vector<std::string> Files(argc <= 2 ? 3 : argc - 2);
    std::string OutFile{"out.txt"};
    if (argc <= 2) {
        Files[0] = "cycles_data.txt";
        Files[1] = "random_data.txt";
        Files[2] = "real_data.txt";
        if (argc == 2) OutFile = argv[1];
    } else {
        for (size_t i = 0; i < argc - 2; ++i) {
            Files[i] = argv[i + 1];
        }

        OutFile = argv[argc - 1];
    }

    std::cout << "Data will be reading from:\n";
    for (auto &file : Files)
        std::cout << " - <" << file << ">\n";
    std::cout << "and writing to <" << OutFile << ">\n";
    std::cout << "if you wish to change that run: " << argv[0] << " <data file> [<data file> ...] <output file>\n";

    // opening output file
    std::ofstream OutputFile(OutFile);
    CHECK_EX(OutputFile.is_open(), std::runtime_error,
             "Couldnt open file <" + OutFile + ">\n");
    PrintHeaders(OutputFile, Files);

    // ideal cache simulation: for every possible sum of capacities
    // ------------------------------------------------------------

    const size_t NumOfFiles = Files.size();
    std::vector<std::vector<KeyType>> DataStreams(NumOfFiles);
    std::vector<std::map<size_t, size_t>> IdealHitsBySum(NumOfFiles);
    for (size_t i = 0; i < NumOfFiles; ++i) {
        DataStreams[i] = ReadDataFromFile<KeyType>(Files[i]);
        IdealHitsBySum[i] = GetIdealHitsBySum(DataStreams[i]);
    }

    // testing
    for (size_t i = 0; i < NumOfTests; i++) {
        // creating config for this level, simulating it
        // and printing results to file
        // ---------------------------------------------
        std::vector<SCacheLevelConfig> CurrentLevelConfig = DecodeTestNum(i);

        // printing headers for first test
        // -------------------------------
        PrintResultsToFile(OutputFile, CurrentLevelConfig);

        for (size_t j = 0; j < NumOfFiles; ++j) {
            TCacheRealHierarchy<KeyType, PageType> Simulation = SimulateReal(CurrentLevelConfig, DataStreams[j]);

            PrintPercentageOfIdeal(OutputFile, Simulation, IdealHitsBySum[j]);
        }
        OutputFile << '\n';
    }

    OutputFile.close();
    return 0;
}
