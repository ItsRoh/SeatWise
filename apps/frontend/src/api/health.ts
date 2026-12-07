import { apiRequest } from './client';

export interface LivenessResponse {
  status: string;
  service: string;
  timestamp: string;
}

export interface DependencyHealth {
  healthy: boolean;
  detail: string;
}

export interface ReadinessResponse {
  status: string;
  service: string;
  timestamp: string;
  dependencies: {
    postgres: DependencyHealth;
    redis: DependencyHealth;
    kafka: DependencyHealth;
  };
}

export function fetchLiveness(signal?: AbortSignal): Promise<LivenessResponse> {
  return apiRequest<LivenessResponse>('/health', { signal });
}

export function fetchReadiness(signal?: AbortSignal): Promise<ReadinessResponse> {
  return apiRequest<ReadinessResponse>('/ready', { signal });
}
