import React, { useEffect, useState } from 'react';
import { Link, useParams } from 'react-router-dom';
import { fetchEventById, fetchShows } from '../api/catalog';
import { EventDto, formatMoney, ShowDto } from '../api/types';
import { StatusBadge } from '../components/StatusBadge';

export const EventDetailPage: React.FC = () => {
  const { eventId = '' } = useParams();
  const [event, setEvent] = useState<EventDto | null>(null);
  const [shows, setShows] = useState<ShowDto[]>([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    let active = true;
    setLoading(true);
    Promise.all([fetchEventById(eventId), fetchShows({ event_id: eventId })])
      .then(([ev, sh]) => {
        if (!active) return;
        setEvent(ev);
        setShows(sh.items);
      })
      .catch((err: unknown) => {
        if (!active) return;
        setError(err instanceof Error ? err.message : 'Unable to load event details');
      })
      .finally(() => {
        if (active) setLoading(false);
      });
    return () => {
      active = false;
    };
  }, [eventId]);

  if (loading) return <div className="card">Loading event &amp; shows...</div>;
  if (error || !event) {
    return (
      <div className="card" style={{ borderColor: 'var(--status-danger)' }}>
        <StatusBadge tone="danger" label="Error" />
        <p style={{ color: 'var(--text-secondary)' }}>{error ?? 'Event not found'}</p>
        <Link to="/events" className="btn btn-ghost">
          Back to Events
        </Link>
      </div>
    );
  }

  return (
    <div className="grid" style={{ gap: 'var(--space-lg)' }}>
      <div className="card">
        <StatusBadge tone="info" label={event.category ?? 'EVENT'} />
        <h2 style={{ margin: '0.6rem 0 0.4rem' }}>{event.title}</h2>
        <p style={{ color: 'var(--text-secondary)' }}>{event.description}</p>
        <div style={{ fontSize: '0.85rem', color: 'var(--text-muted)' }}>
          Duration: {event.duration_mins} mins • Language: {event.language}
        </div>
      </div>

      <div className="card">
        <h3 style={{ marginTop: 0 }}>Available Shows</h3>
        {shows.length === 0 ? (
          <p style={{ color: 'var(--text-secondary)', marginBottom: 0 }}>
            No published shows scheduled yet.
          </p>
        ) : (
          <div className="grid grid-3">
            {shows.map((s) => (
              <div key={s.id} className="card" style={{ backgroundColor: 'var(--bg-surface-elevated)' }}>
                <div style={{ fontWeight: 700 }}>
                  {new Date(s.start_time_epoch * 1000).toLocaleString()}
                </div>
                <div style={{ color: 'var(--text-secondary)', fontSize: '0.88rem', margin: '0.35rem 0 0.85rem' }}>
                  Base Price: {formatMoney(s.base_price_minor, s.currency)}
                </div>
                <Link to={`/shows/${s.id}/seats`} className="btn btn-primary">
                  Choose Seats
                </Link>
              </div>
            ))}
          </div>
        )}
      </div>
    </div>
  );
};
