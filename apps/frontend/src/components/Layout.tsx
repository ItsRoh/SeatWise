import React from 'react';
import { Link, NavLink, useNavigate } from 'react-router-dom';
import { useAuth } from '../context/AuthContext';

export const Layout: React.FC<{ children: React.ReactNode }> = ({ children }) => {
  const { user, logout } = useAuth();
  const navigate = useNavigate();

  const navLinkStyle = ({ isActive }: { isActive: boolean }): React.CSSProperties => ({
    padding: '0.45rem 0.8rem',
    borderRadius: 'var(--radius-sm)',
    color: isActive ? 'var(--text-primary)' : 'var(--text-secondary)',
    backgroundColor: isActive ? 'var(--bg-surface-elevated)' : 'transparent',
    fontWeight: 500,
    fontSize: '0.9rem',
  });

  return (
    <div style={{ minHeight: '100vh', display: 'flex', flexDirection: 'column' }}>
      <header
        style={{
          borderBottom: '1px solid var(--border-subtle)',
          backgroundColor: 'rgba(15, 22, 41, 0.92)',
          backdropFilter: 'blur(10px)',
          position: 'sticky',
          top: 0,
          zIndex: 30,
        }}
      >
        <div
          className="container"
          style={{
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'space-between',
            minHeight: '66px',
            gap: 'var(--space-md)',
            flexWrap: 'wrap',
          }}
        >
          <Link to="/" style={{ fontWeight: 800, fontSize: '1.25rem', letterSpacing: '-0.02em' }}>
            <span style={{ color: 'var(--accent-secondary)' }}>Seat</span>Wise
          </Link>

          <nav aria-label="Main navigation" style={{ display: 'flex', alignItems: 'center', gap: 'var(--space-xs)', flexWrap: 'wrap' }}>
            <NavLink to="/events" style={navLinkStyle}>
              Events
            </NavLink>
            {user && (
              <NavLink to="/bookings" style={navLinkStyle}>
                My Bookings
              </NavLink>
            )}
            <NavLink to="/organizer" style={navLinkStyle}>
              Organizer
            </NavLink>
            <NavLink to="/admin" style={navLinkStyle}>
              Admin
            </NavLink>
            <NavLink to="/health" style={navLinkStyle}>
              Health
            </NavLink>
          </nav>

          <div style={{ display: 'flex', alignItems: 'center', gap: 'var(--space-sm)' }}>
            {user ? (
              <>
                <span style={{ fontSize: '0.85rem', color: 'var(--text-secondary)' }}>
                  {user.full_name} ({user.role})
                </span>
                <button
                  type="button"
                  className="btn btn-ghost"
                  onClick={() => {
                    void logout().then(() => navigate('/login'));
                  }}
                >
                  Logout
                </button>
              </>
            ) : (
              <>
                <Link to="/login" className="btn btn-ghost">
                  Sign In
                </Link>
                <Link to="/register" className="btn btn-primary">
                  Create Account
                </Link>
              </>
            )}
          </div>
        </div>
      </header>

      <main style={{ flex: 1, padding: 'var(--space-xl) 0' }}>
        <div className="container">{children}</div>
      </main>

      <footer
        style={{
          borderTop: '1px solid var(--border-subtle)',
          padding: 'var(--space-lg) 0',
          color: 'var(--text-muted)',
          fontSize: '0.85rem',
        }}
      >
        <div className="container" style={{ display: 'flex', justifyContent: 'space-between', flexWrap: 'wrap', gap: 'var(--space-sm)' }}>
          <span>SeatWise — Distributed Ticket Booking &amp; Reservation System</span>
          <span>PostgreSQL Source of Truth • 5-Min Atomic Holds • Idempotent Checkout</span>
        </div>
      </footer>
    </div>
  );
};
