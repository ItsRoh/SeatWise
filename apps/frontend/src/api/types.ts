export type UserRole = 'CUSTOMER' | 'ORGANIZER' | 'ADMIN';

export interface UserProfile {
  id: string;
  email: string;
  full_name: string;
  role: UserRole;
  is_active?: boolean;
}

export interface AuthTokensResponse {
  access_token: string;
  refresh_token: string;
  token_type: string;
  expires_in_seconds: number;
  user: UserProfile;
}

export interface EventDto {
  id: string;
  organizer_id: string;
  title: string;
  category?: string;
  description: string;
  duration_mins: number;
  language: string;
  status?: string;
}

export interface ShowDto {
  id: string;
  event_id: string;
  auditorium_id: string;
  start_time_epoch: number;
  end_time_epoch: number;
  base_price_minor: number;
  currency: string;
}

export type SeatAvailabilityStatus =
  | 'AVAILABLE'
  | 'SELECTED'
  | 'HELD_BY_OTHER'
  | 'BOOKED'
  | 'UNAVAILABLE';

export type SeatCategory = 'VIP' | 'PREMIUM' | 'REGULAR';

export interface ShowSeatDto {
  id: string;
  seat_id: string;
  label: string;
  section?: SeatCategory;
  row_label?: string;
  seat_number?: number;
  price_minor: number;
  currency: string;
  status: 'AVAILABLE' | 'RESERVED' | 'BOOKED' | 'BLOCKED' | 'UNAVAILABLE';
}

export interface BookingItemDto {
  seat_id: string;
  seat_label: string;
  price_minor: number;
}

export type BookingStatus =
  | 'CREATED'
  | 'HELD'
  | 'PAYMENT_PENDING'
  | 'CONFIRMED'
  | 'EXPIRED'
  | 'PAYMENT_FAILED'
  | 'CANCELLED'
  | 'REFUND_PENDING'
  | 'REFUNDED';

export interface BookingDto {
  id: string;
  user_id: string;
  show_id: string;
  status: BookingStatus;
  total_amount_minor: number;
  currency: string;
  expires_at?: string;
  items: BookingItemDto[];
}

export interface PaymentDto {
  id: string;
  payment_id?: string;
  booking_id: string;
  booking_status?: BookingStatus;
  amount_minor?: number;
  currency?: string;
  status?: string;
}

export interface OrganizerAnalyticsDto {
  total_revenue_minor: number;
  currency: string;
  total_bookings: number;
  occupancy_percent: number;
  cancellations: number;
}

export function formatMoney(amountMinor: number, currency = 'INR'): string {
  const major = amountMinor / 100;
  return new Intl.NumberFormat('en-IN', {
    style: 'currency',
    currency,
    minimumFractionDigits: 2,
  }).format(major);
}
