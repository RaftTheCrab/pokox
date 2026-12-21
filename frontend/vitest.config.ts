import { resolve } from 'node:path';
import { defineConfig } from 'vitest/config';

export default defineConfig({
  resolve: {
    alias: {
      '@': resolve(__dirname, 'src'),
    },
  },
  test: {
    environment: 'node',
    // Integration tests self-skip without POKOX_PG_URI (see
    // tests/integration/economy-ledger.test.ts) — CI runs them with a
    // Postgres service; a bare `vitest run` stays hermetic.
    include: ['tests/unit/**/*.test.ts', 'tests/integration/**/*.test.ts'],
  },
});
