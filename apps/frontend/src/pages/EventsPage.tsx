import React, { useCallback, useEffect, useState } from 'react';
import { Link } from 'react-router-dom';
import { fetchEvents } from '../api/catalog';
import { EventDto } from '../api/types';
import { StatusBadge } from '../components/StatusBadge';

export const EventsPage: React.FC = () => {
  const [events, setEvents] = useState<EventDto[]>([]);
  const [query, setQuery] = useState('');
  const [category, setCategory] = useState('');
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState<string | null>(null);

  const load = useCallback(async () => {
    setLoading(true);
    setError(null);
    try {
      const res = await fetchEvents({ q: query || undefined, category: category || undefined });
      setEvents(res.items);
    } catch (err: unknown) {
      setError(err instanceof Error ? err.message : 'Failed to load events from backend');
    } finally {
      setLoading(false);
    }
  }, [category, query]);

  useEffect(() => {
    void load();
  }, [load]);

  return (
    <div className="grid" style={{ gap: 'var(--space-lg)' }}>
      <div className="card" style={{ display: 'flex', gap: 'var(--space-md)', flexWrap: 'wrap', alignItems: 'end' }}>
        <div className="field" style={{ flex: '1 1 240px' }}>
          <label htmlFor="event-search">Search Events</label>
          <input
            id="event-search"
            className="input"
            placeholder="Search by title..."
            value={query}
            onChange={(e) => setQuery(e.target.value)}
          />
        </div>
        <div className="field" style={{ width: '180px' }}>
          <label htmlFor="event-category">Category</label>
          <select
            id="event-category"
            className="select"
            value={category}
            onChange={(e) => setCategory(e.target.value)}
          >
            <option value="">All Categories</option>
            <option value="MOVIE">Movies</option>
            <option value="CONCERT">Concerts</option>
            <option value="THEATER">Theater</option>
            <option value="SPORTS">Sports</option>
          </select>
        </div>
        <button type="button" className="btn btn-primary" onClick={() => void load()}>
          Search
        </button>
      </div>

      {loading && <div className="card">Loading events...</div>}

      {!loading && error && (
        <div className="card" style={{ borderColor: 'var(--status-danger)' }}>
          <StatusBadge tone="danger" label="API Error" />
          <p style={{ color: 'var(--text-secondary)' }}>{error}</p>
          <button type="button" className="btn btn-ghost" onClick={() => void load()}>
            Retry
          </button>
        </div>
      )}

      {!loading && !error && events.length === 0 && (
        <div className="card">
          <StatusBadge tone="neutral" label="No Events Found" />
          <p style={{ color: 'var(--text-secondary)', marginBottom: 0 }}>
            No active events match your current filters.
          </p>
        </div>
      )}

      {!loading && !error && events.length > 0 && (
        <div className="grid grid-3">
          {events.map((ev) => (
            <article key={ev.id} className="card" style={{ display: 'flex', flexDirection: 'column', justifyContent: 'space-between', gap: 'var(--space-md)' }}>
              <div>
                <StatusBadge tone="info" label={ev.category ?? 'EVENT'} />
                <h3 style={{ margin: '0.6rem 0 0.35rem' }}>{ev.title}</h3>
                <p style={{ color: 'var(--text-secondary)', fontSize: '0.9rem', margin: 0 }}>
                  {ev.description}
                </p>
              </div>
              <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center' }}>
                <span style={{ fontSize: '0.82rem', color: 'var(--text-muted)' }}>
                  {ev.duration_mins} mins • {ev.language}
                </span>
                <Link to={`/events/${ev.id}`} className="btn btn-primary">
                  Select Show
                </Link>
              </div>
            </article>
          ))}
        </div>
      )}
    </div>
  );
};
