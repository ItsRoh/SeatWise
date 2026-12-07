import React, { useEffect, useState } from 'react';
import { Link, useNavigate, useParams } from 'react-router-dom';
import { fetchOrganizerAnalytics, fetchOrganizerBookings } from '../api/bookings';
import { createAuditorium, createEvent, createShow, fetchEventById, fetchEvents, fetchShows, updateEvent } from '../api/catalog';
import { BookingDto, EventDto, formatMoney, OrganizerAnalyticsDto, ShowDto } from '../api/types';
import { bookingStatusTone, StatusBadge } from '../components/StatusBadge';
import { useAuth } from '../context/AuthContext';

export const OrganizerDashboardPage: React.FC = () => {
  const { accessToken } = useAuth();
  const [analytics, setAnalytics] = useState<OrganizerAnalyticsDto | null>(null);
  const [events, setEvents] = useState<EventDto[]>([]);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    void fetchEvents({ limit: 10 })
      .then((res) => setEvents(res.items))
      .catch(() => undefined);

    if (accessToken) {
      void fetchOrganizerAnalytics(accessToken)
        .then(setAnalytics)
        .catch((err: unknown) =>
          setError(err instanceof Error ? err.message : 'Unable to load analytics')
        );
    }
  }, [accessToken]);

  return (
    <div className="grid" style={{ gap: 'var(--space-lg)' }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: 'var(--space-md)' }}>
        <h2 style={{ margin: 0 }}>Organizer Workspace</h2>
        <div style={{ display: 'flex', gap: 'var(--space-sm)', flexWrap: 'wrap' }}>
          <Link to="/organizer/events/new" className="btn btn-primary">Create Event</Link>
          <Link to="/organizer/shows" className="btn btn-ghost">Manage Shows</Link>
          <Link to="/organizer/auditoriums" className="btn btn-ghost">Seat Layouts</Link>
          <Link to="/organizer/bookings" className="btn btn-ghost">View Bookings</Link>
        </div>
      </div>

      {error && <div className="card" style={{ borderColor: 'var(--status-danger)' }}>{error}</div>}

      <div className="grid grid-4">
        <div className="card">
          <div style={{ color: 'var(--text-secondary)', fontSize: '0.82rem' }}>Total Revenue</div>
          <div style={{ fontSize: '1.5rem', fontWeight: 700 }}>
            {analytics ? formatMoney(analytics.total_revenue_minor, analytics.currency) : '—'}
          </div>
        </div>
        <div className="card">
          <div style={{ color: 'var(--text-secondary)', fontSize: '0.82rem' }}>Total Bookings</div>
          <div style={{ fontSize: '1.5rem', fontWeight: 700 }}>{analytics?.total_bookings ?? '—'}</div>
        </div>
        <div className="card">
          <div style={{ color: 'var(--text-secondary)', fontSize: '0.82rem' }}>Occupancy</div>
          <div style={{ fontSize: '1.5rem', fontWeight: 700 }}>
            {analytics ? `${analytics.occupancy_percent.toFixed(1)}%` : '—'}
          </div>
        </div>
        <div className="card">
          <div style={{ color: 'var(--text-secondary)', fontSize: '0.82rem' }}>Cancellations</div>
          <div style={{ fontSize: '1.5rem', fontWeight: 700 }}>{analytics?.cancellations ?? '—'}</div>
        </div>
      </div>

      <div className="card">
        <h3 style={{ marginTop: 0 }}>Managed Events</h3>
        {events.length === 0 ? (
          <p style={{ color: 'var(--text-secondary)', marginBottom: 0 }}>No events found.</p>
        ) : (
          <div className="table-wrap">
            <table>
              <thead>
                <tr><th>Title</th><th>Category</th><th>Duration</th><th>Action</th></tr>
              </thead>
              <tbody>
                {events.map((ev) => (
                  <tr key={ev.id}>
                    <td>{ev.title}</td>
                    <td>{ev.category ?? 'EVENT'}</td>
                    <td>{ev.duration_mins}m</td>
                    <td><Link to={`/organizer/events/${ev.id}/edit`} className="btn btn-ghost">Edit</Link></td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </div>
    </div>
  );
};

export const EventFormPage: React.FC = () => {
  const { eventId } = useParams();
  const isEdit = Boolean(eventId);
  const { accessToken } = useAuth();
  const navigate = useNavigate();

  const [title, setTitle] = useState('');
  const [category, setCategory] = useState('MOVIE');
  const [description, setDescription] = useState('');
  const [durationMins, setDurationMins] = useState(120);
  const [language, setLanguage] = useState('English');
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    if (isEdit && eventId) {
      void fetchEventById(eventId).then((ev) => {
        setTitle(ev.title);
        setCategory(ev.category ?? 'MOVIE');
        setDescription(ev.description);
        setDurationMins(ev.duration_mins);
        setLanguage(ev.language);
      });
    }
  }, [eventId, isEdit]);

  const handleSubmit = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!accessToken) {
      setError('Sign in as Organizer or Admin to save events.');
      return;
    }
    try {
      if (isEdit && eventId) {
        await updateEvent(accessToken, eventId, {
          title, category, description, duration_mins: durationMins, language,
        });
      } else {
        await createEvent(accessToken, {
          title, category, description, duration_mins: durationMins, language,
        });
      }
      navigate('/organizer');
    } catch (err: unknown) {
      setError(err instanceof Error ? err.message : 'Unable to save event');
    }
  };

  return (
    <form className="card grid" style={{ maxWidth: '620px', gap: 'var(--space-md)' }} onSubmit={(e) => void handleSubmit(e)}>
      <h2 style={{ margin: 0 }}>{isEdit ? 'Edit Event' : 'Create New Event'}</h2>
      {error && <div role="alert" style={{ color: '#fca5a5' }}>{error}</div>}
      <div className="field">
        <label htmlFor="ev-title">Title</label>
        <input id="ev-title" className="input" required value={title} onChange={(e) => setTitle(e.target.value)} />
      </div>
      <div className="grid grid-2">
        <div className="field">
          <label htmlFor="ev-cat">Category</label>
          <select id="ev-cat" className="select" value={category} onChange={(e) => setCategory(e.target.value)}>
            <option value="MOVIE">MOVIE</option>
            <option value="CONCERT">CONCERT</option>
            <option value="THEATER">THEATER</option>
            <option value="SPORTS">SPORTS</option>
          </select>
        </div>
        <div className="field">
          <label htmlFor="ev-dur">Duration (mins)</label>
          <input id="ev-dur" className="input" type="number" min={1} value={durationMins} onChange={(e) => setDurationMins(Number(e.target.value))} />
        </div>
      </div>
      <div className="field">
        <label htmlFor="ev-lang">Language</label>
        <input id="ev-lang" className="input" required value={language} onChange={(e) => setLanguage(e.target.value)} />
      </div>
      <div className="field">
        <label htmlFor="ev-desc">Description</label>
        <textarea id="ev-desc" className="textarea" rows={3} required value={description} onChange={(e) => setDescription(e.target.value)} />
      </div>
      <button type="submit" className="btn btn-primary">{isEdit ? 'Update Event' : 'Create Event'}</button>
    </form>
  );
};

