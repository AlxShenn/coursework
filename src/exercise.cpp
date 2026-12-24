#include "exercise.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <exception>
#include <cstddef>
#include <cstdint>
#include <random>
#include <sstream>
#include <utility>

using namespace std;

namespace {

// Убираем пробелы по краям текстового поля ввода.
// Пишем подробно: так сразу видно, где обрезается начало, а где конец.
string trim(const string &text)
{
    size_t begin = 0;
    while (begin < text.size() && isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }

    size_t end = text.size();
    while (end > begin && isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }

    return text.substr(begin, end - begin);
}

// Разбираем целое число без ведущих пробелов и знака «+».
// Сначала сами проверяем вид строки, потом stoll преобразует её в число
// и сообщит об ошибке, если число не помещается в int64_t.
bool parseInteger(const string &text, int64_t &value)
{
    if (text.empty()) {
        return false;
    }

    size_t start = 0;
    if (text[start] == '-') {
        start = 1;
    }
    if (start == text.size()) {
        return false;
    }

    for (size_t i = start; i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9') {
            return false;
        }
    }

    try {
        value = stoll(text);
    } catch (const exception &) {
        return false;
    }
    return true;
}

bool readInteger(const ExerciseData &data, const string &key, int64_t &value)
{
    const auto found = data.find(key);
    return found != data.end() && parseInteger(found->second, value);
}

CryptoMath::Input inputFor(CryptoMath::Algorithm algorithm, const ExerciseData &data)
{
    CryptoMath::Input input;
    input.algorithm = algorithm;
    readInteger(data, "a", input.a);
    readInteger(data, "b", input.b);
    readInteger(data, "n", input.n);
    return input;
}

int randomBetween(mt19937 &generator, int minimum, int maximum)
{
    uniform_int_distribution<int> distribution(minimum, maximum);
    return distribution(generator);
}

class CryptoMathStrategy : public ExerciseStrategy {
public:
    explicit CryptoMathStrategy(CryptoMath::Algorithm algorithm)
        : mAlgorithm(algorithm)
    {
    }

    string id() const override
    {
        return CryptoMath::algorithmKey(mAlgorithm);
    }

    string label() const override
    {
        return CryptoMath::algorithmLabel(mAlgorithm);
    }

    vector<ExerciseField> fields() const override
    {
        switch (mAlgorithm) {
        case CryptoMath::Algorithm::Euclid:
            return {{"a", "Число A", "252", "Целое число"},
                    {"b", "Число B", "105", "Целое число"}};
        case CryptoMath::Algorithm::ModularInverse:
            return {{"a", "Число A", "17", "Целое число"},
                    {"n", "Модуль N", "3120", "Целое число"}};
        case CryptoMath::Algorithm::ModularPower:
            return {{"a", "Основание A", "4", "Целое число"},
                    {"b", "Показатель B", "13", "Целое число"},
                    {"n", "Модуль N", "497", "Целое число"}};
        case CryptoMath::Algorithm::EulerTotient:
            return {{"n", "Число N", "36", "Целое число"}};
        }
        return {};
    }

    bool buildData(const map<string, string> &values, ExerciseData &data,
                   string &error) const override
    {
        data.clear();
        for (const ExerciseField &field : fields()) {
            const auto found = values.find(field.key);
            if (found == values.end()) {
                error = "Не заполнено поле: " + field.label;
                return false;
            }
            data[field.key] = found->second;
        }
        return validateData(data, error);
    }

    bool validateData(const ExerciseData &data, string &error) const override
    {
        for (const ExerciseField &field : fields()) {
            int64_t value = 0;
            if (!readInteger(data, field.key, value)) {
                error = "Некорректное или отсутствующее поле: " + field.label;
                return false;
            }
        }
        string mathError;
        if (!CryptoMath::validate(inputFor(mAlgorithm, data), mathError)) {
            error = mathError;
            return false;
        }
        error.clear();
        return true;
    }

