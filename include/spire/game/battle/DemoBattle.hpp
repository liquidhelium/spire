#pragma once

namespace spire::game {

class DemoBattle {
public:
    static constexpr int maxHp = 18;
    static constexpr int maxEnergy = 3;
    static constexpr int strikeDamage = 6;

    [[nodiscard]] constexpr int hp() const { return hp_; }
    [[nodiscard]] constexpr int energy() const { return energy_; }
    [[nodiscard]] constexpr bool canStrike() const { return hp_ > 0 && energy_ > 0; }

    constexpr void strike() {
        if (canStrike()) {
            --energy_;
            hp_ -= hp_ < strikeDamage ? hp_ : strikeDamage;
        }
    }

private:
    int hp_ = maxHp;
    int energy_ = maxEnergy;
};

} // namespace spire::game
