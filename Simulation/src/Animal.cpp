#include "Animal.hpp"

#include <algorithm>  // std::max, std::clamp
#include <cmath>      // std::lround
#include <random>     // std::normal_distribution

#include "Fox.hpp"
#include "Rabbit.hpp"

Animal::Animal(Grid& grid, ThreadLocalRng& rng,
               std::vector<std::shared_ptr<Animal>>& pending_births, const Genes& genes, coords pos,
               float energy, float thirst, float libido, int wait_time)
    : grid_(grid),
      rng_(rng),
      pending_births_(pending_births),
      genes_(genes),
      pos_(pos),
      energy_(energy),
      thirst_(thirst),
      libido_(libido),
      wait_time_(wait_time) {}

// std::atomic<State> has a deleted copy constructor; load/store explicitly
// so Rabbit and Fox can still be returned by value from test helpers.
Animal::Animal(const Animal& other)
    : grid_(other.grid_),
      rng_(other.rng_),
      pending_births_(other.pending_births_),
      genes_(other.genes_),
      pos_(other.pos_),
      energy_(other.energy_),
      thirst_(other.thirst_),
      libido_(other.libido_),
      wait_time_(other.wait_time_),
      state_(other.state_.load(std::memory_order_relaxed)),
      mated_this_tick_(other.mated_this_tick_),
      target_(other.target_) {}

Animal::Animal(Animal&& other) noexcept
    : grid_(other.grid_),
      rng_(other.rng_),
      pending_births_(other.pending_births_),
      genes_(other.genes_),
      pos_(other.pos_),
      energy_(other.energy_),
      thirst_(other.thirst_),
      libido_(other.libido_),
      wait_time_(other.wait_time_),
      state_(other.state_.load(std::memory_order_relaxed)),
      mated_this_tick_(other.mated_this_tick_),
      target_(std::move(other.target_)) {}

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

bool Animal::is_ready() const {
    return wait_time_ == 0 && state_.load(std::memory_order_relaxed) != State::Dead;
}

void Animal::transition_state() {
    // Implements figure 3 of the brief (§2.2.1) as a first-match-wins
    // if/else chain. When multiple triggers fire at once (for example,
    // thirst above threshold AND energy below threshold), the topmost
    // branch wins, which matches figure 3's top-to-bottom arrows. This
    // applies in the case of critical thresholds too (thirst takes precedence
    // over hunger)
    //
    // Rabbits override this method later to inject Scared above the whole
    // chain (brief p.19).

    // Dead uses non-strict inequalities. Brief p.15: "energy falls to
    // zero or the thirst reaches 1.0", so the exact-boundary values count
    // as Dead. Hence <= on energy and >= on thirst.
    if (thirst_ >= 1.0F || energy_ <= 0.0F) {
        state_ = State::Dead;
        return;
    }

    // Thirsty uses a strict inequality. Figure 3 asks "Thirst ABOVE
    // threshold?", so thirst exactly at the threshold does not count and
    // falls through to the next branch.
    if (thirst_ > genes_.thirst_threshold) {
        state_ = State::Thirsty;
        return;
    }

    // Hungry mirrors the Thirsty wording ("Hunger ABOVE threshold?",
    // which means energy BELOW the energy_threshold). Energy exactly at
    // the threshold does not count.
    if (energy_ < genes_.energy_threshold) {
        state_ = State::Hungry;
        return;
    }

    // Libidinous (brief §2.4): triggers when libido is above its threshold.
    if (libido_ > genes_.libido_threshold) {
        state_ = State::Libidinous;
        return;
    }

    // Idle is the fallthrough. No trigger above fired.
    state_ = State::Idle;
}

void Animal::seek() {
    target_.reset();
    transition_state();
    switch (state_.load(std::memory_order_relaxed)) {
        case State::Idle: /* no seek_idle() per brief p.15 */
            break;
        case State::Thirsty:
            seek_thirsty();
            break;
        case State::Hungry:
            seek_hungry();
            break;
        case State::Libidinous:
            seek_libidinous();
            break;
        case State::Scared:
            seek_scared();
            break;
        case State::Dead: /* defensive no-op; Simulation's is_ready() beforehand
                             normally stops us from getting here at all. */
            break;
    }
}

