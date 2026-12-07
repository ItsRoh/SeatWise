import React, { useMemo } from 'react';
import { formatMoney, SeatCategory, ShowSeatDto } from '../api/types';

interface SeatMapProps {
  seats: ShowSeatDto[];
  selectedSeatIds: string[];
  onToggleSeat: (seat: ShowSeatDto) => void;
  maxSelectable?: number;
}

function getTierColor(section?: SeatCategory): string {
  switch (section) {
    case 'VIP':
      return 'var(--tier-vip)';
    case 'PREMIUM':
      return 'var(--tier-premium)';
    default:
      return 'var(--tier-regular)';
  }
}

export const SeatMap: React.FC<SeatMapProps> = ({
  seats,
  selectedSeatIds,
  onToggleSeat,
  maxSelectable = 10,
}) => {
  const rows = useMemo(() => {
    const grouped = new Map<string, ShowSeatDto[]>();
    for (const s of seats) {
      const rowKey = s.row_label ?? s.label.split('-')[0] ?? 'A';
      const list = grouped.get(rowKey) ?? [];
      list.push(s);
      grouped.set(rowKey, list);
    }
    return Array.from(grouped.entries());
  }, [seats]);

  const selectedSet = useMemo(() => new Set(selectedSeatIds), [selectedSeatIds]);

  return (
    <div style={{ display: 'flex', flexDirection: 'column', gap: 'var(--space-lg)' }}>
      {/* Screen indicator */}
      <div
        style={{
          textAlign: 'center',
          padding: '0.5rem',
          borderBottom: '3px solid var(--accent-secondary)',
          borderRadius: '0 0 50% 50%',
          color: 'var(--text-secondary)',
          fontSize: '0.78rem',
          letterSpacing: '0.18em',
          textTransform: 'uppercase',
          maxWidth: '520px',
          width: '100%',
          margin: '0 auto',
        }}
      >
        Stage / Screen This Way
      </div>

      {/* Legend */}
      <div
        style={{
          display: 'flex',
          flexWrap: 'wrap',
          gap: 'var(--space-md)',
          justifyContent: 'center',
          fontSize: '0.82rem',
          color: 'var(--text-secondary)',
        }}
      >
        <span>● Available (Border = VIP / Premium / Regular)</span>
        <span style={{ color: '#a5b4fc' }}>■ Selected</span>
        <span style={{ color: 'var(--status-warning)' }}>◐ Held by Another User</span>
        <span style={{ color: 'var(--text-muted)' }}>✕ Booked</span>
        <span style={{ color: 'var(--status-danger)' }}>⊘ Unavailable</span>
      </div>

      {/* Seat Grid */}
      <div style={{ display: 'flex', flexDirection: 'column', gap: '0.65rem', alignItems: 'center', overflowX: 'auto' }}>
        {rows.map(([rowLabel, rowSeats]) => (
          <div key={rowLabel} style={{ display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
            <span
              style={{
                width: '28px',
                fontWeight: 700,
                color: 'var(--text-muted)',
                fontFamily: 'var(--font-mono)',
                fontSize: '0.85rem',
              }}
            >
              {rowLabel}
            </span>
            <div style={{ display: 'flex', gap: '0.45rem', flexWrap: 'wrap' }}>
              {rowSeats.map((seat) => {
                const isSelected = selectedSet.has(seat.seat_id);
                const isAvailable = seat.status === 'AVAILABLE';
                const isHeld = seat.status === 'RESERVED';
                const isBooked = seat.status === 'BOOKED';
                const isBlocked = seat.status === 'BLOCKED' || seat.status === 'UNAVAILABLE';
                const disabled = !isAvailable && !isSelected;

                let bg = 'var(--bg-surface-elevated)';
                let border = `2px solid ${getTierColor(seat.section)}`;
                let color = 'var(--text-primary)';

                if (isSelected) {
                  bg = 'var(--accent-primary)';
                  border = '2px solid #c7d2fe';
                  color = '#ffffff';
                } else if (isHeld) {
                  bg = 'rgba(245, 158, 11, 0.14)';
                  border = '2px dashed var(--status-warning)';
                  color = '#fbbf24';
                } else if (isBooked) {
                  bg = 'rgba(100, 116, 139, 0.15)';
                  border = '2px solid var(--border-subtle)';
                  color = 'var(--text-muted)';
                } else if (isBlocked) {
                  bg = 'rgba(239, 68, 68, 0.12)';
                  border = '2px solid rgba(239, 68, 68, 0.5)';
                  color = '#fca5a5';
                }

                const statusText = isSelected
                  ? 'Selected'
                  : isAvailable
                  ? 'Available'
                  : isHeld
                  ? 'Held by another user'
                  : isBooked
                  ? 'Booked'
                  : 'Temporarily unavailable';

                return (
                  <button
                    key={seat.seat_id}
                    type="button"
                    disabled={disabled || (!isSelected && selectedSeatIds.length >= maxSelectable)}
                    aria-pressed={isSelected}
                    aria-label={`Seat ${seat.label}, ${seat.section ?? 'REGULAR'}, ${formatMoney(seat.price_minor, seat.currency)}, ${statusText}`}
                    title={`${seat.label} (${seat.section ?? 'REGULAR'}) • ${formatMoney(seat.price_minor, seat.currency)} • ${statusText}`}
                    onClick={() => onToggleSeat(seat)}
                    style={{
                      minWidth: '46px',
                      height: '40px',
                      padding: '0 0.45rem',
                      borderRadius: 'var(--radius-sm)',
                      backgroundColor: bg,
                      border,
                      color,
                      fontFamily: 'var(--font-mono)',
                      fontSize: '0.78rem',
                      fontWeight: 600,
                      cursor: disabled ? 'not-allowed' : 'pointer',
                    }}
                  >
                    {seat.label}
                  </button>
                );
              })}
            </div>
          </div>
        ))}
      </div>
    </div>
  );
};