    string statement(const ExerciseData &data) const override
    {
        const CryptoMath::Input input = inputFor(mAlgorithm, data);
        switch (mAlgorithm) {
        case CryptoMath::Algorithm::Euclid:
            return "Вычислите НОД(" + to_string(input.a) + ", " +
                   to_string(input.b) + ").";
        case CryptoMath::Algorithm::ModularInverse:
            return "Найдите обратный элемент " + to_string(input.a) +
                   "⁻¹ mod " + to_string(input.n) + ".";
        case CryptoMath::Algorithm::ModularPower:
            return "Вычислите " + to_string(input.a) + "^" +
                   to_string(input.b) + " mod " + to_string(input.n) + ".";
        case CryptoMath::Algorithm::EulerTotient:
            return "Вычислите функцию Эйлера φ(" + to_string(input.n) + ").";
        }
        return {};
    }

    ExerciseData generate(int difficulty, uint32_t seed) const override
    {
        mt19937 generator(seed);
        const int level = clamp(difficulty, 1, 5);
        const size_t index = static_cast<size_t>(level - 1);
        ExerciseData data;

        switch (mAlgorithm) {
        case CryptoMath::Algorithm::Euclid: {
            static constexpr array<int, 5> maximumOperands = {
                50, 500, 5'000, 50'000, 1'000'000
            };
            const int maximum = maximumOperands[index];
            const int a = randomBetween(generator, 2, maximum);
            const int b = randomBetween(generator, 2, maximum);
            data = {{"a", to_string(a)}, {"b", to_string(b)}};
            break;
        }
        case CryptoMath::Algorithm::ModularInverse: {
            static constexpr array<int, 5> minimumModuli = {11, 51, 201, 1'001, 5'001};
            static constexpr array<int, 5> maximumModuli = {50, 200, 1'000, 5'000, 100'000};
            const int modulus = randomBetween(generator, minimumModuli[index], maximumModuli[index]);
            int value = randomBetween(generator, 1, modulus - 1);
            while (CryptoMath::gcd(value, modulus) != 1) {
                ++value;
                if (value == modulus) {
                    value = 1;
                }
            }
            data = {{"a", to_string(value)}, {"n", to_string(modulus)}};
            break;
        }
        case CryptoMath::Algorithm::ModularPower: {
            static constexpr array<int, 5> minimumModuli = {11, 31, 101, 501, 2'001};
            static constexpr array<int, 5> maximumModuli = {30, 100, 500, 2'000, 10'000};
            static constexpr array<int, 5> minimumExponents = {2, 9, 17, 33, 65};
            static constexpr array<int, 5> maximumExponents = {8, 16, 32, 64, 128};
            const int modulus = randomBetween(generator, minimumModuli[index], maximumModuli[index]);
            const int base = randomBetween(generator, 2, modulus - 1);
            const int exponent = randomBetween(generator, minimumExponents[index],
                                               maximumExponents[index]);
            data = {{"a", to_string(base)}, {"b", to_string(exponent)},
                    {"n", to_string(modulus)}};
            break;
        }
        case CryptoMath::Algorithm::EulerTotient: {
            static constexpr array<int, 25> primes = {
                2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41,
                43, 47, 53, 59, 61, 67, 71, 73, 79, 83, 89, 97
            };
            int candidateCount = 25;
            if (level == 2) {
                candidateCount = 8;
            } else if (level == 4) {
                candidateCount = 12;
            }
            vector<int> candidates(primes.begin(), primes.begin() + candidateCount);
            shuffle(candidates.begin(), candidates.end(), generator);
            int64_t n = candidates.front();
            if (level == 2 || level == 3) {
                n *= candidates[1];
            } else if (level == 4) {
                n *= candidates[1] * candidates[2];
            } else if (level == 5) {
                n *= candidates[0] * candidates[1] * candidates[2];
            }
            data = {{"n", to_string(n)}};
            break;
        }
        }
        return data;
    }

    ExerciseCheck check(const ExerciseData &data, const string &answer) const override
    {
        ExerciseCheck result;
        string error;
        if (!validateData(data, error)) {
            result.message = error;
            return result;
        }
        int64_t submitted = 0;
        if (!parseInteger(answer, submitted)) {
            result.message = "Введите целое число.";
            return result;
        }
        CryptoMath::Solution solution;
        string mathError;
        if (!CryptoMath::solve(inputFor(mAlgorithm, data), solution, mathError)) {
            result.message = mathError;
            return result;
        }
        result.valid = true;
        result.correct = submitted == solution.answer;
        result.message = result.correct ? "Верно." : "Ответ неверен.";
        return result;
    }

private:
    CryptoMath::Algorithm mAlgorithm;
};

bool parseCoefficients(const string &text, vector<int64_t> &coefficients)
{
    coefficients.clear();
    string token;
    stringstream input(text);
    while (getline(input, token, ',')) {
        int64_t value = 0;
        if (!parseInteger(trim(token), value) || value < 1 || value > 20) {
            return false;
        }
        coefficients.push_back(value);
    }
    return coefficients.size() >= 3 && coefficients.size() <= 8;
}

// Рекуррентное вычисление подходящих дробей p_k / q_k для [a0; a1, ..., ak].
// Дробь равна отношению накопленных числителя и знаменателя; сравнение
// ответа ниже делаем крест-накрест, чтобы не округлять результат.
bool evaluateContinuedFraction(const vector<int64_t> &coefficients,
                               int64_t &numerator, int64_t &denominator)
{
    int64_t previousNumerator = 1;
    int64_t currentNumerator = coefficients.front();
    int64_t previousDenominator = 0;
    int64_t currentDenominator = 1;
    for (size_t index = 1; index < coefficients.size(); ++index) {
        const int64_t nextNumerator = coefficients[index] * currentNumerator + previousNumerator;
        const int64_t nextDenominator = coefficients[index] * currentDenominator + previousDenominator;
        previousNumerator = currentNumerator;
        currentNumerator = nextNumerator;
        previousDenominator = currentDenominator;
        currentDenominator = nextDenominator;
    }
    numerator = currentNumerator;
    denominator = currentDenominator;
    return denominator > 0;
}

bool parseRational(const string &text, int64_t &numerator, int64_t &denominator)
{
    size_t slash = text.find('/');
    if (slash == string::npos) {
        // Ввели одно целое число, значит знаменатель равен единице.
        denominator = 1;
        if (!parseInteger(text, numerator)) {
            return false;
        }
    } else {
        string numeratorText = text.substr(0, slash);
        string denominatorText = text.substr(slash + 1);
        if (denominatorText.find('/') != string::npos) {
            return false;
        }
        if (!parseInteger(numeratorText, numerator) ||
            !parseInteger(denominatorText, denominator) || denominator == 0) {
            return false;
        }
    }
    if (numerator < -2'000'000'000 || numerator > 2'000'000'000 ||
        denominator < -2'000'000'000 || denominator > 2'000'000'000) {
        return false;
    }
    if (denominator < 0) {
        numerator = -numerator;
        denominator = -denominator;
    }
    int64_t absoluteNumerator = numerator;
    if (absoluteNumerator < 0) {
        absoluteNumerator = -absoluteNumerator;
    }
    const int64_t divisor = CryptoMath::gcd(absoluteNumerator, denominator);
    if (divisor > 0) {
        numerator /= divisor;
        denominator /= divisor;
    }
    return true;
}

class ContinuedFractionStrategy : public ExerciseStrategy {
public:
    string id() const override
    {
        return "continued_fraction";
    }

    string label() const override
    {
        return "Цепная дробь";
    }

    vector<ExerciseField> fields() const override
    {
        return {{"coefficients", "Коэффициенты a₀, a₁, …", "2, 3, 2, 4", "Например: 2, 3, 2, 4"}};
    }

    bool buildData(const map<string, string> &values, ExerciseData &data,
                   string &error) const override
    {
        const auto found = values.find("coefficients");
        if (found == values.end()) {
            error = "Введите коэффициенты цепной дроби.";
            return false;
        }
        data = {{"coefficients", found->second}};
        return validateData(data, error);
    }

    bool validateData(const ExerciseData &data, string &error) const override
    {
        const auto found = data.find("coefficients");
        vector<int64_t> coefficients;
        if (found == data.end() || !parseCoefficients(found->second, coefficients)) {
            error = "Нужно указать от 3 до 8 целых коэффициентов от 1 до 20 через запятую.";
            return false;
        }
        error.clear();
        return true;
    }

    string statement(const ExerciseData &data) const override
    {
        const auto found = data.find("coefficients");
        vector<int64_t> coefficients;
        if (found == data.end() || !parseCoefficients(found->second, coefficients)) {
            return "Вычислите значение цепной дроби.";
        }
        string result = "Вычислите [" + to_string(coefficients.front()) + "; ";
        for (size_t index = 1; index < coefficients.size(); ++index) {
            if (index > 1) {
                result += ", ";
            }
            result += to_string(coefficients[index]);
        }
        return result + "] и запишите несократимую дробь p/q.";
    }

    ExerciseData generate(int difficulty, uint32_t seed) const override
    {
        mt19937 generator(seed);
        const int level = clamp(difficulty, 1, 5);
        const int count = 3 + level;
        const int maximumCoefficient = 3 + level * 2;
        string coefficients =
            to_string(randomBetween(generator, 1, min(5, maximumCoefficient)));
        for (int index = 1; index < count; ++index) {
            coefficients += ", " + to_string(randomBetween(generator, 2, maximumCoefficient));
        }
        return {{"coefficients", coefficients}};
    }

    ExerciseCheck check(const ExerciseData &data, const string &answer) const override
    {
        ExerciseCheck result;
        string error;
        if (!validateData(data, error)) {
            result.message = error;
            return result;
        }
        int64_t submittedNumerator = 0;
        int64_t submittedDenominator = 1;
        if (!parseRational(answer, submittedNumerator, submittedDenominator)) {
            result.message = "Введите целое число или дробь вида p/q.";
            return result;
        }
        vector<int64_t> coefficients;
        parseCoefficients(data.at("coefficients"), coefficients);
        int64_t expectedNumerator = 0;
        int64_t expectedDenominator = 1;
        if (!evaluateContinuedFraction(coefficients, expectedNumerator, expectedDenominator)) {
            result.message = "Не удалось вычислить цепную дробь.";
            return result;
        }
        result.valid = true;
        result.correct = submittedNumerator * expectedDenominator ==
                         expectedNumerator * submittedDenominator;
        result.message = result.correct ? "Верно." : "Ответ неверен.";
        return result;
    }
};

} // namespace

ExerciseRegistry::ExerciseRegistry()
{
    registerStrategy(make_unique<CryptoMathStrategy>(CryptoMath::Algorithm::Euclid));
    registerStrategy(make_unique<CryptoMathStrategy>(CryptoMath::Algorithm::ModularInverse));
    registerStrategy(make_unique<CryptoMathStrategy>(CryptoMath::Algorithm::ModularPower));
    registerStrategy(make_unique<CryptoMathStrategy>(CryptoMath::Algorithm::EulerTotient));
    registerStrategy(make_unique<ContinuedFractionStrategy>());
}

ExerciseRegistry &ExerciseRegistry::instance()
{
    static ExerciseRegistry registry;
    return registry;
}

bool ExerciseRegistry::registerStrategy(unique_ptr<ExerciseStrategy> strategy)
{
    if (!strategy || strategy->id().empty() || mStrategies.count(strategy->id()) != 0) {
        return false;
    }
    const string key = strategy->id();
    mStrategies.emplace(key, std::move(strategy));
    return true;
}

const ExerciseStrategy *ExerciseRegistry::find(const string &id) const
{
    const auto found = mStrategies.find(id);
    if (found == mStrategies.end()) {
        return nullptr;
    }
    return found->second.get();
}

vector<const ExerciseStrategy *> ExerciseRegistry::strategies() const
{
    vector<const ExerciseStrategy *> result;
    result.reserve(mStrategies.size());
    for (const auto &entry : mStrategies) {
        result.push_back(entry.second.get());
    }
    return result;
}