void Animal::move() {
    const coords before = pos_;
    switch (state_.load(std::memory_order_relaxed)) {
        case State::Idle:
            move_idle();
            break;
        case State::Thirsty:
            move_thirsty();
            break;
        case State::Hungry:
            move_hungry();
            break;
        case State::Libidinous:
            move_libidinous();
            break;
        case State::Scared:
            move_scared();
            break;
        case State::Dead: /* defensive no-op */
            break;
    }
    // Central movement energy penalty (brief p.13). Only charged when the
    // hook actually changed pos_. If the debit drives energy to zero or
    // below, mark the animal Dead right now so the same tick's interact()
    // skips the hook by using its Dead switch/case. Without this,
    // a technically dead animal would still eat or drink on its way out, and
    // another animal's target may interact with a dead animal.
    if (pos_ != before) {
        energy_ -= movement_energy_penalty();
        if (energy_ <= 0.0F) {
            state_ = State::Dead;
        }
    }
}

void Animal::interact() {
    switch (state_.load(std::memory_order_relaxed)) {
        case State::Idle: /* no interact_idle per brief p.15 */
            break;
        case State::Thirsty:
            interact_thirsty();
            break;
        case State::Hungry:
            interact_hungry();
            break;
        case State::Libidinous:
            interact_libidinous();
            break;
        case State::Scared:
        case State::Dead:
            // Neither state runs an interact hook. Scared has no interact
            // action per brief p.19; Dead is a defensive no-op.
            break;
    }
    // Brief p.12: "Once the wait time is zero, an action will be performed
    // and the wait time will be reset to the action delay (converted to an
    // integer)." Every non-Dead state acted this tick; Dead is skipped
    // because its interact is a no-op. lround avoids the downward bias
    // that static_cast<int> truncation would introduce over generations.
    if (state_.load(std::memory_order_relaxed) != State::Dead) {
        wait_time_ = static_cast<int>(std::lround(genes_.action_delay));
    }
}

void Animal::seek_thirsty() {
    target_ = grid_.search(pos_, sense_radius(), [&](int x, int y) {
        return grid_.getLandTypeAt({x, y}) == LandType::Water;
    });
}

void Animal::move_thirsty() {
    if (grid_.is_adjacent_to_water(pos_)) {
        return;
    }
    if (!target_.has_value()) {
        take_random_step();
        return;
    }
    // plotNextMove returns start if every legal move is blocked; the
    // Animal::move() scaffold's pos_ != before guard then skips the
    // energy penalty.
    pos_ = grid_.plotNextMove(pos_, *target_, blocked_tiles(),
                              /*moveTowards=*/true);
}

void Animal::interact_thirsty() {
    if (grid_.is_adjacent_to_water(pos_)) {
        thirst_ = 0.0F;
    }
}

void Animal::move_idle() {
    // Brief §2.2.2: stay still or take a random step with probability
    // equal to restlessness. Restlessness is set to [0, 1] when genes
    // are generated, so a bernoulli distribution is appropriate.
    std::bernoulli_distribution take_step(genes_.restlessness);
    if (!take_step(rng_.get())) {
        return;
    }
    take_random_step();
}

void Animal::take_random_step() {
    // Uniform pick from set of legal moves. Energy depletion is applied in
    // Animal::move() centrally so every caller (move_idle plus the nullopt
    // fallbacks in move_hungry / move_thirsty / move_libidinous) shares
    // one consistent penalty.
    const auto legal = grid_.getLegalMoves(pos_, blocked_tiles());
    if (legal.empty()) {
        return;
    }
    std::uniform_int_distribution<std::size_t> pick(0, legal.size() - 1);
    pos_ = legal[pick(rng_.get())];
}

void Animal::apply_mating() {
    energy_ -= 0.4F;
    libido_ = 0.0F;
    mated_this_tick_ = true;
}

void Animal::seek_libidinous() {
    target_ = grid_.search(pos_, sense_radius(), [&](int x, int y) {
        return grid_.find_libidinous_animal_at(coords(x, y), species(), *this) != nullptr;
    });
}

void Animal::move_libidinous() {
    if (target_.has_value() && pos_ == *target_) {
        return;
    }
    if (!target_.has_value()) {
        take_random_step();
        return;
    }
    pos_ = grid_.plotNextMove(pos_, *target_, blocked_tiles(),
                              /*moveTowards=*/true);
}

