#include "cryptomath.h"

#include <cstdint>
#include <sstream>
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

int64_t addModulo(int64_t a, int64_t b, int64_t modulus)
{

    return (a >= modulus - b) ? a - (modulus - b) : a + b;
}

int64_t multiplyModulo(int64_t a, int64_t b, int64_t modulus)
{

    int64_t result = 0;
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

int64_t normalizeModulo(int64_t value, int64_t modulus)
{
    const int64_t remainder = value % modulus;
    return remainder < 0 ? remainder + modulus : remainder;
}

string divisionLine(int64_t a, int64_t b, int64_t q, int64_t r)
{
    ostringstream line;
    line << a << " = " << q << " * " << b << " + " << r;
    return line.str();
}

}

const map<Algorithm, AlgorithmInfo> &algorithmCatalog()
{
    return algorithms;
}

string algorithmKey(Algorithm algorithm)
{
    const auto it = algorithms.find(algorithm);
    return it == algorithms.end() ? string{} : it->second.key;
}

string algorithmLabel(Algorithm algorithm)
{
    const auto it = algorithms.find(algorithm);
    return it == algorithms.end() ? string{} : it->second.label;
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

    ostringstream line;
    switch (input.algorithm) {
    case Algorithm::Euclid: {
        int64_t a = input.a;
        int64_t b = input.b;
        int step = 1;
        while (b != 0) {
            const int64_t quotient = a / b;
            const int64_t remainder = a % b;
            line.str({});
            line.clear();
            line << "Шаг " << step++ << ": " << divisionLine(a, b, quotient, remainder);
            solution.steps.push_back(line.str());
            a = b;
            b = remainder;
        }
        solution.answer = a;
        line.str({});
        line.clear();
        line << "Итог: НОД(" << input.a << ", " << input.b << ") = " << solution.answer << ".";
        solution.steps.push_back(line.str());
        return true;
    }

    case Algorithm::ModularInverse: {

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
            line.str({});
            line.clear();
            line << "Шаг " << step++ << ": "
                 << divisionLine(remainder0, remainder1, quotient, remainder2);
            solution.steps.push_back(line.str());

            const int64_t coefficient2 = coefficient0 - quotient * coefficient1;
            const int64_t modulusCoefficient2 =
                modulusCoefficient0 - quotient * modulusCoefficient1;
            line.str({});
            line.clear();
            line << "  Коэффициенты нового остатка: x = " << coefficient2
                 << ", y = " << modulusCoefficient2 << ".";
            solution.steps.push_back(line.str());
            remainder0 = remainder1;
            remainder1 = remainder2;
            coefficient0 = coefficient1;
            coefficient1 = coefficient2;
            modulusCoefficient0 = modulusCoefficient1;
            modulusCoefficient1 = modulusCoefficient2;
        }

        solution.answer = normalizeModulo(coefficient0, input.n);
        line.str({});
        line.clear();
        line << "Тождество Безу: " << input.a << " * (" << coefficient0 << ") + "
             << input.n << " * (" << modulusCoefficient0 << ") = " << remainder0 << ".";
        solution.steps.push_back(line.str());
        line.str({});
        line.clear();
        line << "Обратный элемент: " << coefficient0 << " mod " << input.n
             << " = " << solution.answer << ".";
        solution.steps.push_back(line.str());
        return true;
    }

    case Algorithm::ModularPower: {
        int64_t result = 1 % input.n;
        int64_t base = input.a % input.n;
        int64_t exponent = input.b;
        int step = 1;
        line << "Вычисляем " << input.a << "^" << input.b << " mod " << input.n << ".";
        solution.steps.push_back(line.str());
        while (exponent > 0) {
            line.str({});
            line.clear();
            line << "Шаг " << step++ << ": показатель = " << exponent
                 << ", основание = " << base << ", накопленный результат = " << result << ".";
            solution.steps.push_back(line.str());
            if ((exponent & 1) != 0) {
                result = multiplyModulo(result, base, input.n);
                line.str({});
                line.clear();
                line << "  Бит равен 1: результат = " << result << " (mod " << input.n << ").";
                solution.steps.push_back(line.str());
            }
            exponent >>= 1;
            if (exponent > 0) {
                base = multiplyModulo(base, base, input.n);
                line.str({});
                line.clear();
                line << "  Квадрат основания = " << base << " (mod " << input.n << ").";
                solution.steps.push_back(line.str());
            }
        }
        solution.answer = result;
        line.str({});
        line.clear();
        line << "Итог: " << input.a << "^" << input.b << " mod " << input.n
             << " = " << solution.answer << ".";
        solution.steps.push_back(line.str());
        return true;
    }

    case Algorithm::EulerTotient: {
        int64_t remaining = input.n;
        int64_t phi = input.n;
        line << "Разложение N = " << input.n << " на простые множители:";
        solution.steps.push_back(line.str());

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
            line.str({});
            line.clear();
            line << "Простой делитель " << prime << " (степень " << power
                 << "): применяем φ = φ * (1 - 1/" << prime << ") = " << phi << ".";
            solution.steps.push_back(line.str());
        }
        if (remaining > 1) {
            phi -= phi / remaining;
            line.str({});
            line.clear();
            line << "Остался простой множитель " << remaining << ": φ = " << phi << ".";
            solution.steps.push_back(line.str());
        }
        solution.answer = phi;
        line.str({});
        line.clear();
        line << "Итог: φ(" << input.n << ") = " << solution.answer << ".";
        solution.steps.push_back(line.str());
        return true;
    }
    }

    error = "Неизвестный алгоритм.";
    return false;
}

}
