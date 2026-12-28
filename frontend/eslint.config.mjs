// Flat ESLint config — Next.js 16 removed `next lint` (deprecated in 15.5), so
// ESLint runs directly against this directory via `npm run lint`.
// eslint-config-next 16 exports flat configs natively (no compat bridge).
import coreWebVitals from 'eslint-config-next/core-web-vitals';
import nextTypescript from 'eslint-config-next/typescript';

const eslintConfig = [
  {
    ignores: ['node_modules/**', '.next/**', 'out/**', 'next-env.d.ts'],
  },
  ...coreWebVitals,
  ...nextTypescript,
  {
    rules: {
      // react-hooks v7's compiler rules flag pre-existing, working patterns in
      // ~20 files (setState in effects, refs during render, Date.now in
      // render). Refactoring them risks changing behavior, which OD-1 freezes;
      // they stay visible as warnings until the page migration sweeps them.
      'react-hooks/set-state-in-effect': 'warn',
      'react-hooks/refs': 'warn',
      'react-hooks/purity': 'warn',
    },
  },
];

export default eslintConfig;