void Animal::interact_libidinous() {
    if (mated_this_tick_) {
        return;
    }
    auto mate = grid_.find_libidinous_animal_at(pos_, species(), *this);
    if (!mate) {
        return;
    }
    // apply_mating is protected on Animal; the call through
    // shared_ptr<Animal> works because this method is itself on
    // Animal, so access is in-class (in previous commits, downcast
    // required in Rabbit's version of the implementation).
    apply_mating();
    mate->apply_mating();

    const Genes child_genes = Animal::inherit_from(genes_, mate->genes(), rng_);
    pending_births_.push_back(make_offspring(child_genes, pos_));
}

AnimalData Animal::to_data() const {
    AnimalData d{};
    d.species = static_cast<int>(species());
    d.x = pos_.first;
    d.y = pos_.second;
    d.energy = energy_;
    d.thirst = thirst_;
    d.libido = libido_;
    d.wait_time = wait_time_;
    d.state = static_cast<int>(state_.load(std::memory_order_relaxed));
    d.mated_this_tick = mated_this_tick_ ? 1 : 0;
    d.target_present = target_.has_value() ? 1 : 0;
    d.target_x = target_.has_value() ? target_->first : 0;
    d.target_y = target_.has_value() ? target_->second : 0;
    // Gene field order: action_delay, energy_threshold, thirst_threshold,
    // libido_threshold, libido_change_per_tick, restlessness.
    d.genes[0] = genes_.action_delay;
    d.genes[1] = genes_.energy_threshold;
    d.genes[2] = genes_.thirst_threshold;
    d.genes[3] = genes_.libido_threshold;
    d.genes[4] = genes_.libido_change_per_tick;
    d.genes[5] = genes_.restlessness;
    return d;
}

std::shared_ptr<Animal> Animal::from_data(const AnimalData& d, Grid& grid, ThreadLocalRng& rng,
                                          std::vector<std::shared_ptr<Animal>>& pending_births) {
    Genes genes{};
    genes.action_delay = d.genes[0];
    genes.energy_threshold = d.genes[1];
    genes.thirst_threshold = d.genes[2];
    genes.libido_threshold = d.genes[3];
    genes.libido_change_per_tick = d.genes[4];
    genes.restlessness = d.genes[5];

    const coords pos{d.x, d.y};
    std::shared_ptr<Animal> animal;
    if (static_cast<Species>(d.species) == Species::Rabbit) {
        animal = std::make_shared<Rabbit>(grid, rng, pending_births, genes, pos, d.energy, d.thirst,
                                          d.libido, d.wait_time);
    } else {
        animal = std::make_shared<Fox>(grid, rng, pending_births, genes, pos, d.energy, d.thirst,
                                       d.libido, d.wait_time);
    }
    // Restore transient state not covered by the constructor.
    animal->state_.store(static_cast<State>(d.state), std::memory_order_relaxed);
    animal->mated_this_tick_ = (d.mated_this_tick != 0);
    if (d.target_present != 0) {
        animal->target_ = coords{d.target_x, d.target_y};
    }
    return animal;
}

Genes Animal::inherit_from(const Genes& mother, const Genes& father, ThreadLocalRng& rng) {
    // One Gaussian draw with mu = (m + f) / 2, sigma = 0.2 * mu (brief
    // §2.4.1). Brief literal: sigma is not wrapped in std::abs because
    // all six Genes fields are clamped to >= 0 at birth, so mu stays
    // non-negative.
    auto gauss = [&rng](float m, float f) {
        const float mu = 0.5F * (m + f);
        const float sigma = 0.2F * mu;
        std::normal_distribution<float> dist(mu, sigma);
        return dist(rng.get());
    };

    Genes g{};
    g.action_delay = std::max(0.5F, gauss(mother.action_delay, father.action_delay));
    g.energy_threshold =
        std::clamp(gauss(mother.energy_threshold, father.energy_threshold), 0.0F, 1.0F);
    g.thirst_threshold =
        std::clamp(gauss(mother.thirst_threshold, father.thirst_threshold), 0.0F, 1.0F);
    g.libido_threshold =
        std::clamp(gauss(mother.libido_threshold, father.libido_threshold), 0.0F, 1.0F);
    g.libido_change_per_tick =
        std::max(0.0001F, gauss(mother.libido_change_per_tick, father.libido_change_per_tick));
    g.restlessness = std::clamp(gauss(mother.restlessness, father.restlessness), 0.0F, 1.0F);
    return g;
}
