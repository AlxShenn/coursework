#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace CryptoMath {

constexpr std::int64_t maximumOperand = 1'000'000'000;

enum class Algorithm {
    Euclid,
    ModularInverse,
    ModularPower,
    EulerTotient
};

struct Input {
    Algorithm algorithm = Algorithm::Euclid;
    std::int64_t a = 0;
    std::int64_t b = 0;
    std::int64_t n = 0;
};

struct Solution {
    std::int64_t answer = 0;
    std::vector<std::string> steps;
};

struct AlgorithmInfo {
    std::string key;
    std::string label;
    std::string shortDescription;
};

const std::map<Algorithm, AlgorithmInfo> &algorithmCatalog();
std::string algorithmKey(Algorithm algorithm);
std::string algorithmLabel(Algorithm algorithm);
bool algorithmFromKey(const std::string &key, Algorithm &algorithm);

std::int64_t gcd(std::int64_t a, std::int64_t b);
bool validate(const Input &input, std::string &error);
bool solve(const Input &input, Solution &solution, std::string &error);

}
