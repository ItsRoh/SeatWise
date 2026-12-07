import React, { useCallback, useEffect, useMemo, useState } from 'react';
import { useNavigate, useParams } from 'react-router-dom';
import { createBooking } from '../api/bookings';
import { fetchShowSeats } from '../api/catalog';
import { ApiError } from '../api/client';
import { formatMoney, ShowSeatDto } from '../api/types';
import { SeatMap } from '../components/SeatMap';
import { StatusBadge } from '../components/StatusBadge';
import { useAuth } from '../context/AuthContext';

export const ShowSeatsPage: React.FC = () => {
  const { showId = '' } = useParams();
  const { accessToken } = useAuth();
  const navigate = useNavigate();

  const [seats, setSeats] = useState<ShowSeatDto[]>([]);
  const [selectedIds, setSelectedIds] = useState<string[]>([]);
  const [loading, setLoading] = useState(true);
  const [submitting, setSubmitting] = useState(false);
  const [error, setError] = useState<string | null>(null);

  const loadSeats = useCallback(async () => {
    try {
      const res = await fetchShowSeats(showId);
      setSeats(res.seats);
      setError(null);
    } catch (err: unknown) {
      setError(err instanceof Error ? err.message : 'Unable to load seat availability');
    } finally {
      setLoading(false);
    }
  }, [showId]);

  useEffect(() => {
    void loadSeats();
    const timer = window.setInterval(() => void loadSeats(), 5000);
    return () => window.clearInterval(timer);
  }, [loadSeats]);

  const toggleSeat = (seat: ShowSeatDto) => {
    setSelectedIds((prev) =>
      prev.includes(seat.seat_id)
        ? prev.filter((id) => id !== seat.seat_id)
        : prev.length < 10
        ? [...prev, seat.seat_id]
        : prev
    );
  };

  const selectedSeats = useMemo(
    () => seats.filter((s) => selectedIds.includes(s.seat_id)),
    [seats, selectedIds]
  );

  const totalMinor = useMemo(
    () => selectedSeats.reduce((sum, s) => sum + s.price_minor, 0),
    [selectedSeats]
  );

  const currency = selectedSeats[0]?.currency ?? seats[0]?.currency ?? 'INR';

  const handleReserve = async () => {
    if (!accessToken) {
      navigate('/login');
      return;
    }
    setSubmitting(true);
    setError(null);
    try {
      const booking = await createBooking(
        accessToken,
        { show_id: showId, seat_ids: selectedIds },
        crypto.randomUUID()
      );
      navigate(`/checkout/${booking.id}`, { state: { booking } });
    } catch (err: unknown) {
      setError(
        err instanceof ApiError
          ? err.message
          : 'Seat reservation failed; refreshing availability.'
      );
      await loadSeats();
    } finally {
      setSubmitting(false);
    }
  };

  return (
    <div className="grid" style={{ gap: 'var(--space-lg)' }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: 'var(--space-md)' }}>
        <div>
          <h2 style={{ margin: 0 }}>Select Your Seats</h2>
          <span style={{ color: 'var(--text-secondary)', fontSize: '0.88rem' }}>
            Live availability refreshes every 5s • Backend revalidates every hold atomically
          </span>
        </div>
        <button type="button" className="btn btn-ghost" onClick={() => void loadSeats()}>
          Refresh Map
        </button>
      </div>

      {error && (
        <div className="card" role="alert" style={{ borderColor: 'var(--status-danger)' }}>
          <StatusBadge tone="danger" label="Reservation Notice" />
          <p style={{ marginBottom: 0, color: 'var(--text-secondary)' }}>{error}</p>
        </div>
      )}

      {loading ? (
        <div className="card">Loading seat layout...</div>
      ) : seats.length === 0 ? (
        <div className="card">No seat inventory found for this show.</div>
      ) : (
        <div className="card">
          <SeatMap seats={seats} selectedSeatIds={selectedIds} onToggleSeat={toggleSeat} />
        </div>
      )}

      <div
        className="card"
        style={{
          display: 'flex',
          justifyContent: 'space-between',
          alignItems: 'center',
          flexWrap: 'wrap',
          gap: 'var(--space-md)',
        }}
      >
        <div>
          <div style={{ fontSize: '0.85rem', color: 'var(--text-secondary)' }}>
            Selected ({selectedSeats.length}/10):{' '}
            {selectedSeats.map((s) => s.label).join(', ') || 'None'}
          </div>
          <div style={{ fontSize: '1.25rem', fontWeight: 700 }}>
            Total: {formatMoney(totalMinor, currency)}
          </div>
        </div>

        <button
          type="button"
          className="btn btn-primary"
          disabled={selectedIds.length === 0 || submitting}
          onClick={() => void handleReserve()}
        >
          {submitting ? 'Locking Seats...' : 'Hold Seats for 5 Minutes'}
        </button>
      </div>
    </div>
  );
};
