import React, { useCallback, useEffect, useState } from 'react';
import { Link, useParams } from 'react-router-dom';
import { cancelBooking, fetchBookingById, fetchMyBookings } from '../api/bookings';
import { BookingDto, formatMoney } from '../api/types';
import { bookingStatusTone, StatusBadge } from '../components/StatusBadge';
import { useAuth } from '../context/AuthContext';

export const MyBookingsPage: React.FC = () => {
  const { accessToken } = useAuth();
  const [bookings, setBookings] = useState<BookingDto[]>([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    if (!accessToken) {
      setLoading(false);
      return;
    }
    fetchMyBookings(accessToken)
      .then((res) => setBookings(res.items))
      .catch((err: unknown) =>
        setError(err instanceof Error ? err.message : 'Unable to load bookings')
      )
      .finally(() => setLoading(false));
  }, [accessToken]);

  if (!accessToken) {
    return (
      <div className="card">
        <p>Please sign in to view your bookings.</p>
        <Link to="/login" className="btn btn-primary">Sign In</Link>
      </div>
    );
  }
  if (loading) return <div className="card">Loading your bookings...</div>;
  if (error) return <div className="card">{error}</div>;

  return (
    <div className="grid" style={{ gap: 'var(--space-md)' }}>
      <h2 style={{ margin: 0 }}>My Bookings</h2>
      {bookings.length === 0 ? (
        <div className="card">You have no bookings yet.</div>
      ) : (
        bookings.map((b) => (
          <div key={b.id} className="card" style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: 'var(--space-md)' }}>
            <div>
              <StatusBadge tone={bookingStatusTone(b.status)} label={b.status} />
              <div style={{ fontWeight: 700, marginTop: '0.4rem' }}>Booking #{b.id.slice(0, 8)}</div>
              <div style={{ color: 'var(--text-secondary)', fontSize: '0.88rem' }}>
                {formatMoney(b.total_amount_minor, b.currency)} • {b.items.length} seat(s)
              </div>
            </div>
            <Link to={`/bookings/${b.id}`} className="btn btn-ghost">
              View Details
            </Link>
          </div>
        ))
      )}
    </div>
  );
};

export const BookingDetailPage: React.FC<{ isConfirmation?: boolean }> = ({ isConfirmation }) => {
  const { bookingId = '' } = useParams();
  const { accessToken } = useAuth();
  const [booking, setBooking] = useState<BookingDto | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [cancelling, setCancelling] = useState(false);

  const load = useCallback(async () => {
    if (!accessToken) return;
    try {
      setBooking(await fetchBookingById(accessToken, bookingId));
    } catch (err: unknown) {
      setError(err instanceof Error ? err.message : 'Unable to load booking');
    }
  }, [accessToken, bookingId]);

  useEffect(() => {
    void load();
  }, [load]);

  const handleCancel = async () => {
    if (!accessToken || !booking) return;
    setCancelling(true);
    try {
      const updated = await cancelBooking(accessToken, booking.id, `cancel-${booking.id}`);
      setBooking(updated);
    } catch (err: unknown) {
      setError(err instanceof Error ? err.message : 'Cancellation failed');
    } finally {
      setCancelling(false);
    }
  };

  if (error) return <div className="card">{error}</div>;
  if (!booking) return <div className="card">Loading booking...</div>;

  const canCancel = booking.status === 'CONFIRMED' || booking.status === 'HELD';

  return (
    <div className="card grid" style={{ gap: 'var(--space-md)' }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: 'var(--space-sm)' }}>
        <h2 style={{ margin: 0 }}>
          {isConfirmation ? 'Booking Confirmed!' : `Booking #${booking.id.slice(0, 8)}`}
        </h2>
        <StatusBadge tone={bookingStatusTone(booking.status)} label={booking.status} />
      </div>

      <div style={{ color: 'var(--text-secondary)' }}>
        Total: <strong>{formatMoney(booking.total_amount_minor, booking.currency)}</strong>
      </div>

      <div>
        <h4>Tickets &amp; Seats</h4>
        {booking.items.map((item) => (
          <div key={item.seat_id} style={{ padding: '0.35rem 0', fontFamily: 'var(--font-mono)' }}>
            {item.seat_label} — {formatMoney(item.price_minor, booking.currency)}
          </div>
        ))}
      </div>

      <div style={{ display: 'flex', gap: 'var(--space-md)', flexWrap: 'wrap' }}>
        {canCancel && (
          <button
            type="button"
            className="btn btn-danger"
            disabled={cancelling}
            onClick={() => void handleCancel()}
          >
            {cancelling ? 'Cancelling & Refunding...' : 'Cancel Booking & Request Refund'}
          </button>
        )}
        <Link to="/bookings" className="btn btn-ghost">
          Back to My Bookings
        </Link>
      </div>
    </div>
  );
};
