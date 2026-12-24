#include "cryptomath.h"

#include <utility>

using namespace std;

namespace CryptoMath {
namespace {

const map<Algorithm, AlgorithmInfo> algorithms = {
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
int64_t addModulo(int64_t a, int64_t b, int64_t modulus)
{
    // Если сумма перевалит за modulus, вычитаем modulus через разность,
    // чтобы не вычислять a + b, которая может переполнить int64_t.
    if (a >= modulus - b) {
        return a - (modulus - b);
    }
    return a + b;
}

// Умножение «русским крестьянином»: лежащие в основе modulus <= 1e9,
// но произведение двух остатков всё равно может выйти за int64_t,
// поэтому раскладываем его на сложения и удвоения без __int128.
int64_t multiplyModulo(int64_t a, int64_t b, int64_t modulus)
{
    int64_t result = 0;
    a %= modulus;
    while (b > 0) {
        if (b % 2 == 1) {
            result = addModulo(result, a, modulus);
        }
        b /= 2;
        if (b > 0) {
            a = addModulo(a, a, modulus);
        }
    }
    return result;
}

int64_t normalizeModulo(int64_t value, int64_t modulus)
{
    int64_t remainder = value % modulus;
    if (remainder < 0) {
        remainder += modulus;
    }
    return remainder;
}

string divisionLine(int64_t a, int64_t b, int64_t q, int64_t r)
{
    return to_string(a) + " = " + to_string(q) + " * " +
           to_string(b) + " + " + to_string(r);
}

} // namespace

const map<Algorithm, AlgorithmInfo> &algorithmCatalog()
{
    return algorithms;
}

string algorithmKey(Algorithm algorithm)
{
    const auto it = algorithms.find(algorithm);
    if (it == algorithms.end()) {
        return string{};
    }
    return it->second.key;
}

string algorithmLabel(Algorithm algorithm)
{
    const auto it = algorithms.find(algorithm);
    if (it == algorithms.end()) {
        return string{};
    }
    return it->second.label;
}

bool algorithmFromKey(const string &key, Algorithm &algorithm)
{
    for (const auto &entry : algorithms) {
        if (entry.second.key == key) {
            algorithm = entry.first;
            return true;
        }
    }
    return false;
}

int64_t gcd(int64_t a, int64_t b)
{
    while (b != 0) {
        const int64_t remainder = a % b;
        a = b;
        b = remainder;
    }
    return a;
}

bool validate(const Input &input, string &error)
{
    error.clear();
    const auto inRange = [](int64_t value) {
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

bool solve(const Input &input, Solution &solution, string &error)
{
    solution = {};
    if (!validate(input, error)) {
        return false;
    }

    // Все шаги решения собираются в один список строк для вывода в интерфейсе.
    const auto addStep = [&solution](const string &line) {
        solution.steps.push_back(line);
    };

    switch (input.algorithm) {
    case Algorithm::Euclid: {
        int64_t a = input.a;
        int64_t b = input.b;
        int step = 1;
        while (b != 0) {
            const int64_t quotient = a / b;
            const int64_t remainder = a % b;
            addStep("Шаг " + to_string(step++) + ": " +
                    divisionLine(a, b, quotient, remainder));
            a = b;
            b = remainder;
        }
        solution.answer = a;
        addStep("Итог: НОД(" + to_string(input.a) + ", " +
                to_string(input.b) + ") = " + to_string(solution.answer) + ".");
        return true;
    }

    case Algorithm::ModularInverse: {
        // Расширенный Евклид поддерживает тождество a*x + n*y = remainder
        // на каждом шаге; когда remainder станет 1, x и есть обратный элемент.
        int64_t remainder0 = input.a;
        int64_t remainder1 = input.n;
        int64_t coefficient0 = 1;
        int64_t coefficient1 = 0;
        int64_t modulusCoefficient0 = 0;
        int64_t modulusCoefficient1 = 1;
        int step = 1;
        while (remainder1 != 0) {
            const int64_t quotient = remainder0 / remainder1;
            const int64_t remainder2 = remainder0 % remainder1;
            addStep("Шаг " + to_string(step++) + ": " +
                    divisionLine(remainder0, remainder1, quotient, remainder2));

            const int64_t coefficient2 = coefficient0 - quotient * coefficient1;
            const int64_t modulusCoefficient2 =
                modulusCoefficient0 - quotient * modulusCoefficient1;
            addStep("  Коэффициенты нового остатка: x = " +
                    to_string(coefficient2) + ", y = " +
                    to_string(modulusCoefficient2) + ".");

            remainder0 = remainder1;
            remainder1 = remainder2;
            coefficient0 = coefficient1;
            coefficient1 = coefficient2;
            modulusCoefficient0 = modulusCoefficient1;
            modulusCoefficient1 = modulusCoefficient2;
        }

        solution.answer = normalizeModulo(coefficient0, input.n);
        addStep("Тождество Безу: " + to_string(input.a) + " * (" +
                to_string(coefficient0) + ") + " + to_string(input.n) +
                " * (" + to_string(modulusCoefficient0) + ") = " +
                to_string(remainder0) + ".");
        addStep("Обратный элемент: " + to_string(coefficient0) + " mod " +
                to_string(input.n) + " = " + to_string(solution.answer) + ".");
        return true;
    }

    case Algorithm::ModularPower: {
        int64_t result = 1 % input.n;
        int64_t base = input.a % input.n;
        int64_t exponent = input.b;
        int step = 1;
        addStep("Вычисляем " + to_string(input.a) + "^" +
                to_string(input.b) + " mod " + to_string(input.n) + ".");
        while (exponent > 0) {
            addStep("Шаг " + to_string(step++) + ": показатель = " +
                    to_string(exponent) + ", основание = " +
                    to_string(base) + ", накопленный результат = " +
                    to_string(result) + ".");
            if (exponent % 2 == 1) {
                result = multiplyModulo(result, base, input.n);
                addStep("  Бит равен 1: результат = " + to_string(result) +
                        " (mod " + to_string(input.n) + ").");
            }
            exponent /= 2;
            if (exponent > 0) {
                base = multiplyModulo(base, base, input.n);
                addStep("  Квадрат основания = " + to_string(base) +
                        " (mod " + to_string(input.n) + ").");
            }
        }
        solution.answer = result;
        addStep("Итог: " + to_string(input.a) + "^" + to_string(input.b) +
                " mod " + to_string(input.n) + " = " +
                to_string(solution.answer) + ".");
        return true;
    }

    case Algorithm::EulerTotient: {
        int64_t remaining = input.n;
        int64_t phi = input.n;
        addStep("Разложение N = " + to_string(input.n) + " на простые множители:");

        for (int64_t prime = 2; prime <= remaining / prime; ++prime) {
            if (remaining % prime != 0) {
                continue;
            }
            int power = 0;
            do {
                remaining /= prime;
                ++power;
            } while (remaining % prime == 0);
            phi -= phi / prime;
            addStep("Простой делитель " + to_string(prime) + " (степень " +
                    to_string(power) + "): применяем φ = φ * (1 - 1/" +
                    to_string(prime) + ") = " + to_string(phi) + ".");
        }
        // Если после перебора делителей осталось число > 1, оно простое.
        if (remaining > 1) {
            phi -= phi / remaining;
            addStep("Остался простой множитель " + to_string(remaining) +
                    ": φ = " + to_string(phi) + ".");
        }
        solution.answer = phi;
        addStep("Итог: φ(" + to_string(input.n) + ") = " +
                to_string(solution.answer) + ".");
        return true;
    }
    }

    error = "Неизвестный алгоритм.";
    return false;
}

} // namespace CryptoMath
