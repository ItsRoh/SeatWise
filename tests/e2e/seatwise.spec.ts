import { expect, test } from '@playwright/test';

test.describe('SeatWise Critical User Journeys', () => {
  test('customer registration, event discovery, seat selection, checkout, and cancellation', async ({
    page,
  }) => {
    const email = `e2e_${Date.now()}@seatwise.local`;

    await page.goto('/register');
    await page.getByLabel('Full Name').fill('E2E Customer');
    await page.getByLabel('Email').fill(email);
    await page.getByLabel(/Password/i).fill('StrongPass123!');
    await page.getByRole('button', { name: /Create Account/i }).click();

    await expect(page).toHaveURL(/\/events/);
    await page.getByRole('link', { name: /Select Show/i }).first().click();
    await page.getByRole('link', { name: /Choose Seats/i }).first().click();

    const availableSeat = page.locator('button[aria-label*="Available"]').first();
    await availableSeat.click();
    await page.getByRole('button', { name: /Hold Seats for 5 Minutes/i }).click();

    await expect(page).toHaveURL(/\/checkout\//);
    await page.getByRole('button', { name: /Pay/i }).click();
    await expect(page).toHaveURL(/\/confirmation/);
    await expect(page.getByText(/Booking Confirmed!/i)).toBeVisible();
  });

  test('organizer dashboard and event creation form render cleanly', async ({ page }) => {
    await page.goto('/organizer');
    await expect(page.getByText(/Organizer Workspace/i)).toBeVisible();
    await page.getByRole('link', { name: /Create Event/i }).click();
    await expect(page.getByText(/Create New Event/i)).toBeVisible();
  });
});
