#pragma once

#include <drogon/HttpController.h>

#include <memory>

#include "seatwise/domain/Services.hpp"
#include "seatwise/infra/pg/PgRepositories.hpp"

namespace seatwise::controllers {

class BookingsController : public drogon::HttpController<BookingsController, false> {
  public:
    BookingsController(std::shared_ptr<domain::BookingWorkflowFacade> facade,
                       std::shared_ptr<infra::pg::PgBookingRepository> booking_repo,
                       std::shared_ptr<infra::pg::PgPaymentRepository> payment_repo)
        : facade_(std::move(facade)),
          booking_repo_(std::move(booking_repo)),
          payment_repo_(std::move(payment_repo)) {}

    METHOD_LIST_BEGIN
    ADD_METHOD_TO(BookingsController::CreateBooking, "/api/v1/bookings", drogon::Post, "seatwise::middleware::JwtAuthFilter");
    ADD_METHOD_TO(BookingsController::GetBooking, "/api/v1/bookings/{id}", drogon::Get, "seatwise::middleware::JwtAuthFilter");
    ADD_METHOD_TO(BookingsController::ListMyBookings, "/api/v1/users/me/bookings", drogon::Get, "seatwise::middleware::JwtAuthFilter");
    ADD_METHOD_TO(BookingsController::CancelBooking, "/api/v1/bookings/{id}/cancel", drogon::Post, "seatwise::middleware::JwtAuthFilter");
    METHOD_LIST_END

    void CreateBooking(const drogon::HttpRequestPtr& req,
                       std::function<void(const drogon::HttpResponsePtr&)>&& callback) const;
    void GetBooking(const drogon::HttpRequestPtr& req,
                    std::function<void(const drogon::HttpResponsePtr&)>&& callback,
                    const std::string& id) const;
    void ListMyBookings(const drogon::HttpRequestPtr& req,
                        std::function<void(const drogon::HttpResponsePtr&)>&& callback) const;
    void CancelBooking(const drogon::HttpRequestPtr& req,
                       std::function<void(const drogon::HttpResponsePtr&)>&& callback,
                       const std::string& id) const;

  private:
    std::shared_ptr<domain::BookingWorkflowFacade> facade_;
    std::shared_ptr<infra::pg::PgBookingRepository> booking_repo_;
    std::shared_ptr<infra::pg::PgPaymentRepository> payment_repo_;
};

class PaymentsController : public drogon::HttpController<PaymentsController, false> {
  public:
    PaymentsController(std::shared_ptr<domain::BookingWorkflowFacade> facade,
                       std::shared_ptr<infra::pg::PgPaymentRepository> payment_repo)
        : facade_(std::move(facade)), payment_repo_(std::move(payment_repo)) {}

    METHOD_LIST_BEGIN
    ADD_METHOD_TO(PaymentsController::CreatePayment, "/api/v1/payments", drogon::Post, "seatwise::middleware::JwtAuthFilter");
    ADD_METHOD_TO(PaymentsController::GetPayment, "/api/v1/payments/{id}", drogon::Get, "seatwise::middleware::JwtAuthFilter");
    METHOD_LIST_END

    void CreatePayment(const drogon::HttpRequestPtr& req,
                       std::function<void(const drogon::HttpResponsePtr&)>&& callback) const;
    void GetPayment(const drogon::HttpRequestPtr& req,
                    std::function<void(const drogon::HttpResponsePtr&)>&& callback,
                    const std::string& id) const;

  private:
    std::shared_ptr<domain::BookingWorkflowFacade> facade_;
    std::shared_ptr<infra::pg::PgPaymentRepository> payment_repo_;
};

}  // namespace seatwise::controllers
