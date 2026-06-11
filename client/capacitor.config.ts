import type { CapacitorConfig } from '@capacitor/cli'

const config: CapacitorConfig = {
  appId: 'ru.pulse.app',
  appName: 'Pulse',
  webDir: 'dist',
  server: {
    // Для разработки с живым сервером раскомментировать:
    // url: 'http://192.168.1.100:50501',
    // cleartext: true,
  },
  android: {
    allowMixedContent: true,
    captureInput: true,
  },
  plugins: {
    Preferences: {
      group: 'ru.pulse.app',
    },
  },
}

export default config
