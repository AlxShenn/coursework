#include "cryptomath.h"

#include <utility>

using namespace std;

namespace CryptoMath {
namespace {

const std::map<Algorithm, AlgorithmInfo> algorithms = {
    {Algorithm::Euclid,
     {"euclid", "Алгоритм Евклида", "Нахождение наибольшего общего делителя двух чисел."}},
    {Algorithm::ModularInverse,
     {"inverse", "Обратный элемент", "Расширенный алгоритм Евклида в кольце вычетов."}},
    {Algorithm::ModularPower,
     {"modular_power", "Быстрое возведение в степень", "Вычисление A в степени B по модулю N."}},
    {Algorithm::EulerTotient,
     {"euler_phi", "Функция Эйлера", "Подсчёт чисел, взаимно простых с N."}}
};

// Складываем по модулю вычитанием, чтобы промежуточная сумма не переполнила int64_t.
std::int64_t addModulo(std::int64_t a, std::int64_t b, std::int64_t modulus)
{
    return (a >= modulus - b) ? a - (modulus - b) : a + b;
}

// Умножение «русским крестьянином»: лежащие в основе modulus <= 1e9,
// но произведение двух остатков всё равно может выйти за int64_t,
// поэтому раскладываем его на сложения и удвоения без __int128.
std::int64_t multiplyModulo(std::int64_t a, std::int64_t b, std::int64_t modulus)
{
    std::int64_t result = 0;
    a %= modulus;
    while (b > 0) {
        if ((b & 1) != 0) {
            result = addModulo(result, a, modulus);
        }
        b >>= 1;
        if (b > 0) {
            a = addModulo(a, a, modulus);
        }
    }
    return result;
}

std::int64_t normalizeModulo(std::int64_t value, std::int64_t modulus)
{
    const std::int64_t remainder = value % modulus;
    return remainder < 0 ? remainder + modulus : remainder;
}

std::string divisionLine(std::int64_t a, std::int64_t b, std::int64_t q, std::int64_t r)
{
    return std::to_string(a) + " = " + std::to_string(q) + " * " +
           std::to_string(b) + " + " + std::to_string(r);
}

} // namespace

const std::map<Algorithm, AlgorithmInfo> &algorithmCatalog()
{
    return algorithms;
}

std::string algorithmKey(Algorithm algorithm)
{
    const auto it = algorithms.find(algorithm);
    return it == algorithms.end() ? std::string{} : it->second.key;
}

std::string algorithmLabel(Algorithm algorithm)
{
    const auto it = algorithms.find(algorithm);
    return it == algorithms.end() ? std::string{} : it->second.label;
}

bool algorithmFromKey(const std::string &key, Algorithm &algorithm)
{
    for (const auto &entry : algorithms) {
        if (entry.second.key == key) {
            algorithm = entry.first;
            return true;
        }
    }
    return false;
}

std::int64_t gcd(std::int64_t a, std::int64_t b)
{
    while (b != 0) {
        const std::int64_t remainder = a % b;
        a = b;
        b = remainder;
    }
    return a;
}

bool validate(const Input &input, std::string &error)
{
    error.clear();
    const auto inRange = [](std::int64_t value) {
        return value >= 0 && value <= maximumOperand;
    };

    switch (input.algorithm) {
    case Algorithm::Euclid:
        if (!inRange(input.a) || !inRange(input.b)) {
            error = "Для алгоритма Евклида A и B должны быть в диапазоне от 0 до 1 000 000 000.";
            return false;
        }
        if (input.a == 0 && input.b == 0) {
            error = "A и B не могут одновременно равняться нулю.";
            return false;
        }
        return true;

    case Algorithm::ModularInverse:
        if (!inRange(input.a) || !inRange(input.n) || input.a == 0 || input.n < 2) {
            error = "Для обратного элемента требуется 1 <= A <= 1 000 000 000 и 2 <= N <= 1 000 000 000.";
            return false;
        }
        if (gcd(input.a, input.n) != 1) {
            error = "Обратный элемент существует только при НОД(A, N) = 1.";
            return false;
        }
        return true;

    case Algorithm::ModularPower:
        if (!inRange(input.a) || !inRange(input.b) || !inRange(input.n) || input.n < 2) {
            error = "Для возведения в степень A и B должны быть неотрицательными, а N — не меньше 2. Максимум каждого значения — 1 000 000 000.";
            return false;
        }
        return true;

    case Algorithm::EulerTotient:
        if (!inRange(input.n) || input.n < 2) {
            error = "Для функции Эйлера требуется 2 <= N <= 1 000 000 000.";
            return false;
        }
        return true;
    }

    error = "Неизвестный алгоритм.";
    return false;
}

bool solve(const Input &input, Solution &solution, std::string &error)
{
    solution = {};
    if (!validate(input, error)) {
        return false;
    }

    // Все шаги решения собираются в один список строк для вывода в интерфейсе.
    const auto addStep = [&solution](const std::string &line) {
        solution.steps.push_back(line);
    };

    switch (input.algorithm) {
    case Algorithm::Euclid: {
        std::int64_t a = input.a;
        std::int64_t b = input.b;
        int step = 1;
        while (b != 0) {
            const std::int64_t quotient = a / b;
            const std::int64_t remainder = a % b;
            addStep("Шаг " + std::to_string(step++) + ": " +
                    divisionLine(a, b, quotient, remainder));
            a = b;
            b = remainder;
        }
        solution.answer = a;
        addStep("Итог: НОД(" + std::to_string(input.a) + ", " +
                std::to_string(input.b) + ") = " + std::to_string(solution.answer) + ".");
        return true;
    }

    case Algorithm::ModularInverse: {
        // Расширенный Евклид поддерживает тождество a*x + n*y = remainder
        // на каждом шаге; когда remainder станет 1, x и есть обратный элемент.
        std::int64_t remainder0 = input.a;
        std::int64_t remainder1 = input.n;
        std::int64_t coefficient0 = 1;
        std::int64_t coefficient1 = 0;
        std::int64_t modulusCoefficient0 = 0;
        std::int64_t modulusCoefficient1 = 1;
        int step = 1;
        while (remainder1 != 0) {
            const std::int64_t quotient = remainder0 / remainder1;
            const std::int64_t remainder2 = remainder0 % remainder1;
            addStep("Шаг " + std::to_string(step++) + ": " +
                    divisionLine(remainder0, remainder1, quotient, remainder2));

            const std::int64_t coefficient2 = coefficient0 - quotient * coefficient1;
            const std::int64_t modulusCoefficient2 =
                modulusCoefficient0 - quotient * modulusCoefficient1;
            addStep("  Коэффициенты нового остатка: x = " +
                    std::to_string(coefficient2) + ", y = " +
                    std::to_string(modulusCoefficient2) + ".");

            remainder0 = remainder1;
            remainder1 = remainder2;
            coefficient0 = coefficient1;
            coefficient1 = coefficient2;
            modulusCoefficient0 = modulusCoefficient1;
            modulusCoefficient1 = modulusCoefficient2;
        }

        solution.answer = normalizeModulo(coefficient0, input.n);
        addStep("Тождество Безу: " + std::to_string(input.a) + " * (" +
                std::to_string(coefficient0) + ") + " + std::to_string(input.n) +
                " * (" + std::to_string(modulusCoefficient0) + ") = " +
                std::to_string(remainder0) + ".");
        addStep("Обратный элемент: " + std::to_string(coefficient0) + " mod " +
                std::to_string(input.n) + " = " + std::to_string(solution.answer) + ".");
        return true;
    }

    case Algorithm::ModularPower: {
        std::int64_t result = 1 % input.n;
        std::int64_t base = input.a % input.n;
        std::int64_t exponent = input.b;
        int step = 1;
        addStep("Вычисляем " + std::to_string(input.a) + "^" +
                std::to_string(input.b) + " mod " + std::to_string(input.n) + ".");
        while (exponent > 0) {
            addStep("Шаг " + std::to_string(step++) + ": показатель = " +
                    std::to_string(exponent) + ", основание = " +
                    std::to_string(base) + ", накопленный результат = " +
                    std::to_string(result) + ".");
            if ((exponent & 1) != 0) {
                result = multiplyModulo(result, base, input.n);
                addStep("  Бит равен 1: результат = " + std::to_string(result) +
                        " (mod " + std::to_string(input.n) + ").");
            }
            exponent >>= 1;
            if (exponent > 0) {
                base = multiplyModulo(base, base, input.n);
                addStep("  Квадрат основания = " + std::to_string(base) +
                        " (mod " + std::to_string(input.n) + ").");
            }
        }
        solution.answer = result;
        addStep("Итог: " + std::to_string(input.a) + "^" + std::to_string(input.b) +
                " mod " + std::to_string(input.n) + " = " +
                std::to_string(solution.answer) + ".");
        return true;
    }

    case Algorithm::EulerTotient: {
        std::int64_t remaining = input.n;
        std::int64_t phi = input.n;
        addStep("Разложение N = " + std::to_string(input.n) + " на простые множители:");

        for (std::int64_t prime = 2; prime <= remaining / prime; ++prime) {
            if (remaining % prime != 0) {
                continue;
            }
            int power = 0;
            do {
                remaining /= prime;
                ++power;
            } while (remaining % prime == 0);
            phi -= phi / prime;
            addStep("Простой делитель " + std::to_string(prime) + " (степень " +
                    std::to_string(power) + "): применяем φ = φ * (1 - 1/" +
                    std::to_string(prime) + ") = " + std::to_string(phi) + ".");
        }
        // Если после перебора делителей осталось число > 1, оно простое.
        if (remaining > 1) {
            phi -= phi / remaining;
            addStep("Остался простой множитель " + std::to_string(remaining) +
                    ": φ = " + std::to_string(phi) + ".");
        }
        solution.answer = phi;
        addStep("Итог: φ(" + std::to_string(input.n) + ") = " +
                std::to_string(solution.answer) + ".");
        return true;
    }
    }

    error = "Неизвестный алгоритм.";
    return false;
}

} // namespace CryptoMath
