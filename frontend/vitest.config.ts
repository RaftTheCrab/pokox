import { resolve } from 'node:path';
import { defineConfig } from 'vitest/config';

export default defineConfig({
  // TSX in tests compiles with the automatic JSX runtime, matching how Next
  // builds the app — without this, components referencing JSX throw
  // "React is not defined" under the default classic transform.
  esbuild: { jsx: 'automatic' },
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
    include: ['tests/unit/**/*.test.ts', 'tests/unit/**/*.test.tsx', 'tests/integration/**/*.test.ts'],
  },
});
