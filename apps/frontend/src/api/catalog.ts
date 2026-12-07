import { apiRequest } from './client';
import { EventDto, ShowDto, ShowSeatDto } from './types';

export interface PaginatedResponse<T> {
  items: T[];
  page: number;
  limit: number;
  count?: number;
}

export function fetchEvents(params?: {
  page?: number;
  limit?: number;
  category?: string;
  city?: string;
  q?: string;
}): Promise<PaginatedResponse<EventDto>> {
  const qs = new URLSearchParams();
  if (params?.page) qs.set('page', String(params.page));
  if (params?.limit) qs.set('limit', String(params.limit));
  if (params?.category) qs.set('category', params.category);
  if (params?.city) qs.set('city', params.city);
  if (params?.q) qs.set('q', params.q);
  const query = qs.toString();
  return apiRequest<PaginatedResponse<EventDto>>(`/events${query ? `?${query}` : ''}`);
}

export function fetchEventById(id: string): Promise<EventDto> {
  return apiRequest<EventDto>(`/events/${encodeURIComponent(id)}`);
}

export function createEvent(
  token: string,
  payload: {
    title: string;
    category: string;
    description: string;
    duration_mins: number;
    language: string;
  }
): Promise<EventDto> {
  return apiRequest<EventDto>('/events', { method: 'POST', token, body: payload });
}

export function updateEvent(
  token: string,
  id: string,
  payload: Partial<{
    title: string;
    category: string;
    description: string;
    duration_mins: number;
    language: string;
  }>
): Promise<EventDto> {
  return apiRequest<EventDto>(`/events/${encodeURIComponent(id)}`, {
    method: 'PUT',
    token,
    body: payload,
  });
}

export function fetchShows(params?: {
  event_id?: string;
  page?: number;
  limit?: number;
}): Promise<PaginatedResponse<ShowDto>> {
  const qs = new URLSearchParams();
  if (params?.event_id) qs.set('event_id', params.event_id);
  if (params?.page) qs.set('page', String(params.page));
  if (params?.limit) qs.set('limit', String(params.limit));
  const query = qs.toString();
  return apiRequest<PaginatedResponse<ShowDto>>(`/shows${query ? `?${query}` : ''}`);
}

export function fetchShowSeats(
  showId: string,
  signal?: AbortSignal
): Promise<{ show_id: string; seats: ShowSeatDto[] }> {
  return apiRequest<{ show_id: string; seats: ShowSeatDto[] }>(
    `/shows/${encodeURIComponent(showId)}/seats`,
    { signal }
  );
}

export function createShow(
  token: string,
  payload: {
    event_id: string;
    auditorium_id: string;
    start_time: string;
    end_time: string;
    base_price_minor: number;
    currency: string;
  }
): Promise<ShowDto> {
  return apiRequest<ShowDto>('/shows', { method: 'POST', token, body: payload });
}

export function createAuditorium(
  token: string,
  venueId: string,
  payload: {
    name: string;
    rows: Array<{ row_label: string; seat_count: number; section: string; price_multiplier: number }>;
  }
): Promise<{ id: string; name: string }> {
  return apiRequest<{ id: string; name: string }>(
    `/venues/${encodeURIComponent(venueId)}/auditoriums`,
    { method: 'POST', token, body: payload }
  );
}
