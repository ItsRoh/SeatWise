import { apiRequest } from './client';
import { AuthTokensResponse, UserProfile } from './types';

export function registerUser(payload: {
  email: string;
  full_name: string;
  password: string;
}): Promise<AuthTokensResponse> {
  return apiRequest<AuthTokensResponse>('/auth/register', {
    method: 'POST',
    body: payload,
  });
}

export function loginUser(payload: {
  email: string;
  password: string;
}): Promise<AuthTokensResponse> {
  return apiRequest<AuthTokensResponse>('/auth/login', {
    method: 'POST',
    body: payload,
  });
}

export function refreshSession(refreshToken: string): Promise<AuthTokensResponse> {
  return apiRequest<AuthTokensResponse>('/auth/refresh', {
    method: 'POST',
    body: { refresh_token: refreshToken },
  });
}

export function logoutUser(refreshToken: string): Promise<{ status: string }> {
  return apiRequest<{ status: string }>('/auth/logout', {
    method: 'POST',
    body: { refresh_token: refreshToken },
  });
}

export function fetchCurrentUser(token: string): Promise<UserProfile> {
  return apiRequest<UserProfile>('/auth/me', { token });
}
