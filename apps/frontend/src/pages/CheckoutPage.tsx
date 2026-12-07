import React, { useEffect, useState } from 'react';
import { useLocation, useNavigate, useParams } from 'react-router-dom';
import { fetchBookingById, processPayment } from '../api/bookings';
import { ApiError } from '../api/client';
import { BookingDto, formatMoney } from '../api/types';
import { bookingStatusTone, StatusBadge } from '../components/StatusBadge';
import { useAuth } from '../context/AuthContext';

export const CheckoutPage: React.FC = () => {
  const { bookingId = '' } = useParams();
  const { accessToken } = useAuth();
  const navigate = useNavigate();
  const location = useLocation();
  const initialBooking = (location.state as { booking?: BookingDto } | null)?.booking ?? null;

  const [booking, setBooking] = useState<BookingDto | null>(initialBooking);
  const [method, setMethod] = useState<'UPI' | 'CARD' | 'SIMULATE_FAILURE'>('UPI');
  const [secondsLeft, setSecondsLeft] = useState<number>(300);
  const [submitting, setSubmitting] = useState(false);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    if (!booking && accessToken) {
      void fetchBookingById(accessToken, bookingId)
        .then(setBooking)
        .catch((err: unknown) =>
          setError(err instanceof Error ? err.message : 'Unable to load booking')
        );
    }
  }, [accessToken, booking, bookingId]);

  useEffect(() => {
    if (booking?.expires_at) {
      const target = new Date(booking.expires_at).getTime();
      const update = () => {
        const diff = Math.max(0, Math.floor((target - Date.now()) / 1000));
        setSecondsLeft(diff);
      };
      update();
      const t = window.setInterval(update, 1000);
      return () => window.clearInterval(t);
    }
    const t = window.setInterval(() => setSecondsLeft((s) => Math.max(0, s - 1)), 1000);
    return () => window.clearInterval(t);
  }, [booking?.expires_at]);

  const mins = String(Math.floor(secondsLeft / 60)).padStart(2, '0');
  const secs = String(secondsLeft % 60).padStart(2, '0');

  const handlePay = async () => {
    if (!accessToken || !booking) return;
    setSubmitting(true);
    setError(null);
    try {
      await processPayment(
        accessToken,
        { booking_id: booking.id, method },
        `pay-${booking.id}`
      );
      navigate(`/bookings/${booking.id}/confirmation`);
    } catch (err: unknown) {
      setError(err instanceof ApiError ? err.message : 'Payment failed');
    } finally {
      setSubmitting(false);
    }
  };

  if (!booking) {
    return <div className="card">{error ?? 'Loading checkout details...'}</div>;
  }

  return (
    <div className="grid grid-2" style={{ alignItems: 'start' }}>
      <div className="card grid" style={{ gap: 'var(--space-md)' }}>
        <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center' }}>
          <h2 style={{ margin: 0 }}>Checkout</h2>
          <StatusBadge tone={bookingStatusTone(booking.status)} label={booking.status} />
        </div>
        <div
          style={{
            padding: '0.75rem 1rem',
            borderRadius: 'var(--radius-sm)',
            backgroundColor: secondsLeft < 60 ? 'rgba(239, 68, 68, 0.15)' : 'rgba(245, 158, 11, 0.15)',
            color: secondsLeft < 60 ? '#fca5a5' : '#fbbf24',
            fontFamily: 'var(--font-mono)',
            fontWeight: 700,
          }}
        >
          Hold Expires In: {mins}:{secs}
        </div>
        <div>
          <h4 style={{ margin: '0 0 0.5rem' }}>Selected Seats</h4>
          {booking.items.map((item) => (
            <div key={item.seat_id} style={{ display: 'flex', justifyContent: 'space-between', padding: '0.3rem 0' }}>
              <span>{item.seat_label}</span>
              <span>{formatMoney(item.price_minor, booking.currency)}</span>
            </div>
          ))}
          <hr style={{ borderColor: 'var(--border-subtle)' }} />
          <div style={{ display: 'flex', justifyContent: 'space-between', fontWeight: 700, fontSize: '1.1rem' }}>
            <span>Total</span>
            <span>{formatMoney(booking.total_amount_minor, booking.currency)}</span>
          </div>
        </div>
      </div>

      <div className="card grid" style={{ gap: 'var(--space-md)' }}>
        <h3 style={{ margin: 0 }}>Mock Payment Gateway</h3>
        {error && (
          <div role="alert" style={{ color: '#fca5a5', fontSize: '0.9rem' }}>
            {error}
          </div>
        )}
        <div className="field">
          <label htmlFor="pay-method">Payment Method</label>
          <select
            id="pay-method"
            className="select"
            value={method}
            onChange={(e) => setMethod(e.target.value as 'UPI' | 'CARD' | 'SIMULATE_FAILURE')}
          >
            <option value="UPI">Mock UPI Gateway (Instant Success)</option>
            <option value="CARD">Mock Card Gateway (Visa/Mastercard)</option>
            <option value="SIMULATE_FAILURE">Simulate Payment Failure</option>
          </select>
        </div>
        <button
          type="button"
          className="btn btn-primary"
          disabled={submitting || secondsLeft === 0}
          onClick={() => void handlePay()}
        >
          {submitting
            ? 'Processing Payment...'
            : `Pay ${formatMoney(booking.total_amount_minor, booking.currency)}`}
        </button>
      </div>
    </div>
  );
};