export const ManageShowsPage: React.FC = () => {
  const { accessToken } = useAuth();
  const [shows, setShows] = useState<ShowDto[]>([]);
  const [eventId, setEventId] = useState('');
  const [auditoriumId, setAuditoriumId] = useState('');
  const [basePriceMinor, setBasePriceMinor] = useState(40000);
  const [message, setMessage] = useState<string | null>(null);

  useEffect(() => {
    void fetchShows().then((r) => setShows(r.items)).catch(() => undefined);
  }, []);

  const handleCreate = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!accessToken) return;
    try {
      const start = new Date(Date.now() + 24 * 3600 * 1000).toISOString();
      const end = new Date(Date.now() + 27 * 3600 * 1000).toISOString();
      await createShow(accessToken, {
        event_id: eventId,
        auditorium_id: auditoriumId,
        start_time: start,
        end_time: end,
        base_price_minor: basePriceMinor,
        currency: 'INR',
      });
      setMessage('Show scheduled.');
    } catch (err: unknown) {
      setMessage(err instanceof Error ? err.message : 'Failed to schedule show');
    }
  };

  return (
    <div className="grid" style={{ gap: 'var(--space-lg)' }}>
      <form className="card grid" style={{ gap: 'var(--space-md)' }} onSubmit={(e) => void handleCreate(e)}>
        <h2 style={{ margin: 0 }}>Schedule Show</h2>
        {message && <div>{message}</div>}
        <div className="grid grid-3">
          <div className="field">
            <label htmlFor="sh-ev">Event ID</label>
            <input id="sh-ev" className="input" required value={eventId} onChange={(e) => setEventId(e.target.value)} />
          </div>
          <div className="field">
            <label htmlFor="sh-au">Auditorium ID</label>
            <input id="sh-au" className="input" required value={auditoriumId} onChange={(e) => setAuditoriumId(e.target.value)} />
          </div>
          <div className="field">
            <label htmlFor="sh-pr">Base Price (minor units)</label>
            <input id="sh-pr" className="input" type="number" min={100} value={basePriceMinor} onChange={(e) => setBasePriceMinor(Number(e.target.value))} />
          </div>
        </div>
        <button type="submit" className="btn btn-primary" style={{ justifySelf: 'start' }}>Schedule Show</button>
      </form>

      <div className="card">
        <h3 style={{ marginTop: 0 }}>Published Shows</h3>
        {shows.length === 0 ? <p style={{ color: 'var(--text-secondary)' }}>No shows found.</p> : (
          <div className="table-wrap">
            <table>
              <thead><tr><th>Show ID</th><th>Event ID</th><th>Base Price</th></tr></thead>
              <tbody>
                {shows.map((s) => (
                  <tr key={s.id}>
                    <td>{s.id}</td>
                    <td>{s.event_id}</td>
                    <td>{formatMoney(s.base_price_minor, s.currency)}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </div>
    </div>
  );
};

export const ManageAuditoriumsPage: React.FC = () => {
  const { accessToken } = useAuth();
  const [venueId, setVenueId] = useState('');
  const [name, setName] = useState('Audi 1');
  const [rowsCount, setRowsCount] = useState(5);
  const [seatsPerRow, setSeatsPerRow] = useState(8);
  const [status, setStatus] = useState<string | null>(null);

  const handleSubmit = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!accessToken) {
      setStatus('Sign in as Organizer to save auditorium layout.');
      return;
    }
    const rows = Array.from({ length: rowsCount }, (_, idx) => ({
      row_label: String.fromCharCode(65 + idx),
      seat_count: seatsPerRow,
      section: idx === 0 ? 'VIP' : idx === 1 ? 'PREMIUM' : 'REGULAR',
      price_multiplier: idx === 0 ? 1.5 : idx === 1 ? 1.25 : 1.0,
    }));
    try {
      const res = await createAuditorium(accessToken, venueId, { name, rows });
      setStatus(`Created auditorium ${res.name}`);
    } catch (err: unknown) {
      setStatus(err instanceof Error ? err.message : 'Unable to create auditorium');
    }
  };

  return (
    <form className="card grid" style={{ maxWidth: '620px', gap: 'var(--space-md)' }} onSubmit={(e) => void handleSubmit(e)}>
      <h2 style={{ margin: 0 }}>Auditorium &amp; Seat Layout Builder</h2>
      {status && <div>{status}</div>}
      <div className="field">
        <label htmlFor="au-venue">Venue ID</label>
        <input id="au-venue" className="input" required value={venueId} onChange={(e) => setVenueId(e.target.value)} />
      </div>
      <div className="field">
        <label htmlFor="au-name">Auditorium Name</label>
        <input id="au-name" className="input" required value={name} onChange={(e) => setName(e.target.value)} />
      </div>
      <div className="grid grid-2">
        <div className="field">
          <label htmlFor="au-rows">Rows</label>
          <input id="au-rows" className="input" type="number" min={1} max={20} value={rowsCount} onChange={(e) => setRowsCount(Number(e.target.value))} />
        </div>
        <div className="field">
          <label htmlFor="au-cols">Seats per Row</label>
          <input id="au-cols" className="input" type="number" min={1} max={30} value={seatsPerRow} onChange={(e) => setSeatsPerRow(Number(e.target.value))} />
        </div>
      </div>
      <button type="submit" className="btn btn-primary">Create Seat Layout</button>
    </form>
  );
};

export const OrganizerBookingsPage: React.FC = () => {
  const { accessToken } = useAuth();
  const [bookings, setBookings] = useState<BookingDto[]>([]);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    if (!accessToken) return;
    fetchOrganizerBookings(accessToken)
      .then((r) => setBookings(r.items))
      .catch((err: unknown) =>
        setError(err instanceof Error ? err.message : 'Unable to load organizer bookings')
      );
  }, [accessToken]);

  return (
    <div className="card">
      <h2 style={{ marginTop: 0 }}>Show Bookings</h2>
      {error && <p style={{ color: '#fca5a5' }}>{error}</p>}
      {bookings.length === 0 ? (
        <p style={{ color: 'var(--text-secondary)' }}>No bookings recorded yet.</p>
      ) : (
        <div className="table-wrap">
          <table>
            <thead><tr><th>Booking</th><th>Show</th><th>Amount</th><th>Status</th></tr></thead>
            <tbody>
              {bookings.map((b) => (
                <tr key={b.id}>
                  <td>{b.id.slice(0, 8)}</td>
                  <td>{b.show_id.slice(0, 8)}</td>
                  <td>{formatMoney(b.total_amount_minor, b.currency)}</td>
                  <td><StatusBadge tone={bookingStatusTone(b.status)} label={b.status} /></td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
    </div>
  );
};
