#pragma once

#include <drogon/HttpFilter.h>

#include <memory>

#include "seatwise/auth/JwtService.hpp"

namespace seatwise::middleware {

class JwtAuthFilter : public drogon::HttpFilter<JwtAuthFilter, false> {
  public:
    explicit JwtAuthFilter(std::shared_ptr<const auth::JwtService> jwt_service)
        : jwt_service_(std::move(jwt_service)) {}

    void doFilter(const drogon::HttpRequestPtr& req,
                  drogon::FilterCallback&& fcb,
                  drogon::FilterChainCallback&& fccb) override;

  private:
    std::shared_ptr<const auth::JwtService> jwt_service_;
};

}  // namespace seatwise::middleware
