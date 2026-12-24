#include "cryptomath.h"
#include "exercise.h"
#include "variantselector.h"

#include <exception>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace std;

namespace {

void require(bool condition, const string &message)
{
    if (!condition) {
        cerr << "Проверка не пройдена: " << message << '\n';
        exit(EXIT_FAILURE);
    }
}

void check(const CryptoMath::Input &input, int64_t expected)
{
    CryptoMath::Solution solution;
    string error;
    require(CryptoMath::solve(input, solution, error), "solve(): " + error);
    require(error.empty(), "успешное вычисление не должно возвращать ошибку");
    require(solution.answer == expected, "неверный эталонный ответ");
    require(!solution.steps.empty(), "для решения сформированы шаги");
}

int64_t parseInt64(const string &text)
{
    // Коэффициенты в тестовых строках разделены запятыми и могут иметь пробелы по краям.
    size_t begin = 0;
    while (begin < text.size() && isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    size_t end = text.size();
    while (end > begin && isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    string clean = text.substr(begin, end - begin);

    int64_t value = 0;
    try {
        value = stoll(clean);
    } catch (const exception &) {
        require(false, "коэффициент цепной дроби разбирается как int64_t");
    }
    return value;
}

void reject(const CryptoMath::Input &input)
{
    CryptoMath::Solution solution;
    string error;
    require(!CryptoMath::solve(input, solution, error), "некорректный ввод отклонён");
    require(!error.empty(), "для неверного ввода сформировано объяснение ошибки");
}

}

int main()
{
    using CryptoMath::Algorithm;
    using CryptoMath::Input;
    string error;

    check({Algorithm::Euclid, 252, 105, 0}, 21);
    check({Algorithm::Euclid, 0, 42, 0}, 42);
    check({Algorithm::ModularInverse, 17, 0, 3120}, 2753);
    check({Algorithm::ModularPower, 4, 13, 497}, 445);
    check({Algorithm::ModularPower, 37, 0, 101}, 1);
    check({Algorithm::EulerTotient, 0, 0, 36}, 12);

    check({Algorithm::ModularPower, 999'999'999, 2, 1'000'000'000}, 1);

    reject({Algorithm::Euclid, 0, 0, 0});
    reject({Algorithm::ModularInverse, 6, 0, 15});
    reject({Algorithm::ModularPower, 5, -1, 7});
    reject({Algorithm::EulerTotient, 0, 0, 1});
    reject({Algorithm::EulerTotient, 0, 0, 1'000'000'001});

    Algorithm parsed = Algorithm::Euclid;
    require(CryptoMath::algorithmFromKey("euler_phi", parsed), "ключ алгоритма распознан");
    require(parsed == Algorithm::EulerTotient, "ключ соответствует функции Эйлера");
    require(!CryptoMath::algorithmFromKey("unknown", parsed), "неизвестный ключ отклонён");

    const ExerciseStrategy *continuedFraction =
        ExerciseRegistry::instance().find("continued_fraction");
    require(continuedFraction != nullptr, "цепная дробь зарегистрирована как отдельная стратегия");
    const ExerciseData fractionData{{"coefficients", "2, 3, 2, 4"}};
    require(continuedFraction->validateData(fractionData, error), "параметры цепной дроби валидны");
    require(continuedFraction->check(fractionData, "71/31").correct,
            "цепная дробь проверяет точный рациональный ответ");
    require(continuedFraction->check(fractionData, "142/62").correct,
            "цепная дробь принимает равную несократимую дробь");
    require(!continuedFraction->check(fractionData, "2/1").correct,
            "цепная дробь отклоняет неверный ответ");
    require(!continuedFraction->check(fractionData, "9223372036854775807").valid,
            "цепная дробь отклоняет слишком большое целое без переполнения");
    require(!continuedFraction->check(fractionData, "9223372036854775807/1").valid,
            "цепная дробь отклоняет слишком большую дробь без переполнения");
    require(!continuedFraction->validateData({{"coefficients", "1, 0, 3"}}, error),
            "цепная дробь отклоняет нулевой коэффициент");

    for (const ExerciseStrategy *strategy : ExerciseRegistry::instance().strategies()) {
        for (int level = 1; level <= 5; ++level) {
            const ExerciseData generated = strategy->generate(
                level, static_cast<uint32_t>(20260000 + level * 173 + strategy->id().size()));
            require(strategy->validateData(generated, error),
                    "случайная стратегия создаёт корректное условие: " + strategy->id());
            require(!strategy->statement(generated).empty(),
                    "у условия есть текст задания: " + strategy->id());
            if (strategy->id() == "continued_fraction") {
                vector<int64_t> coefficients;
                string token;
                stringstream input(generated.at("coefficients"));
                while (getline(input, token, ',')) {
                    coefficients.push_back(parseInt64(token));
                }
                int64_t numerator = coefficients.front();
                int64_t denominator = 1;
                int64_t previousNumerator = 1;
                int64_t previousDenominator = 0;
                for (size_t index = 1; index < coefficients.size(); ++index) {
                    const int64_t nextNumerator = coefficients[index] * numerator + previousNumerator;
                    const int64_t nextDenominator = coefficients[index] * denominator + previousDenominator;
                    previousNumerator = numerator;
                    previousDenominator = denominator;
                    numerator = nextNumerator;
                    denominator = nextDenominator;
                }
                const ExerciseCheck checked = strategy->check(
                    generated, to_string(numerator) + "/" + to_string(denominator));
                require(checked.valid && checked.correct,
                        "генератор цепных дробей создаёт доступный для ввода ответ");
            }
        }
        for (int level = 1; level <= 5; ++level) {
            set<ExerciseData> variantConditions;
            for (int variant = 0; variant < 3; ++variant) {
                bool uniqueConditionFound = false;
                for (uint32_t attempt = 0; attempt < 512; ++attempt) {
                    const uint32_t seed = 20261214u +
                        static_cast<uint32_t>(variant + 1) * 7919u + attempt * 104729u;
                    if (variantConditions.insert(strategy->generate(level, seed)).second) {
                        uniqueConditionFound = true;
                        break;
                    }
                }
                require(uniqueConditionFound,
                        "генератор может создать три различных условия: " + strategy->id());
            }
        }
        const uint32_t seed = static_cast<uint32_t>(20261214 + strategy->id().size());
        require(strategy->generate(0, seed) == strategy->generate(1, seed),
                "уровень ниже шкалы приравнивается к первому: " + strategy->id());
        require(strategy->generate(6, seed) == strategy->generate(5, seed),
                "уровень выше шкалы приравнивается к пятому: " + strategy->id());
    }

    vector<int> assignmentsPerVariant(3, 0);
    vector<size_t> firstAssignments;
    for (int student = 0; student < 9; ++student) {
        const size_t variant =
            AssessmentVariantSelection::nextVariantIndex(assignmentsPerVariant);
        require(variant < assignmentsPerVariant.size(), "вариант выбран из непустого списка");
        if (student < 3) {
            firstAssignments.push_back(variant);
        }
        ++assignmentsPerVariant[variant];
    }
    require(firstAssignments == vector<size_t>({0, 1, 2}),
            "первые студенты получают разные варианты");
    require(assignmentsPerVariant == vector<int>({3, 3, 3}),
            "назначения равномерно распределяются между вариантами");
    require(AssessmentVariantSelection::nextVariantIndex({}) == 0,
            "пустой список вариантов возвращает безопасный индекс-заглушку");

    mt19937 generator(20261214u);
    for (int i = 0; i < 500; ++i) {
        const int64_t a = static_cast<int64_t>(generator() % 1'000'000u);
        const int64_t b = static_cast<int64_t>(generator() % 1'000'000u);
        if (a != 0 || b != 0) {
            check({Algorithm::Euclid, a, b, 0}, CryptoMath::gcd(a, b));
        }

        const int64_t modulus = 2 + static_cast<int64_t>(generator() % 997u);
        const uint32_t baseRange = static_cast<uint32_t>(modulus - 1);
        const int64_t base = 1 + static_cast<int64_t>(generator() % baseRange);
        const int64_t exponent = static_cast<int64_t>(generator() % 30u);
        int64_t referencePower = 1 % modulus;
        for (int64_t power = 0; power < exponent; ++power) {
            referencePower = (referencePower * base) % modulus;
        }
        check({Algorithm::ModularPower, base, exponent, modulus}, referencePower);
    }

    for (int64_t n = 2; n <= 300; ++n) {
        int64_t expectedPhi = 0;
        for (int64_t value = 1; value <= n; ++value) {
            if (CryptoMath::gcd(value, n) == 1) {
                ++expectedPhi;
            }
        }
        check({Algorithm::EulerTotient, 0, 0, n}, expectedPhi);

        for (int64_t a = 1; a < n; ++a) {
            if (CryptoMath::gcd(a, n) == 1) {
                CryptoMath::Solution inverse;
                string error;
                require(CryptoMath::solve({Algorithm::ModularInverse, a, 0, n}, inverse, error),
                        "обратный элемент найден для взаимно простых чисел");
                require((a * inverse.answer) % n == 1, "обратный элемент удовлетворяет сравнению");
            }
        }
    }

    cout << "Все проверки математического ядра пройдены.\n";
    return EXIT_SUCCESS;
}
