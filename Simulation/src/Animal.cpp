#include "Animal.hpp"

Animal::Animal(Grid& grid, Rng& rng, const Genes& genes, coords pos, float energy, float thirst,
               float libido, int wait_time)
    : grid_(grid),
      rng_(rng),
      genes_(genes),
      pos_(pos),
      energy_(energy),
      thirst_(thirst),
      libido_(libido),
      wait_time_(wait_time) {}

void Animal::update() {
    thirst_ += kThirstPerTick;
    energy_ -= kEnergyPerTick;
    if (thirst_ < genes_.thirst_threshold && energy_ > genes_.energy_threshold) {
        libido_ += genes_.libido_change_per_tick;
    }
    if (wait_time_ > 0) {
        --wait_time_;
    }
    // Starvation or dehydration check applies regardless of wait_time;
    // an animal that can't act yet still dies.
    if (energy_ <= 0.0F || thirst_ >= 1.0F) {
        state_ = State::Dead;
    }
}

bool Animal::is_ready() const { return wait_time_ == 0 && state_ != State::Dead; }
