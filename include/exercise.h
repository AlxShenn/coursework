#pragma once

#include "cryptomath.h"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace std;

using ExerciseData = map<string, string>;

struct ExerciseSpec {
    string type;
    ExerciseData data;
};

struct ExerciseField {
    string key;
    string label;
    string defaultValue;
    string placeholder;
};

struct ExerciseCheck {
    bool valid = false;
    bool correct = false;
    string message;
};

class ExerciseStrategy {
public:
    virtual ~ExerciseStrategy() = default;
    virtual string id() const = 0;
    virtual string label() const = 0;
    virtual vector<ExerciseField> fields() const = 0;
    virtual bool buildData(const map<string, string> &values,
                           ExerciseData &data, string &error) const = 0;
    virtual bool validateData(const ExerciseData &data, string &error) const = 0;
    virtual string statement(const ExerciseData &data) const = 0;
    virtual ExerciseData generate(int difficulty, uint32_t seed) const = 0;
    virtual ExerciseCheck check(const ExerciseData &data, const string &answer) const = 0;
};

class ExerciseRegistry {
public:
    static ExerciseRegistry &instance();

    bool registerStrategy(unique_ptr<ExerciseStrategy> strategy);
    const ExerciseStrategy *find(const string &id) const;
    vector<const ExerciseStrategy *> strategies() const;

private:
    ExerciseRegistry();
    map<string, unique_ptr<ExerciseStrategy>> mStrategies;
};
