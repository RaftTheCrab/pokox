const config = {
  // Tailwind v4 runs through PostCSS; Turbopack reads this config for both
  // `next dev` and `next build`.
  plugins: {
    '@tailwindcss/postcss': {},
  },
};

export default config;
