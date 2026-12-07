import { describe, expect, it, vi } from 'vitest';
import { fireEvent, render, screen } from '@testing-library/react';
import { SeatMap } from './SeatMap';
import { ShowSeatDto } from '../api/types';

const SAMPLE_SEATS: ShowSeatDto[] = [
  {
    id: 'ss-1',
    seat_id: 's-1',
    label: 'A-1',
    section: 'VIP',
    row_label: 'A',
    seat_number: 1,
    price_minor: 60000,
    currency: 'INR',
    status: 'AVAILABLE',
  },
  {
    id: 'ss-2',
    seat_id: 's-2',
    label: 'A-2',
    section: 'VIP',
    row_label: 'A',
    seat_number: 2,
    price_minor: 60000,
    currency: 'INR',
    status: 'RESERVED',
  },
  {
    id: 'ss-3',
    seat_id: 's-3',
    label: 'B-1',
    section: 'REGULAR',
    row_label: 'B',
    seat_number: 1,
    price_minor: 40000,
    currency: 'INR',
    status: 'BOOKED',
  },
];

describe('SeatMap', () => {
  it('allows selecting available seats and disables held or booked seats', () => {
    const onToggle = vi.fn();
    render(
      <SeatMap seats={SAMPLE_SEATS} selectedSeatIds={['s-1']} onToggleSeat={onToggle} />
    );

    const availableBtn = screen.getByRole('button', { name: /Seat A-1/i });
    const heldBtn = screen.getByRole('button', { name: /Seat A-2/i });
    const bookedBtn = screen.getByRole('button', { name: /Seat B-1/i });

    expect(availableBtn.getAttribute('aria-pressed')).toBe('true');
    expect((heldBtn as HTMLButtonElement).disabled).toBe(true);
    expect((bookedBtn as HTMLButtonElement).disabled).toBe(true);

    fireEvent.click(availableBtn);
    expect(onToggle).toHaveBeenCalledWith(SAMPLE_SEATS[0]);
  });
});
