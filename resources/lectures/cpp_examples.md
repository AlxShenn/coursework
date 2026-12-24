# Реализация на C++

В этой вкладке собраны все программы курса: по одному месту на каждый алгоритм. Код не привязан к интерфейсу — это обычные функции, которые можно вставить в свой проект или проверить в любой среде разработки. В самих главах теории остались только формулы, примеры и пояснения.

  **Два правила, без которых модульная арифметика не работает.**
 1) Остаток в C++ бывает отрицательным: `(-7) % 5 == -2`, а математический остаток равен 3.
 2) Произведение двух 64-битных чисел не помещается в 64 бита. Поэтому модуль ограничен значением 2³² − 1 = 4 294 967 295, и промежуточные произведения укладываются в беззнаковые 64 бита.
 3) В примерах используются типы `std::uint64_t` и `std::int64_t` с фиксированной шириной 64 бита; их нужно подключать через `<cstdint>` в каждом файле, где они используются.

## 1. Алгебраические структуры

### 1.1. Арность операции — это число параметров функции

 Алгебра <ℤ; +, −, *> типа <2, 1, 2>

```cpp

#include <cstdint>

std::uint64_t add(std::uint64_t a, std::uint64_t b)      { return a + b; }
std::uint64_t multiply(std::uint64_t a, std::uint64_t b) { return a * b; }

std::uint64_t negate(std::uint64_t a) { return 0 - a; }

std::uint64_t zero() { return 0; }
std::uint64_t one()  { return 1; }
```

### 1.2. Проверка свойств группы на примере сложения по модулю n

 Ассоциативность, нейтральный и обратный элемент

```cpp

bool isAssociativeAddMod(int n) {
    for (int a = 0; a < n; ++a)
        for (int b = 0; b < n; ++b)
            for (int c = 0; c < n; ++c) {
                const int left  = ((a + b) % n + c) % n;
                const int right = (a + (b + c) % n) % n;
                if (left != right) return false;
            }
    return true;
}

```

### 1.3. Кольцо вычетов ℤₚ как класс

 Класс ModInt: значение всегда в диапазоне 0…m−1

```cpp

#include <cstdint>

class ModInt {
    std::uint64_t v;
    std::uint64_t m;
public:
    ModInt(std::uint64_t value, std::uint64_t mod) : m(mod) {
        v = ((value % mod) + mod) % mod;
    }
    std::uint64_t value() const { return v; }

    ModInt operator+(const ModInt& o) const { return ModInt(v + o.v, m); }
    ModInt operator*(const ModInt& o) const { return ModInt(v * o.v, m); }
    bool operator==(const ModInt& o) const { return v == o.v && m == o.m; }
};
```

## 2. Сравнения по модулю

 Математический остаток, сравнимость, критерий разности

```cpp

#include <cstdint>

std::uint64_t mod(std::uint64_t a, std::uint64_t m) {
    return a % m;
}

std::int64_t modSigned(std::int64_t a, std::int64_t m) {
    const std::int64_t r = a % m;
    return r < 0 ? r + m : r;
}

bool areCongruent(std::int64_t a, std::int64_t b, std::int64_t m) {
    return modSigned(a, m) == modSigned(b, m);
}

bool byCriterion(std::int64_t a, std::int64_t b, std::int64_t m) {
    const std::int64_t d = a > b ? a - b : b - a;
    return d % m == 0;
}
```

  **Почему в примере два варианта.** Для беззнаковых чисел (`std::uint64_t`) оператор `%` уже даёт правильный остаток. Для знаковых нужен вариант `modSigned`: иначе `-7 % 5` вернёт −2, и сравнимость будет считаться неверно.

## 3. Алгоритм Евклида

### 3.1. НОД через остатки

 Без рекурсии и без переполнения

```cpp

#include <cstdint>
#include <utility>

std::uint64_t gcd(std::uint64_t a, std::uint64_t b) {
    if (a < b) std::swap(a, b);
    while (b != 0) {
        const std::uint64_t r = a % b;
        a = b;
        b = r;
    }
    return a;
}
```

### 3.2. Расширенный алгоритм: коэффициенты Безу

 Возвращает НОД и коэффициенты u, v: a·u + b·v = НОД

```cpp

#include <cstdint>

std::int64_t gcdExtended(std::int64_t a, std::int64_t b, std::int64_t& u, std::int64_t& v) {
    std::int64_t oldR = a, r = b;
    std::int64_t oldU = 1, uu = 0;
    std::int64_t oldV = 0, vv = 1;

    while (r != 0) {
        const std::int64_t q = oldR / r;
        const std::int64_t nextR = oldR - q * r;
        const std::int64_t nextU = oldU - q * uu;
        const std::int64_t nextV = oldV - q * vv;
        oldR = r;  r  = nextR;
        oldU = uu; uu = nextU;
        oldV = vv; vv = nextV;
    }
    u = oldU;
    v = oldV;
    return oldR;
}
```

