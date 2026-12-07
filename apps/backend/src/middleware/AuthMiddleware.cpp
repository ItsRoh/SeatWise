#include "middleware/AuthMiddleware.hpp"

#include "controllers/HttpErrorMapper.hpp"

namespace seatwise::middleware {

void JwtAuthFilter::doFilter(const drogon::HttpRequestPtr& req,
                             drogon::FilterCallback&& fcb,
                             drogon::FilterChainCallback&& fccb) {
    const std::string& auth_header = req->getHeader("authorization");
    constexpr std::string_view kPrefix = "Bearer ";
    if (auth_header.size() <= kPrefix.size() ||
        auth_header.compare(0, kPrefix.size(), kPrefix) != 0) {
        fcb(controllers::MakeErrorResponse(
            drogon::k401Unauthorized, "UNAUTHORIZED", "Missing or invalid Bearer token"));
        return;
    }

    const std::string_view token(auth_header.data() + kPrefix.size(),
                                 auth_header.size() - kPrefix.size());
    const auto verified = jwt_service_->VerifyToken(token);
    if (verified.IsErr()) {
        fcb(controllers::MakeDomainErrorResponse(verified.Error()));
        return;
    }

    req->attributes()->insert("user_id", verified.Value().user_id.Value());
    req->attributes()->insert("user_role", verified.Value().role);
    fccb();
}

}  // namespace seatwise::middleware
