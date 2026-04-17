#include "Fox.hpp"

#include <cmath>   // std::lround
#include <memory>  // std::make_shared

Fox::Fox(Grid& grid, ThreadLocalRng& rng, std::vector<std::shared_ptr<Animal>>& pending_births,
         const Genes& genes, coords pos, float energy, float thirst, float libido, int wait_time)
    : Animal(grid, rng, pending_births, genes, pos, energy, thirst, libido, wait_time) {}

const std::vector<LandType> Fox::kBlockedTiles = {LandType::Water, LandType::Bush};

const std::vector<LandType>& Fox::blocked_tiles() const { return kBlockedTiles; }

std::shared_ptr<Animal> Fox::make_offspring(const Genes& genes, coords pos) const {
    // lround, not static_cast<int>, so the float->int conversion
    // rounds rather than truncates; truncation would bias wait_time
    // downward over generations.
    const int child_wait = static_cast<int>(std::lround(genes.action_delay));
    return std::make_shared<Fox>(grid_, rng_, pending_births_, genes, pos,
                                 /*energy=*/0.6F, /*thirst=*/0.0F,
                                 /*libido=*/0.0F, child_wait);
}

void Fox::seek_hungry() {
    // Bush-filter runs before the animal query so the costlier
    // find_alive_animal_at lookup is skipped on cells that foxes
    // cannot reach anyway (brief p.18).
    target_ = grid_.search(pos_, sense_radius(), [&](int x, int y) {
        if (grid_.getLandTypeAt({x, y}) == LandType::Bush) {
            return false;
        }
        return grid_.find_alive_animal_at({x, y}, Species::Rabbit) != nullptr;
    });
}

void Fox::move_hungry() {
    // plotNextMove returns `start` when target_ == pos_; 
    // movement penalty not applied
    if (!target_.has_value()) {
        take_random_step();
        return;
    }
    pos_ = grid_.plotNextMove(pos_, *target_, blocked_tiles(), /*moveTowards=*/true);
}

void Fox::interact_hungry() {
    // The seek-phase target_ may have moved off this cell or died
    // earlier in the same interact pass, so we re-query the cell
    // rather than trusting target_.
    auto prey = grid_.find_alive_animal_at(pos_, Species::Rabbit);
    if (!prey) {
        return;
    }
    prey->apply_death();
    energy_ = 1.0F;
}