### 3.3. Обратный элемент по модулю

 false, если обратного элемента не существует

```cpp

bool modInverse(std::uint64_t a, std::uint64_t n, std::uint64_t& inverse) {
    std::int64_t u = 0, v = 0;
    const std::int64_t g = gcdExtended((std::int64_t)(a % n), (std::int64_t)n, u, v);
    if (g != 1) return false;
    const std::int64_t m = (std::int64_t)n;
    inverse = (std::uint64_t)((u % m + m) % m);
    return true;
}
```

## 4. Возведение в степень по модулю

 Бинарный метод: O(log e) умножений

```cpp

std::uint64_t modPow(std::uint64_t base, std::uint64_t exp, std::uint64_t mod) {
    if (mod == 1) return 0;
    std::uint64_t result = 1;
    base %= mod;
    while (exp > 0) {
        if (exp & 1u) result = (result * base) % mod;
        base = (base * base) % mod;
        exp >>= 1;
    }
    return result;
}

std::uint64_t inverseFermat(std::uint64_t a, std::uint64_t p) {
    return modPow(a, p - 2, p);
}
```

  **Пример.** modPow(3, 13, 7): 13 = 8 + 4 + 1, поэтому ответ равен 3¹ · 3⁴ · 3⁸ ≡ 3 · 4 · 2 = 24 ≡ 3 (mod 7).

## 5. Простые числа

### 5.1. Проверка на простоту за O(√n)

 Перебор только по 6k ± 1

```cpp

bool isPrime(std::uint64_t n) {
    if (n < 2) return false;
    if (n == 2 || n == 3) return true;
    if (n % 2 == 0 || n % 3 == 0) return false;
    for (std::uint64_t i = 5; i * i <= n; i += 6) {
        if (n % i == 0 || n % (i + 2) == 0) return false;
    }
    return true;
}
```

### 5.2. Решето Эратосфена

 Все простые до n включительно

```cpp

#include <vector>

std::vector<std::uint32_t> sieve(std::uint32_t n) {
    std::vector<bool> composite(n + 1, false);
    std::vector<std::uint32_t> primes;
    for (std::uint32_t i = 2; i <= n; ++i) {
        if (composite[i]) continue;
        primes.push_back(i);
        for (std::uint64_t j = (std::uint64_t)i * i; j <= n; j += i)
            composite[(std::size_t)j] = true;
    }
    return primes;
}
```

### 5.3. Каноническое разложение

 Пары «простой множитель — степень»

```cpp

#include <map>

std::map<std::uint64_t, int> factorize(std::uint64_t n) {
    std::map<std::uint64_t, int> factors;
    for (std::uint64_t p = 2; p * p <= n; ++p) {
        while (n % p == 0) {
            ++factors[p];
            n /= p;
        }
    }
    if (n > 1) ++factors[n];
    return factors;
}

```

## 6. Функция Эйлера

 По различным простым делителям: O(√n)

```cpp

std::uint64_t eulerPhi(std::uint64_t n) {
    if (n == 0) return 0;
    std::uint64_t result = n;
    for (std::uint64_t p = 2; p * p <= n; ++p) {
        if (n % p != 0) continue;
        while (n % p == 0) n /= p;
        result -= result / p;
    }
    if (n > 1) result -= result / n;
    return result;
}

```

  **Проверка результата.** Для простого p функция должна вернуть p − 1, для pᵏ — pᵏ⁻¹(p − 1). Если для 100 получается 40, а для 360 — 96, реализация верна.

## 7. Всё вместе: маленький пример RSA

 Генерация ключей, шифрование и расшифрование на небольших числах

```cpp

bool rsaDemo(std::uint64_t p, std::uint64_t q, std::uint64_t& e, std::uint64_t& d, std::uint64_t& N) {
    N = p * q;
    const std::uint64_t phi = (p - 1) * (q - 1);
    e = 3;
    while (e < phi && gcd(e, phi) != 1) e += 2;
    return modInverse(e, phi, d);
}

```

## 8. Как это связано с программой

- Функции `gcd`, `modInverse`, `modPow` и `eulerPhi` соответствуют типам заданий в разделе «Практика». Интерфейс принимает итоговый ответ и сообщает только, правильный он или нет.

- Все вычисления ведутся в 64-битных беззнаковых числах при модуле не больше 2³² − 1, поэтому переполнения не происходит.

- В тестах те же типы заданий используют стратегии из реестра. Эталонные ответы не выводятся студенту.

  **Проверьте себя.** Соберите функции из этой вкладки в один файл и самостоятельно проверьте: gcd(1071, 462) = 21, modInverse(5, 17) = 7, modPow(2, 10, 1000) = 24, eulerPhi(100) = 40, factorize(270) = {2:1, 3:3, 5:1}. В «Практике» можно решить аналогичные задания; приложение покажет только правильность введённого ответа.
