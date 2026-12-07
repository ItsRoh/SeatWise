#pragma once

#include <chrono>
#include <memory>
#include <vector>

#include "seatwise/domain/EventAndShow.hpp"

namespace seatwise::domain {

struct PricingContext {
    double occupancy_ratio{0.0};  // 0.0 to 1.0
    std::chrono::hours hours_until_show{24};
};

// Strategy Pattern: interchangeable dynamic pricing rules.
class IPricingStrategy {
  public:
    virtual ~IPricingStrategy() = default;
    [[nodiscard]] virtual Money CalculateSeatPrice(const Show& show,
                                                   const ShowSeat& seat,
                                                   const PricingContext& ctx) const = 0;
};

class StandardTierPricingStrategy final : public IPricingStrategy {
  public:
    [[nodiscard]] Money CalculateSeatPrice(const Show& show,
                                           const ShowSeat& seat,
                                           const PricingContext& /*ctx*/) const override {
        return show.BasePrice().Multiply(seat.PriceMultiplier());
    }
};

class PeakOccupancyPricingStrategy final : public IPricingStrategy {
  public:
    [[nodiscard]] Money CalculateSeatPrice(const Show& show,
                                           const ShowSeat& seat,
                                           const PricingContext& ctx) const override {
        const Money tier_price = show.BasePrice().Multiply(seat.PriceMultiplier());
        if (ctx.occupancy_ratio >= 0.90) {
            return tier_price.Multiply(1.30);
        }
        if (ctx.occupancy_ratio >= 0.70) {
            return tier_price.Multiply(1.15);
        }
        return tier_price;
    }
};

class EarlyBirdPricingStrategy final : public IPricingStrategy {
  public:
    [[nodiscard]] Money CalculateSeatPrice(const Show& show,
                                           const ShowSeat& seat,
                                           const PricingContext& ctx) const override {
        const Money tier_price = show.BasePrice().Multiply(seat.PriceMultiplier());
        if (ctx.hours_until_show.count() >= 72) {
            return tier_price.Multiply(0.90);
        }
        return tier_price;
    }
};

}  // namespace seatwise::domain
