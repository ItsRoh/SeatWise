import React, { createContext, useCallback, useContext, useState } from 'react';
import { loginUser, logoutUser, registerUser } from '../api/auth';
import { UserProfile } from '../api/types';

interface AuthState {
  accessToken: string | null;
  refreshToken: string | null;
  user: UserProfile | null;
}

interface AuthContextValue extends AuthState {
  login: (email: string, password: string) => Promise<void>;
  register: (email: string, fullName: string, password: string) => Promise<void>;
  logout: () => Promise<void>;
}

const STORAGE_KEY = 'seatwise_auth_session';

function loadInitialAuth(): AuthState {
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (!raw) return { accessToken: null, refreshToken: null, user: null };
    return JSON.parse(raw) as AuthState;
  } catch {
    return { accessToken: null, refreshToken: null, user: null };
  }
}

const AuthContext = createContext<AuthContextValue | null>(null);

export const AuthProvider: React.FC<{ children: React.ReactNode }> = ({ children }) => {
  const [state, setState] = useState<AuthState>(loadInitialAuth);

  const persist = useCallback((next: AuthState) => {
    setState(next);
    if (next.accessToken) {
      localStorage.setItem(STORAGE_KEY, JSON.stringify(next));
    } else {
      localStorage.removeItem(STORAGE_KEY);
    }
  }, []);

  const login = useCallback(
    async (email: string, password: string) => {
      const res = await loginUser({ email, password });
      persist({
        accessToken: res.access_token,
        refreshToken: res.refresh_token,
        user: res.user,
      });
    },
    [persist]
  );

  const register = useCallback(
    async (email: string, fullName: string, password: string) => {
      const res = await registerUser({ email, full_name: fullName, password });
      persist({
        accessToken: res.access_token,
        refreshToken: res.refresh_token,
        user: res.user,
      });
    },
    [persist]
  );

  const logout = useCallback(async () => {
    if (state.refreshToken) {
      await logoutUser(state.refreshToken).catch(() => undefined);
    }
    persist({ accessToken: null, refreshToken: null, user: null });
  }, [persist, state.refreshToken]);

  return (
    <AuthContext.Provider value={{ ...state, login, register, logout }}>
      {children}
    </AuthContext.Provider>
  );
};

export function useAuth(): AuthContextValue {
  const ctx = useContext(AuthContext);
  if (!ctx) throw new Error('useAuth must be used inside AuthProvider');
  return ctx;
}
