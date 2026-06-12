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

// ── Слайдер скриншотов ────────────────────────────────────────────────────
const AUTOPLAY_INTERVAL = 6000

const track = document.getElementById('sliderTrack')
const slides = track.querySelectorAll('.slide')
const prevButton = document.getElementById('sliderPrev')
const nextButton = document.getElementById('sliderNext')
const dotsContainer = document.getElementById('sliderDots')

let currentSlide = 0
let autoplayTimer = null

slides.forEach((_, index) => {
  const dot = document.createElement('button')
  dot.className = 'slider-dot' + (index === 0 ? ' active' : '')
  dot.setAttribute('aria-label', 'Слайд ' + (index + 1))
  dot.addEventListener('click', () => goToSlide(index))
  dotsContainer.appendChild(dot)
})

const dots = dotsContainer.querySelectorAll('.slider-dot')

function goToSlide(index) {
  currentSlide = (index + slides.length) % slides.length
  track.style.transform = `translateX(-${currentSlide * 100}%)`
  dots.forEach((dot, i) => dot.classList.toggle('active', i === currentSlide))
  restartAutoplay()
}

function restartAutoplay() {
  if (autoplayTimer) clearInterval(autoplayTimer)
  autoplayTimer = setInterval(() => goToSlide(currentSlide + 1), AUTOPLAY_INTERVAL)
}

prevButton.addEventListener('click', () => goToSlide(currentSlide - 1))
nextButton.addEventListener('click', () => goToSlide(currentSlide + 1))

// Свайп на мобильных
let touchStartX = 0
track.addEventListener('touchstart', (event) => {
  touchStartX = event.touches[0].clientX
}, { passive: true })

track.addEventListener('touchend', (event) => {
  const delta = event.changedTouches[0].clientX - touchStartX
  if (Math.abs(delta) > 50) {
    goToSlide(delta < 0 ? currentSlide + 1 : currentSlide - 1)
  }
}, { passive: true })

restartAutoplay()

// ── Форма обратной связи ──────────────────────────────────────────────────
const contactForm = document.getElementById('contactForm')
const formStatus = document.getElementById('formStatus')
const submitButton = document.getElementById('contactSubmit')

contactForm.addEventListener('submit', async (event) => {
  event.preventDefault()

  const payload = {
    name: contactForm.name.value.trim(),
    contact: contactForm.contact.value.trim(),
    message: contactForm.message.value.trim(),
  }
  if (!payload.name || !payload.contact) return

  submitButton.disabled = true
  formStatus.className = 'form-status'
  formStatus.textContent = 'Отправляем...'

  try {
    const response = await fetch('/api/send-mail', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(payload),
    })
    if (!response.ok) throw new Error('HTTP ' + response.status)

    formStatus.className = 'form-status ok'
    formStatus.textContent = 'Заявка отправлена! Свяжемся с вами в ближайшее время.'
    contactForm.reset()
  } catch (_) {
    formStatus.className = 'form-status error'
    formStatus.textContent =
      'Не получилось отправить. Напишите нам напрямую: pulseapp@mail.ru'
  } finally {
    submitButton.disabled = false
  }
})

// ── Анимация появления секций при прокрутке ───────────────────────────────
const revealTargets = document.querySelectorAll(
  '.card, .benefit, .stat, .pain, .slider, .demo-card, .price-card, .contact-form, .early-card, .hero-shot'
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
