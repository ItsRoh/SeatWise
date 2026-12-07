import React from 'react';
import { BookingStatus } from '../api/types';

interface StatusBadgeProps {
  tone: 'success' | 'warning' | 'danger' | 'info' | 'neutral';
  label: string;
}

const TONE_COLORS: Record<StatusBadgeProps['tone'], { bg: string; fg: string }> = {
  success: { bg: 'rgba(16, 185, 129, 0.16)', fg: '#34d399' },
  warning: { bg: 'rgba(245, 158, 11, 0.16)', fg: '#fbbf24' },
  danger: { bg: 'rgba(239, 68, 68, 0.16)', fg: '#f87171' },
  info: { bg: 'rgba(56, 189, 248, 0.16)', fg: '#38bdf8' },
  neutral: { bg: 'rgba(148, 163, 184, 0.16)', fg: '#cbd5e1' },
};

export const StatusBadge: React.FC<StatusBadgeProps> = ({ tone, label }) => {
  const palette = TONE_COLORS[tone];
  return (
    <span
      style={{
        display: 'inline-flex',
        alignItems: 'center',
        padding: '0.22rem 0.65rem',
        borderRadius: '9999px',
        fontSize: '0.75rem',
        fontWeight: 600,
        letterSpacing: '0.02em',
        backgroundColor: palette.bg,
        color: palette.fg,
      }}
    >
      {label}
    </span>
  );
};

export function bookingStatusTone(status: BookingStatus): StatusBadgeProps['tone'] {
  switch (status) {
    case 'CONFIRMED':
      return 'success';
    case 'HELD':
    case 'PAYMENT_PENDING':
    case 'REFUND_PENDING':
      return 'warning';
    case 'PAYMENT_FAILED':
    case 'EXPIRED':
    case 'CANCELLED':
      return 'danger';
    case 'REFUNDED':
      return 'info';
    default:
      return 'neutral';
  }
}
