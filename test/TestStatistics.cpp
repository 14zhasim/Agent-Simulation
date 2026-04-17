#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <memory>
#include <random>
#include <vector>

#include "Animal.hpp"
#include "Fox.hpp"
#include "Genes.hpp"
#include "Grid.hpp"
#include "Rabbit.hpp"
#include "Statistics.hpp"
#include "utils.hpp"

using Catch::Matchers::WithinAbs;

namespace {
/// Fixed gene values for deterministic stats assertions.
Genes genes_a() {
    return Genes{/*action_delay=*/10.0F,
                 /*energy_threshold=*/0.3F,
                 /*thirst_threshold=*/0.7F,
                 /*libido_threshold=*/0.4F,
                 /*libido_change_per_tick=*/0.05F,
                 /*restlessness=*/0.2F};
}

Genes genes_b() {
    return Genes{/*action_delay=*/20.0F,
                 /*energy_threshold=*/0.5F,
                 /*thirst_threshold=*/0.9F,
                 /*libido_threshold=*/0.6F,
                 /*libido_change_per_tick=*/0.15F,
                 /*restlessness=*/0.8F};
}
}  // namespace

TEST_CASE("Statistics::aggregate on empty container returns zeros",
          "[statistics][aggregate][edge]") {
    std::vector<std::shared_ptr<Animal>> empty;
    SpeciesStats s = Statistics::aggregate(empty, Species::Rabbit);
    REQUIRE(s.population == 0);
    REQUIRE(s.action_delay.mean == 0.0F);
    REQUIRE(s.action_delay.std == 0.0F);
    REQUIRE(s.libido_change_per_tick.mean == 0.0F);
    REQUIRE(s.restlessness.std == 0.0F);
}

TEST_CASE("Statistics::aggregate on single rabbit returns that rabbit's gene values",
          "[statistics][aggregate][edge]") {
    Grid grid(3, 3);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    std::vector<std::shared_ptr<Animal>> animals;
    animals.push_back(
        std::make_shared<Rabbit>(grid, pool, births, genes_a(), coords(1, 1), 0.5F, 0.5F, 0.0F, 0));

    SpeciesStats s = Statistics::aggregate(animals, Species::Rabbit);
    REQUIRE(s.population == 1);
    REQUIRE_THAT(s.action_delay.mean, WithinAbs(10.0F, 1e-5));
    REQUIRE(s.action_delay.std == 0.0F);  // n=1 -> std cleanly 0
    REQUIRE_THAT(s.restlessness.mean, WithinAbs(0.2F, 1e-5));
    REQUIRE(s.restlessness.std == 0.0F);
}

TEST_CASE("Statistics::aggregate computes mean and population std for two rabbits",
          "[statistics][aggregate][correct]") {
    // genes_a.action_delay = 10, genes_b.action_delay = 20
    //   mean = 15
    //   pop var = ((10-15)^2 + (20-15)^2) / 2 = 50 / 2 = 25
    //   pop std = 5
    Grid grid(3, 3);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    std::vector<std::shared_ptr<Animal>> animals;
    animals.push_back(
        std::make_shared<Rabbit>(grid, pool, births, genes_a(), coords(1, 1), 0.5F, 0.5F, 0.0F, 0));
    animals.push_back(
        std::make_shared<Rabbit>(grid, pool, births, genes_b(), coords(2, 2), 0.5F, 0.5F, 0.0F, 0));

    SpeciesStats s = Statistics::aggregate(animals, Species::Rabbit);
    REQUIRE(s.population == 2);
    REQUIRE_THAT(s.action_delay.mean, WithinAbs(15.0F, 1e-4));
    REQUIRE_THAT(s.action_delay.std, WithinAbs(5.0F, 1e-4));

    // restlessness: 0.2 and 0.8 -> mean 0.5, pop std sqrt(0.09) = 0.3
    REQUIRE_THAT(s.restlessness.mean, WithinAbs(0.5F, 1e-4));
    REQUIRE_THAT(s.restlessness.std, WithinAbs(0.3F, 1e-4));
}

TEST_CASE("Statistics::aggregate filters by species on mixed container",
          "[statistics][aggregate][correct]") {
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    std::vector<std::shared_ptr<Animal>> animals;
    animals.push_back(
        std::make_shared<Rabbit>(grid, pool, births, genes_a(), coords(1, 1), 0.5F, 0.5F, 0.0F, 0));
    animals.push_back(
        std::make_shared<Fox>(grid, pool, births, genes_b(), coords(2, 2), 0.5F, 0.5F, 0.0F, 0));

    SpeciesStats r = Statistics::aggregate(animals, Species::Rabbit);
    SpeciesStats f = Statistics::aggregate(animals, Species::Fox);

    REQUIRE(r.population == 1);
    REQUIRE_THAT(r.action_delay.mean, WithinAbs(10.0F, 1e-5));

    REQUIRE(f.population == 1);
    REQUIRE_THAT(f.action_delay.mean, WithinAbs(20.0F, 1e-5));
}

TEST_CASE("Statistics::aggregate returns zeros when no animals match species",
          "[statistics][aggregate][edge]") {
    Grid grid(3, 3);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    std::vector<std::shared_ptr<Animal>> animals;
    animals.push_back(
        std::make_shared<Rabbit>(grid, pool, births, genes_a(), coords(1, 1), 0.5F, 0.5F, 0.0F, 0));

    SpeciesStats s = Statistics::aggregate(animals, Species::Fox);
    REQUIRE(s.population == 0);
    REQUIRE(s.action_delay.mean == 0.0F);
    REQUIRE(s.action_delay.std == 0.0F);
}

TEST_CASE("Statistics::aggregate gives std=0 when all animals share identical genes",
          "[statistics][aggregate][edge]") {
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    std::vector<std::shared_ptr<Animal>> animals;
    for (int i = 0; i < 4; ++i) {
        animals.push_back(std::make_shared<Rabbit>(grid, pool, births, genes_a(), coords(i, 0),
                                                   0.5F, 0.5F, 0.0F, 0));
    }

    SpeciesStats s = Statistics::aggregate(animals, Species::Rabbit);
    REQUIRE(s.population == 4);
    REQUIRE_THAT(s.action_delay.mean, WithinAbs(10.0F, 1e-5));
    REQUIRE(s.action_delay.std == 0.0F);
    REQUIRE(s.restlessness.std == 0.0F);
}
