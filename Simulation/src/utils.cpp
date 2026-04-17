#include "utils.hpp"

#include <omp.h>

/// Calculate the angle between two vectors
float utils::angleCalc(std::pair<int, int> x, std::pair<int, int> y) {
    return static_cast<float>(std::acos(dotProduct(x, y) / (magnitude(x) * magnitude(y))));
};

/// Calculate the dot produce of two vectors
float utils::dotProduct(std::pair<int, int> x, std::pair<int, int> y) {
    return static_cast<float>(x.first * y.first + x.second * y.second);
};

/// Calculate the magnitude of a vector
float utils::magnitude(std::pair<int, int> x) {
    return std::sqrt(static_cast<float>(x.first * x.first + x.second * x.second));
};

ThreadLocalRng::ThreadLocalRng(Rng& master, std::size_t num_engines) {
    // Draw exactly one value from master and feed it through std::seed_seq
    // to derive num_engines well-distributed seeds. Advancing master by a
    // single draw regardless of thread count keeps the master's post-
    // construction state independent of OMP_NUM_THREADS, so downstream
    // RNG consumers (add_rabbit's initial level draws, for example) see
    // the same sequence at every thread count.
    const Rng::result_type base = master();
    std::seed_seq seq{base};
    std::vector<Rng::result_type> derived(num_engines);
    seq.generate(derived.begin(), derived.end());
    engines_.reserve(num_engines);
    for (auto s : derived) {
        engines_.emplace_back(s);
    }
}

Rng& ThreadLocalRng::get() {
    // omp_get_thread_num() returns 0 outside any parallel region, which
    // means serial callers and single-thread runs always hit engines[0].
    return engines_[static_cast<std::size_t>(omp_get_thread_num())];
}

Rng& ThreadLocalRng::engine_at(std::size_t i) { return engines_[i]; }

std::size_t ThreadLocalRng::num_engines() const noexcept { return engines_.size(); }

/// Helper to print the LandType to standard out
void utils::printLandTile(LandType landtype) {
    switch (landtype) {
        case LandType::Ground:
            std::cout << "\033[33m"
                      << "...."
                      << "\033[0m";
            break;
        case LandType::Water:
            std::cout << "\033[34m"
                      << "~~~~"
                      << "\033[0m";
            break;
        case LandType::Bush:
            std::cout << "\033[32m"
                      << "vvvv"
                      << "\033[0m";
            break;
        case LandType::Grass:
            std::cout << "\033[92m"
                      << "^^^^"
                      << "\033[0m";
            break;
        default:
            std::cout << "?";
            break;
    }
};
