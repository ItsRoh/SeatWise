import React, { useCallback, useEffect, useState } from 'react';
import { ApiError } from '../api/client';
import { fetchLiveness, fetchReadiness, LivenessResponse, ReadinessResponse } from '../api/health';
import { StatusBadge } from '../components/StatusBadge';

export const SystemHealthPage: React.FC = () => {
  const [liveness, setLiveness] = useState<LivenessResponse | null>(null);
  const [readiness, setReadiness] = useState<ReadinessResponse | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [loading, setLoading] = useState<boolean>(true);

  const loadHealth = useCallback(async () => {
    setLoading(true);
    setError(null);
    try {
      const [live, ready] = await Promise.all([
        fetchLiveness(),
        fetchReadiness().catch((err: unknown) => {
          if (err instanceof ApiError && err.status === 503) {
            return null;
          }
          throw err;
        }),
      ]);
      setLiveness(live);
      setReadiness(ready);
    } catch (err: unknown) {
      setError(err instanceof Error ? err.message : 'Unable to reach backend health endpoint');
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    void loadHealth();
  }, [loadHealth]);

  return (
    <div className="grid" style={{ gap: 'var(--space-lg)' }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: 'var(--space-md)' }}>
        <h2 style={{ margin: 0 }}>System Health &amp; Readiness</h2>
        <button type="button" className="btn btn-ghost" onClick={() => void loadHealth()} disabled={loading}>
          {loading ? 'Checking...' : 'Refresh'}
        </button>
      </div>

      {error && (
        <div className="card" style={{ borderColor: 'var(--status-danger)' }}>
          <StatusBadge tone="danger" label="Backend Unreachable" />
          <p style={{ color: 'var(--text-secondary)', marginBottom: 0 }}>{error}</p>
        </div>
      )}

      <div className="grid grid-3">
        <div className="card">
          <h3 style={{ marginTop: 0 }}>Backend Liveness</h3>
          <StatusBadge tone={liveness ? 'success' : 'neutral'} label={liveness?.status ?? 'UNKNOWN'} />
          <p style={{ color: 'var(--text-muted)', fontSize: '0.85rem', marginBottom: 0 }}>
            {liveness ? `Service: ${liveness.service}` : 'Waiting for /api/v1/health'}
          </p>
        </div>

        <div className="card">
          <h3 style={{ marginTop: 0 }}>PostgreSQL</h3>
          <StatusBadge
            tone={readiness?.dependencies.postgres.healthy ? 'success' : 'danger'}
            label={readiness?.dependencies.postgres.healthy ? 'HEALTHY' : 'UNAVAILABLE'}
          />
          <p style={{ color: 'var(--text-muted)', fontSize: '0.85rem', marginBottom: 0 }}>
            {readiness?.dependencies.postgres.detail ?? 'Not checked'}
          </p>
        </div>

        <div className="card">
          <h3 style={{ marginTop: 0 }}>Redis &amp; Kafka</h3>
          <div style={{ display: 'flex', gap: 'var(--space-sm)', flexWrap: 'wrap' }}>
            <StatusBadge
              tone={readiness?.dependencies.redis.healthy ? 'success' : 'danger'}
              label={`Redis: ${readiness?.dependencies.redis.healthy ? 'OK' : 'DOWN'}`}
            />
            <StatusBadge
              tone={readiness?.dependencies.kafka.healthy ? 'success' : 'danger'}
              label={`Kafka: ${readiness?.dependencies.kafka.healthy ? 'OK' : 'DOWN'}`}
            />
          </div>
        </div>
      </div>
    </div>
  );
};
