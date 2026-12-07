#pragma once

#include <string>

#include "seatwise/domain/Types.hpp"

namespace seatwise::domain {

enum class UserRole { Customer, Organizer, Admin };

class User {
  public:
    User(UserId id, Email email, std::string full_name, UserRole role, UtcTimePoint created_at)
        : id_(std::move(id)),
          email_(std::move(email)),
          full_name_(std::move(full_name)),
          role_(role),
          created_at_(created_at) {
        if (full_name_.empty()) {
            throw std::invalid_argument("User full_name cannot be empty");
        }
    }

    [[nodiscard]] const UserId& Id() const noexcept { return id_; }
    [[nodiscard]] const Email& GetEmail() const noexcept { return email_; }
    [[nodiscard]] const std::string& FullName() const noexcept { return full_name_; }
    [[nodiscard]] UserRole Role() const noexcept { return role_; }
    [[nodiscard]] bool IsActive() const noexcept { return active_; }
    [[nodiscard]] UtcTimePoint CreatedAt() const noexcept { return created_at_; }

    void Deactivate() noexcept { active_ = false; }
    void PromoteTo(UserRole new_role) noexcept { role_ = new_role; }

  private:
    UserId id_;
    Email email_;
    std::string full_name_;
    UserRole role_;
    bool active_{true};
    UtcTimePoint created_at_;
};

}  // namespace seatwise::domain
