import React from 'react';
import { BrowserRouter, Route, Routes } from 'react-router-dom';
import { Layout } from './components/Layout';
import { AuthProvider } from './context/AuthContext';
import {
  AdminBookingsPage,
  AdminEventsPage,
  AdminOverviewPage,
  AdminPaymentsPage,
  AdminUsersPage,
} from './pages/AdminPages';
import { LoginPage, RegisterPage } from './pages/AuthPages';
import { BookingDetailPage, MyBookingsPage } from './pages/BookingsPages';
import { CheckoutPage } from './pages/CheckoutPage';
import { EventDetailPage } from './pages/EventDetailPage';
import { EventsPage } from './pages/EventsPage';
import { HomePage } from './pages/HomePage';
import {
  EventFormPage,
  ManageAuditoriumsPage,
  ManageShowsPage,
  OrganizerBookingsPage,
  OrganizerDashboardPage,
} from './pages/OrganizerPages';
import { ShowSeatsPage } from './pages/ShowSeatsPage';
import { SystemHealthPage } from './pages/SystemHealthPage';

export const App: React.FC = () => {
  return (
    <AuthProvider>
      <BrowserRouter>
        <Layout>
          <Routes>
            {/* Customer Routes */}
            <Route path="/" element={<HomePage />} />
            <Route path="/login" element={<LoginPage />} />
            <Route path="/register" element={<RegisterPage />} />
            <Route path="/events" element={<EventsPage />} />
            <Route path="/events/:eventId" element={<EventDetailPage />} />
            <Route path="/shows/:showId/seats" element={<ShowSeatsPage />} />
            <Route path="/checkout/:bookingId" element={<CheckoutPage />} />
            <Route path="/bookings" element={<MyBookingsPage />} />
            <Route path="/bookings/:bookingId" element={<BookingDetailPage />} />
            <Route
              path="/bookings/:bookingId/confirmation"
              element={<BookingDetailPage isConfirmation />}
            />

            {/* Organizer Routes */}
            <Route path="/organizer" element={<OrganizerDashboardPage />} />
            <Route path="/organizer/events/new" element={<EventFormPage />} />
            <Route path="/organizer/events/:eventId/edit" element={<EventFormPage />} />
            <Route path="/organizer/shows" element={<ManageShowsPage />} />
            <Route path="/organizer/auditoriums" element={<ManageAuditoriumsPage />} />
            <Route path="/organizer/bookings" element={<OrganizerBookingsPage />} />

            {/* Admin Routes */}
            <Route path="/admin" element={<AdminOverviewPage />} />
            <Route path="/admin/users" element={<AdminUsersPage />} />
            <Route path="/admin/events" element={<AdminEventsPage />} />
            <Route path="/admin/bookings" element={<AdminBookingsPage />} />
            <Route path="/admin/payments" element={<AdminPaymentsPage />} />
            <Route path="/health" element={<SystemHealthPage />} />
          </Routes>
        </Layout>
      </BrowserRouter>
    </AuthProvider>
  );
};

export default App;
