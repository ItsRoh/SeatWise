import React from 'react';
import { Link } from 'react-router-dom';
import { StatusBadge } from '../components/StatusBadge';

export const HomePage: React.FC = () => {
  return (
    <div className="grid" style={{ gap: 'var(--space-xl)' }}>
      <section
        className="card"
        style={{
          padding: 'var(--space-xl)',
          background:
            'linear-gradient(135deg, rgba(15, 22, 41, 0.96), rgba(23, 33, 59, 0.92))',
          borderColor: 'var(--border-strong)',
        }}
      >
        <StatusBadge tone="info" label="Live Event Ticketing" />
        <h1
          style={{
            margin: 'var(--space-md) 0 var(--space-sm)',
            fontSize: 'clamp(1.85rem, 3.4vw, 2.75rem)',
            lineHeight: 1.15,
          }}
        >
          Book Live Events, Movies &amp; Concerts with Zero Double-Booking
        </h1>
        <p style={{ color: 'var(--text-secondary)', maxWidth: '66ch', margin: '0 0 var(--space-lg)' }}>
          Interactive seat maps, atomic 5-minute seat holds backed by PostgreSQL transactions,
          idempotent checkout, and instant digital tickets.
        </p>
        <div style={{ display: 'flex', gap: 'var(--space-md)', flexWrap: 'wrap' }}>
          <Link to="/events" className="btn btn-primary">
            Explore Events
          </Link>
          <Link to="/register" className="btn btn-ghost">
            Create Free Account
          </Link>
        </div>
      </section>

      <section className="grid grid-3">
        <article className="card">
          <h3 style={{ marginTop: 0 }}>5-Minute Atomic Holds</h3>
          <p style={{ color: 'var(--text-secondary)', marginBottom: 0 }}>
            Selected seats are locked atomically across concurrent requests with a live checkout
            countdown timer.
          </p>
        </article>
        <article className="card">
          <h3 style={{ marginTop: 0 }}>Idempotent Mock Checkout</h3>
          <p style={{ color: 'var(--text-secondary)', marginBottom: 0 }}>
            Pay via simulated UPI or Card gateways with automatic retry protection and instant
            refunds on cancellation.
          </p>
        </article>
        <article className="card">
          <h3 style={{ marginTop: 0 }}>Organizer &amp; Admin Portals</h3>
          <p style={{ color: 'var(--text-secondary)', marginBottom: 0 }}>
            Manage venues, auditorium seat layouts, shows, occupancy analytics, and system health
            from dedicated workspaces.
          </p>
        </article>
      </section>
    </div>
  );
};
