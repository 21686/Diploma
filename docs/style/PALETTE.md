# Color Palette

The application uses a neutral, minimalist violet/purple palette defined via CSS custom properties.
All variables are declared in `client/src/App.vue` (`:root` and `[data-theme="dark"]`)
and mirrored in `server/admin/index.html` (`:root`).

---

## Light Theme

| Variable          | Value                         | Usage                        |
|-------------------|-------------------------------|------------------------------|
| `--accent`        | `#7c3aed`                     | Primary interactive color    |
| `--accent-hover`  | `#6d28d9`                     | Hover state for accent       |
| `--accent-glow`   | `rgba(124, 58, 237, 0.12)`    | Subtle accent backgrounds    |
| `--bg`            | `#f7f6fb`                     | Page background              |
| `--surface`       | `#ffffff`                     | Card / panel background      |
| `--surface-alt`   | `#f0edf8`                     | Secondary surface            |
| `--border`        | `#d8d4e8`                     | Borders and dividers         |
| `--text`          | `#1a1826`                     | Primary text                 |
| `--text-muted`    | `#6e6980`                     | Secondary / placeholder text |
| `--sidebar-bg`    | `#100d1c`                     | Sidebar background           |
| `--sidebar-act`   | `#7c3aed`                     | Active sidebar item          |
| `--bubble-out`    | `#7c3aed`                     | Outgoing chat bubble         |
| `--chat-bg`       | `#f4f2fa`                     | Chat area background         |
| `--shadow`        | `0 4px 12px rgba(124,58,237,0.08)` | Default drop shadow    |
| `--danger`        | `#e11d48`                     | Error / destructive action   |

---

## Dark Theme (`[data-theme="dark"]`)

| Variable          | Value                         | Usage                        |
|-------------------|-------------------------------|------------------------------|
| `--accent`        | `#a78bfa`                     | Primary interactive color    |
| `--accent-hover`  | `#8b5cf6`                     | Hover state for accent       |
| `--accent-glow`   | `rgba(167, 139, 250, 0.16)`   | Subtle accent backgrounds    |
| `--bg`            | `#0c0a14`                     | Page background              |
| `--surface`       | `#13101f`                     | Card / panel background      |
| `--surface-alt`   | `#1d1929`                     | Secondary surface            |
| `--border`        | `#2c2838`                     | Borders and dividers         |
| `--text`          | `#e8e4f2`                     | Primary text                 |
| `--text-muted`    | `#7a7590`                     | Secondary / placeholder text |
| `--bubble-out`    | `#7c3aed`                     | Outgoing chat bubble         |
| `--chat-bg`       | `#0a0814`                     | Chat area background         |

---

## Admin Panel (`server/admin/index.html`)

The admin panel uses a self-contained dark violet theme:

| Variable          | Value                          |
|-------------------|--------------------------------|
| `--accent`        | `#8b5cf6`                      |
| `--accent-hover`  | `#7c3aed`                      |
| `--accent-glow`   | `rgba(139, 92, 246, 0.15)`     |
| `--bg`            | `#0f0d18`                      |
| `--surface`       | `#19162a`                      |
| `--surface-alt`   | `#231f32`                      |
| `--border`        | `#2e2a3f`                      |
| `--text`          | `#e8e4f2`                      |
| `--text-muted`    | `#6e6980`                      |

---

## Avatar / Avatar-color Array

Used in Telemost and Board views to assign distinct colors to user avatars:

```js
const COLORS = [
  '#6d28d9', '#059669', '#7c3aed', '#b45309',
  '#dc2626', '#8b5cf6', '#d97706', '#4f46e5',
]
```

---

## Design Principles

- **No hardcoded blue** (`#0284c7`, `#0369a1`, `#0ea5e9`, sky/cyan family) anywhere in the codebase.
- All interactive elements use `var(--accent)` with a hardcoded violet fallback (`#7c3aed` light, `#a78bfa` dark).
- Neutral backgrounds stay near-white in light mode and near-black in dark mode — no tinted grays.
- The sidebar always uses the dark variant (`#100d1c`) regardless of theme to provide contrast.
