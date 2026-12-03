import { defineConfig, loadEnv } from 'vite';
import react from '@vitejs/plugin-react';
import path from 'node:path';
export default defineConfig(({ mode }) => {
  const env = loadEnv(mode, path.resolve(__dirname, '../..'), '');
  const proxy = { '/api': { target: process.env.SAFEAPI_BACKEND_URL || env.SAFEAPI_BACKEND_URL || 'http://127.0.0.1:3000', changeOrigin: true } };
  return { plugins: [react()], server: { host: '127.0.0.1', port: 5173, strictPort: true, proxy }, preview: { host: '127.0.0.1', port: 5173, strictPort: true, proxy } };
});
