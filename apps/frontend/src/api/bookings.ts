import { apiRequest } from './client';
import { BookingDto, OrganizerAnalyticsDto, PaymentDto, UserProfile } from './types';
import { PaginatedResponse } from './catalog';

export function createBooking(
  token: string,
  payload: { show_id: string; seat_ids: string[] },
  idempotencyKey: string
): Promise<BookingDto> {
  return apiRequest<BookingDto>('/bookings', {
    method: 'POST',
    token,
    body: payload,
    idempotencyKey,
  });
}

export function fetchBookingById(token: string, bookingId: string): Promise<BookingDto> {
  return apiRequest<BookingDto>(`/bookings/${encodeURIComponent(bookingId)}`, { token });
}

export function fetchMyBookings(
  token: string,
  page = 1,
  limit = 20
): Promise<PaginatedResponse<BookingDto>> {
  return apiRequest<PaginatedResponse<BookingDto>>(
    `/users/me/bookings?page=${page}&limit=${limit}`,
    { token }
  );
}

export function cancelBooking(
  token: string,
  bookingId: string,
  idempotencyKey: string
): Promise<BookingDto> {
  return apiRequest<BookingDto>(`/bookings/${encodeURIComponent(bookingId)}/cancel`, {
    method: 'POST',
    token,
    idempotencyKey,
  });
}

export function processPayment(
  token: string,
  payload: { booking_id: string; method: 'UPI' | 'CARD' | 'SIMULATE_FAILURE' },
  idempotencyKey: string
): Promise<PaymentDto> {
  return apiRequest<PaymentDto>('/payments', {
    method: 'POST',
    token,
    body: payload,
    idempotencyKey,
  });
}

export function fetchPaymentById(token: string, paymentId: string): Promise<PaymentDto> {
  return apiRequest<PaymentDto>(`/payments/${encodeURIComponent(paymentId)}`, { token });
}

export function fetchOrganizerAnalytics(token: string): Promise<OrganizerAnalyticsDto> {
  return apiRequest<OrganizerAnalyticsDto>('/analytics/organizer/summary', { token });
}

export function fetchOrganizerBookings(token: string): Promise<PaginatedResponse<BookingDto>> {
  return apiRequest<PaginatedResponse<BookingDto>>('/organizer/bookings', { token });
}

export function fetchAdminUsers(token: string): Promise<PaginatedResponse<UserProfile>> {
  return apiRequest<PaginatedResponse<UserProfile>>('/admin/users', { token });
}

export function fetchAdminBookings(token: string): Promise<PaginatedResponse<BookingDto>> {
  return apiRequest<PaginatedResponse<BookingDto>>('/admin/bookings', { token });
}

export function fetchAdminPayments(token: string): Promise<PaginatedResponse<PaymentDto>> {
  return apiRequest<PaginatedResponse<PaymentDto>>('/admin/payments', { token });
}
