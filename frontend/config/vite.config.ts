import { defineConfig } from 'vite'
import { svelte } from '@sveltejs/vite-plugin-svelte'
import tailwindcss from '@tailwindcss/vite'
import path from 'path'

export default defineConfig({
  root: path.resolve(__dirname, '../src'),
  envDir: path.resolve(__dirname, '..'),
  resolve: {
    alias: {
      $lib: path.resolve(__dirname, '../src/lib'),
    },
  },
  server: {
    proxy: {
      '/api': {
        target: 'https://localhost:8443',
        changeOrigin: true,
        secure: false,
      },
    },
  },
  plugins: [
    tailwindcss(),
    svelte({
      configFile: path.resolve(__dirname, '../svelte.config.js')
    }),
  ],
  build: {
    outDir: path.resolve(__dirname, '../build'),
    emptyOutDir: true,
    assetsDir: 'assets',
  },
})