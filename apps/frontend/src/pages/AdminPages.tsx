import React, { useEffect, useState } from 'react';
import { Link } from 'react-router-dom';
import { fetchAdminBookings, fetchAdminPayments, fetchAdminUsers } from '../api/bookings';
import { fetchEvents } from '../api/catalog';
import { fetchReadiness, ReadinessResponse } from '../api/health';
import { BookingDto, EventDto, formatMoney, PaymentDto, UserProfile } from '../api/types';
import { bookingStatusTone, StatusBadge } from '../components/StatusBadge';
import { useAuth } from '../context/AuthContext';

export const AdminOverviewPage: React.FC = () => {
  const [readiness, setReadiness] = useState<ReadinessResponse | null>(null);

  useEffect(() => {
    void fetchReadiness().then(setReadiness).catch(() => undefined);
  }, []);

  return (
    <div className="grid" style={{ gap: 'var(--space-lg)' }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: 'var(--space-md)' }}>
        <h2 style={{ margin: 0 }}>Admin System Overview</h2>
        <div style={{ display: 'flex', gap: 'var(--space-sm)', flexWrap: 'wrap' }}>
          <Link to="/admin/users" className="btn btn-ghost">Users</Link>
          <Link to="/admin/events" className="btn btn-ghost">Events</Link>
          <Link to="/admin/bookings" className="btn btn-ghost">Bookings</Link>
          <Link to="/admin/payments" className="btn btn-ghost">Payments</Link>
          <Link to="/health" className="btn btn-primary">Live Health</Link>
        </div>
      </div>

      <div className="grid grid-3">
        <div className="card">
          <h3 style={{ marginTop: 0 }}>PostgreSQL</h3>
          <StatusBadge
            tone={readiness?.dependencies.postgres.healthy ? 'success' : 'warning'}
            label={readiness?.dependencies.postgres.healthy ? 'HEALTHY' : 'UNAVAILABLE'}
          />
        </div>
        <div className="card">
          <h3 style={{ marginTop: 0 }}>Redis</h3>
          <StatusBadge
            tone={readiness?.dependencies.redis.healthy ? 'success' : 'warning'}
            label={readiness?.dependencies.redis.healthy ? 'HEALTHY' : 'UNAVAILABLE'}
          />
        </div>
        <div className="card">
          <h3 style={{ marginTop: 0 }}>Kafka</h3>
          <StatusBadge
            tone={readiness?.dependencies.kafka.healthy ? 'success' : 'warning'}
            label={readiness?.dependencies.kafka.healthy ? 'HEALTHY' : 'UNAVAILABLE'}
          />
        </div>
      </div>
    </div>
  );
};

export const AdminUsersPage: React.FC = () => {
  const { accessToken } = useAuth();
  const [users, setUsers] = useState<UserProfile[]>([]);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    if (!accessToken) return;
    fetchAdminUsers(accessToken)
      .then((r) => setUsers(r.items))
      .catch((err: unknown) => setError(err instanceof Error ? err.message : 'Unable to load users'));
  }, [accessToken]);

  return (
    <div className="card">
      <h2 style={{ marginTop: 0 }}>User Management</h2>
      {error && <p style={{ color: '#fca5a5' }}>{error}</p>}
      {users.length === 0 ? <p style={{ color: 'var(--text-secondary)' }}>No users returned.</p> : (
        <div className="table-wrap">
          <table>
            <thead><tr><th>Name</th><th>Email</th><th>Role</th></tr></thead>
            <tbody>
              {users.map((u) => (
                <tr key={u.id}><td>{u.full_name}</td><td>{u.email}</td><td>{u.role}</td></tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
    </div>
  );
};

export const AdminEventsPage: React.FC = () => {
  const [events, setEvents] = useState<EventDto[]>([]);

  useEffect(() => {
    void fetchEvents({ limit: 50 }).then((r) => setEvents(r.items)).catch(() => undefined);
  }, []);

  return (
    <div className="card">
      <h2 style={{ marginTop: 0 }}>Event Management</h2>
      {events.length === 0 ? <p style={{ color: 'var(--text-secondary)' }}>No events found.</p> : (
        <div className="table-wrap">
          <table>
            <thead><tr><th>Title</th><th>Category</th><th>Duration</th></tr></thead>
            <tbody>
              {events.map((e) => (
                <tr key={e.id}><td>{e.title}</td><td>{e.category ?? 'EVENT'}</td><td>{e.duration_mins}m</td></tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
    </div>
  );
};

export const AdminBookingsPage: React.FC = () => {
  const { accessToken } = useAuth();
  const [bookings, setBookings] = useState<BookingDto[]>([]);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    if (!accessToken) return;
    fetchAdminBookings(accessToken)
      .then((r) => setBookings(r.items))
      .catch((err: unknown) => setError(err instanceof Error ? err.message : 'Unable to load bookings'));
  }, [accessToken]);

  return (
    <div className="card">
      <h2 style={{ marginTop: 0 }}>Booking Monitoring</h2>
      {error && <p style={{ color: '#fca5a5' }}>{error}</p>}
      {bookings.length === 0 ? <p style={{ color: 'var(--text-secondary)' }}>No bookings found.</p> : (
        <div className="table-wrap">
          <table>
            <thead><tr><th>ID</th><th>Status</th><th>Amount</th></tr></thead>
            <tbody>
              {bookings.map((b) => (
                <tr key={b.id}>
                  <td>{b.id.slice(0, 8)}</td>
                  <td><StatusBadge tone={bookingStatusTone(b.status)} label={b.status} /></td>
                  <td>{formatMoney(b.total_amount_minor, b.currency)}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
    </div>
  );
};

export const AdminPaymentsPage: React.FC = () => {
  const { accessToken } = useAuth();
  const [payments, setPayments] = useState<PaymentDto[]>([]);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    if (!accessToken) return;
    fetchAdminPayments(accessToken)
      .then((r) => setPayments(r.items))
      .catch((err: unknown) => setError(err instanceof Error ? err.message : 'Unable to load payments'));
  }, [accessToken]);

  return (
    <div className="card">
      <h2 style={{ marginTop: 0 }}>Payment Monitoring</h2>
      {error && <p style={{ color: '#fca5a5' }}>{error}</p>}
      {payments.length === 0 ? <p style={{ color: 'var(--text-secondary)' }}>No payments found.</p> : (
        <div className="table-wrap">
          <table>
            <thead><tr><th>Payment ID</th><th>Booking ID</th><th>Status</th></tr></thead>
            <tbody>
              {payments.map((p) => (
                <tr key={p.id}>
                  <td>{p.id.slice(0, 8)}</td>
                  <td>{p.booking_id.slice(0, 8)}</td>
                  <td>{p.status ?? 'RECORDED'}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
    </div>
  );
};
