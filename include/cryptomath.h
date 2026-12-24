#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

using namespace std;

namespace CryptoMath {

constexpr int64_t maximumOperand = 1'000'000'000;

enum class Algorithm {
    Euclid,
    ModularInverse,
    ModularPower,
    EulerTotient
};

struct Input {
    Algorithm algorithm = Algorithm::Euclid;
    int64_t a = 0;
    int64_t b = 0;
    int64_t n = 0;
};

struct Solution {
    int64_t answer = 0;
    vector<string> steps;
};

struct AlgorithmInfo {
    string key;
    string label;
    string shortDescription;
};

const map<Algorithm, AlgorithmInfo> &algorithmCatalog();
string algorithmKey(Algorithm algorithm);
string algorithmLabel(Algorithm algorithm);
bool algorithmFromKey(const string &key, Algorithm &algorithm);

int64_t gcd(int64_t a, int64_t b);
bool validate(const Input &input, string &error);
bool solve(const Input &input, Solution &solution, string &error);

}
