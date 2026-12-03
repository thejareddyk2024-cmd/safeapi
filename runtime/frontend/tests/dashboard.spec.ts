import { test, expect, Page } from '@playwright/test';
async function login(page: Page) { await page.goto('/'); await page.getByRole('button', { name: 'Sign in', exact: true }).click(); await expect(page.getByRole('heading', { name: '6 API routes' })).toBeVisible(); }
async function navigate(page: Page, name: string) { await page.getByRole('navigation').getByRole('button', { name, exact: false }).click(); }
test('edit route in forms, compile and activate it, inspect real denial and restore rules', async ({ page }) => {
  await login(page);
  const card = page.locator('.api-card').filter({ has: page.getByRole('heading', { name: '/api/documents/:id', exact: true }) });
  await card.getByRole('button', { name: 'Edit rules' }).click();
  const firstRule = page.getByRole('group', { name: 'Access rule 1', exact: true });
  await firstRule.getByRole('combobox', { name: 'Decision', exact: true }).selectOption('DENY');
  const compiled = page.waitForResponse(r => r.url().endsWith('/api/admin/compile'));
  await page.getByRole('button', { name: 'Check & enable these rules' }).click();
  expect((await compiled).status()).toBe(201);
  await expect(page.getByRole('status')).toContainText('Your rules are now running');
  await navigate(page, 'Try a request'); await page.getByRole('button', { name: 'Send request' }).click();
  await expect(page.getByRole('heading', { name: /Access blocked/ })).toBeVisible();
  await navigate(page, 'Compiler');
  await expect(page.getByRole('heading', { name: 'Intermediate representation', exact: true }).last()).toBeVisible();
  await expect(page.getByRole('img', { name: 'Policy interaction graph' })).toBeVisible();
  await expect(page.getByRole('heading', { name: 'Bounded verification' })).toBeVisible();
  await navigate(page, 'APIs & rules'); await page.getByText('Restore previous rules', { exact: true }).click();
  await page.getByRole('button', { name: 'Restore previous version' }).click();
  await expect(page.getByRole('status')).toContainText('Previous rules restored');
});
test('custom templates persist, update, and apply to an API draft without changing running rules', async ({ page }) => {
  await login(page); await navigate(page, 'Templates');
  await page.getByLabel('Template name', { exact: true }).fill('Faculty demo');
  await page.getByLabel('Description', { exact: true }).fill('Reusable member read rules');
  await page.getByRole('button', { name: 'Save template', exact: true }).click();
  await expect(page.getByRole('status')).toContainText('Template saved');
  await page.reload(); await page.getByRole('button', { name: 'Sign in', exact: true }).click();
  await navigate(page, 'Templates');
  const card = page.locator('.api-card').filter({ has: page.getByRole('heading', { name: 'Faculty demo', exact: true }) });
  await card.getByRole('button', { name: 'Edit template' }).click();
  await page.getByLabel('Template name', { exact: true }).fill('Faculty read');
  await page.getByRole('button', { name: 'Save template', exact: true }).click();
  await expect(page.getByRole('status')).toContainText('Template saved');
  await page.locator('.api-card').filter({ has: page.getByRole('heading', { name: 'Faculty read', exact: true }) }).getByRole('button', { name: 'Use for an API' }).click();
  await page.getByLabel('API route', { exact: true }).fill('/api/faculty');
  await page.getByRole('button', { name: 'Save to draft' }).click();
  await expect(page.getByRole('heading', { name: '/api/faculty', exact: true })).toBeVisible();
  await page.getByRole('button', { name: 'Check draft', exact: true }).click();
  await expect(page.getByRole('status')).toContainText('Rules checked successfully');
  await expect(page.getByRole('button', { name: 'Enable checked rules' })).toBeEnabled();
  await page.getByRole('button', { name: 'Load running rules' }).click();
  await expect(page.getByRole('heading', { name: '/api/faculty', exact: true })).toHaveCount(0);
});
test('actual ownership results are readable and failed compilation cannot activate', async ({ page }) => {
  await login(page); await navigate(page, 'Try a request');
  await page.getByRole('button', { name: 'Send request' }).click();
  await expect(page.getByRole('heading', { name: /Request succeeded/ })).toBeVisible();
  await page.getByRole('button', { name: 'Bob’s document', exact: true }).click();
  await page.getByRole('button', { name: 'Send request' }).click();
  await expect(page.getByRole('heading', { name: /Access blocked/ })).toBeVisible();
  await expect(page.getByRole('table')).toContainText('/api/documents/bob-private');
  await expect(page.locator('pre')).toHaveCount(0);
  await navigate(page, 'Compiler'); await page.getByText('Advanced: edit policy source', { exact: true }).click();
  await page.getByRole('textbox', { name: 'Policy source', exact: true }).fill('INVALID POLICY');
  await page.getByRole('button', { name: 'Check current draft' }).click();
  await expect(page.getByRole('alert')).toContainText('compiler found an error');
  await navigate(page, 'APIs & rules'); await expect(page.getByRole('button', { name: 'Enable checked rules' })).toBeDisabled();
});
test('mobile workspace fits the viewport and management routes cannot be edited in forms', async ({ page }) => {
  await page.setViewportSize({ width: 390, height: 844 }); await login(page);
  expect(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth)).toBe(true);
  const card = page.locator('.api-card').filter({ has: page.getByRole('heading', { name: '/api/admin/*', exact: true }) });
  await expect(card.getByRole('button', { name: 'Edit rules' })).toHaveCount(0);
  await navigate(page, 'Templates'); await page.screenshot({ path: '../../build/rules-mobile.png', fullPage: true });
  expect(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth)).toBe(true);
});
