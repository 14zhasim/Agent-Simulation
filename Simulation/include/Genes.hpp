#pragma once

/**
 * @brief Heritable traits shared across species. POD struct held as
 * `const Genes genes_` on every Animal. Populated at birth and fixed
 * for the animal's lifetime. brief p.12.
 */
struct Genes {
    float action_delay;            ///< Ticks between actions; stored as float
                                   ///  to preserve precision across generations.
                                   ///  Converted to int when setting wait_time.
    float energy_threshold;        ///< Below this level, Hungry triggers.
    float thirst_threshold;        ///< Above this level, Thirsty triggers.
    float libido_threshold;        ///< Above this level, Libidinous triggers.
    float libido_change_per_tick;  ///< Per-individual libido growth rate.
    float restlessness;            ///< Probability of a random step when Idle.
};
