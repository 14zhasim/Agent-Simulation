#include "Rabbit.hpp"

#include <cmath>   // std::lround
#include <memory>  // std::make_shared

Rabbit::Rabbit(Grid& grid, ThreadLocalRng& rng, std::vector<std::shared_ptr<Animal>>& pending_births,
               const Genes& genes, coords pos, float energy, float thirst, float libido,
               int wait_time)
    : Animal(grid, rng, pending_births, genes, pos, energy, thirst, libido, wait_time) {}

const std::vector<LandType> Rabbit::kBlockedTiles = {LandType::Water};

const std::vector<LandType>& Rabbit::blocked_tiles() const { return kBlockedTiles; }

void Rabbit::transition_state() {
    // Rabbit's state routing (brief §3.3) extends the base chain with
    // Scared and with critical-threshold absolute overrides. 
    if (thirst_ >= 1.0F || energy_ <= 0.0F) {
        state_ = State::Dead;
        return;
    }
    if (thirst_ > kCriticalThirst) {
        state_ = State::Thirsty;
        return;
    }
    if (energy_ < kCriticalEnergy) {
        state_ = State::Hungry;
        return;
    }
    // grid_.search returns the nearest matching cell's coordinates,
    // so we keep the predator's position for move_scared 
    const auto predator = grid_.search(pos_, sense_radius(), [&](int x, int y) {
        return grid_.find_alive_animal_at({x, y}, Species::Fox) != nullptr;
    });
    if (predator.has_value()) {
        last_predator_pos_ = predator;
        state_ = State::Scared;
        return;
    }
    Animal::transition_state();
}

void Rabbit::seek_scared() {
    target_ = grid_.search(pos_, sense_radius(), [&](int x, int y) {
        return grid_.getLandTypeAt({x, y}) == LandType::Bush;
    });
}

void Rabbit::move_scared() {
    if (grid_.getLandTypeAt(pos_) == LandType::Bush) {
        return;
    }
    if (target_.has_value()) {
        pos_ = grid_.plotNextMove(pos_, *target_, blocked_tiles(), /*moveTowards=*/true);
        return;
    }
    // Invariant: state_ == Scared implies transition_state set
    // last_predator_pos_ this same tick, so can move one step in opposite
    // direction to predator
    pos_ = grid_.plotNextMove(pos_, *last_predator_pos_, blocked_tiles(),
                              /*moveTowards=*/false);
}

void Rabbit::seek_hungry() {
    // Brief §2.2.3 seek step: closest grass within sense radius. Grid::search
    // returns nullopt if nothing matches, then takes a random step in search of food.
    target_ = grid_.search(pos_, sense_radius(), [&](int x, int y) {
        return grid_.getLandTypeAt({x, y}) == LandType::Grass;
    });
}

void Rabbit::move_hungry() {
    // Brief §2.2.3 move step: stay if on food; step toward target if seek
    // found one; otherwise random step in search of food.
    if (grid_.getLandTypeAt(pos_) == LandType::Grass) {
        return;
    }
    if (!target_.has_value()) {
        take_random_step();
        return;
    }
    // plotNextMove returns `start` when no legal move exists in the chosen
    // direction (e.g. blocked by water on every neighbour). The
    // 'pos_ != before' then skips the energy penalty.
    pos_ = grid_.plotNextMove(pos_, *target_, blocked_tiles(),
                              /*moveTowards=*/true);
}

void Rabbit::interact_hungry() {
    // Brief §2.2.3 interact step: if on grass, convert the tile to Ground type
    // and eat (energy reset to full). Re-verify the tile is still Grass first;
    // another rabbit on the same tile may have eaten it earlier in this
    // tick's interact iteration (only one rabbit per grass tile per tick).
    if (grid_.getLandTypeAt(pos_) != LandType::Grass) {
        return;
    }
    grid_.mark_grass_eaten(pos_);
    energy_ = 1.0F;
}

std::shared_ptr<Animal> Rabbit::make_offspring(const Genes& genes, coords pos) const {
    // lround, not static_cast<int>, so the float->int conversion
    // rounds rather than truncates toward zero; truncation would
    // bias wait_time downward over generations.
    const int child_wait = static_cast<int>(std::lround(genes.action_delay));
    return std::make_shared<Rabbit>(grid_, rng_, pending_births_, genes, pos,
                                    /*energy=*/0.6F, /*thirst=*/0.0F,
                                    /*libido=*/0.0F, child_wait);
}
