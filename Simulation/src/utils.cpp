#include "utils.hpp"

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
