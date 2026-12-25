import { defineConfig } from 'vite'
import { svelte } from '@sveltejs/vite-plugin-svelte'

export default defineConfig({
  plugins: [svelte({ emitCss: false, compilerOptions: { css: 'injected' } })],
  build: {
    lib: { entry: 'main.ts', name: 'BusSettings', formats: ['iife'], fileName: () => 'settings.js' },
    outDir: '../out/ui',
    emptyOutDir: true,
    target: 'es2022'
  }
})
