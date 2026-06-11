// ── Мобильное меню ────────────────────────────────────────────────────────
const burger = document.getElementById('navBurger')
const navLinks = document.querySelector('.nav-links')

burger.addEventListener('click', () => {
  navLinks.classList.toggle('open')
})

navLinks.addEventListener('click', (event) => {
  if (event.target.tagName === 'A') {
    navLinks.classList.remove('open')
  }
})

// ── Анимация появления секций при прокрутке ───────────────────────────────
const revealTargets = document.querySelectorAll(
  '.card, .benefit, .tech-item, .stat, .telemost-text, .telemost-visual, .demo-card'
)

revealTargets.forEach((el) => el.classList.add('reveal'))

const observer = new IntersectionObserver(
  (entries) => {
    entries.forEach((entry) => {
      if (entry.isIntersecting) {
        entry.target.classList.add('visible')
        observer.unobserve(entry.target)
      }
    })
  },
  { threshold: 0.12 }
)

revealTargets.forEach((el) => observer.observe(el))
