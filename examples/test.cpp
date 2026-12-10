// Ember Studio test program (C++).
//
// Open this file in Ember Studio and press F5: it is compiled with g++ and
// then runs in its own console window. It checks the compiler, does a little
// computation, and finishes with a number-guessing game that reads your input.

#include <algorithm>
#include <chrono>
#include <iostream>
#include <numeric>
#include <random>
#include <string>
#include <vector>

// Returns all prime numbers below `limit` (sieve of Eratosthenes).
std::vector<int> primesBelow(int limit) {
    std::vector<bool> composite(limit, false);
    std::vector<int> primes;
    for (int i = 2; i < limit; ++i) {
        if (composite[i]) continue;
        primes.push_back(i);
        for (int j = i * i; j < limit; j += i) composite[j] = true;
    }
    return primes;
}

long long fibonacci(int n) {
    long long a = 0, b = 1;
    for (int i = 0; i < n; ++i) {
        long long next = a + b;
        a = b;
        b = next;
    }
    return a;
}

int main() {
    std::cout << "=====================================\n";
    std::cout << "        Ember Studio test (C++)\n";
    std::cout << "=====================================\n\n";

    // 1. Which compiler built this program.
    std::cout << "1. Compiled with GCC " << __VERSION__ << " (C++ standard " << __cplusplus << ")\n\n";

    // 2. Primes.
    std::vector<int> primes = primesBelow(100);
    std::cout << "2. The " << primes.size() << " primes below 100:\n   ";
    for (int p : primes) std::cout << p << ' ';
    std::cout << "\n\n";

    // 3. Fibonacci numbers.
    std::cout << "3. Fibonacci numbers: ";
    for (int i = 0; i <= 15; ++i) std::cout << fibonacci(i) << (i < 15 ? ", " : "\n");
    std::cout << "   The 90th is " << fibonacci(90) << "\n\n";

    // 4. Sort a million random numbers and time it.
    std::mt19937 rng(static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::vector<int> numbers(1'000'000);
    for (int& n : numbers) n = static_cast<int>(rng() % 1'000'000);
    auto start = std::chrono::steady_clock::now();
    std::sort(numbers.begin(), numbers.end());
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    long long sum = std::accumulate(numbers.begin(), numbers.end(), 0LL);
    std::cout << "4. Sorted 1,000,000 random numbers in " << ms << " ms\n";
    std::cout << "   smallest " << numbers.front() << ", largest " << numbers.back() << ", average "
              << sum / static_cast<long long>(numbers.size()) << "\n";
    std::cout << "   sorted correctly: " << (std::is_sorted(numbers.begin(), numbers.end()) ? "yes" : "NO") << "\n\n";

    // 5. Input: a guessing game.
    std::cout << "5. Input test\n   What's your name? ";
    std::string name;
    if (!std::getline(std::cin, name) || name.empty()) name = "friend";
    std::cout << "   Hi, " << name << "! I'm thinking of a number from 1 to 100.\n";

    int secret = static_cast<int>(rng() % 100) + 1;
    int tries = 0;
    while (true) {
        std::cout << "   Your guess: ";
        int guess;
        if (!(std::cin >> guess)) {
            std::cout << "\n   (no more input - the number was " << secret << ")\n";
            break;
        }
        ++tries;
        if (guess < secret) {
            std::cout << "   Higher!\n";
        } else if (guess > secret) {
            std::cout << "   Lower!\n";
        } else {
            std::cout << "   Correct! You got it in " << tries << (tries == 1 ? " try" : " tries") << ", " << name
                      << ".\n";
            break;
        }
    }

    std::cout << "\nAll tests finished. Ember Studio can compile and run C++ on this PC.\n";
    return 0;
}
