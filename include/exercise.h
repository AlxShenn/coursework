#pragma once

#include "cryptomath.h"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

using ExerciseData = std::map<std::string, std::string>;

struct ExerciseSpec {
    std::string type;
    ExerciseData data;
};

struct ExerciseField {
    std::string key;
    std::string label;
    std::string defaultValue;
    std::string placeholder;
};

struct ExerciseCheck {
    bool valid = false;
    bool correct = false;
    std::string message;
};

class ExerciseStrategy {
public:
    virtual ~ExerciseStrategy() = default;
    virtual std::string id() const = 0;
    virtual std::string label() const = 0;
    virtual std::vector<ExerciseField> fields() const = 0;
    virtual bool buildData(const std::map<std::string, std::string> &values,
                           ExerciseData &data, std::string &error) const = 0;
    virtual bool validateData(const ExerciseData &data, std::string &error) const = 0;
    virtual std::string statement(const ExerciseData &data) const = 0;
    virtual ExerciseData generate(int difficulty, std::uint32_t seed) const = 0;
    virtual ExerciseCheck check(const ExerciseData &data, const std::string &answer) const = 0;
};

class ExerciseRegistry final {
public:
    static ExerciseRegistry &instance();

    bool registerStrategy(std::unique_ptr<ExerciseStrategy> strategy);
    const ExerciseStrategy *find(const std::string &id) const;
    std::vector<const ExerciseStrategy *> strategies() const;

private:
    ExerciseRegistry();
    std::map<std::string, std::unique_ptr<ExerciseStrategy>> mStrategies;
};
