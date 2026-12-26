const feature = document.querySelector('#feature')
const startFilm = document.querySelector('#start-film')
const filmError = document.querySelector('#feature-error')
feature.controls = false
feature.tabIndex = -1
startFilm.hidden = false

function showControls () {
  feature.controls = true
  feature.tabIndex = 0
  startFilm.hidden = true
}

startFilm.addEventListener('click', () => {
  showControls()
  filmError.hidden = true
  feature.focus({preventScroll: true})
  feature.play().catch(() => { if (feature.error) filmError.hidden = false })
})
feature.addEventListener('play', showControls)
feature.addEventListener('error', () => {
  showControls()
  filmError.hidden = false
})
feature.addEventListener('ended', () => {
  if (document.fullscreenElement) return
  feature.controls = false
  feature.tabIndex = -1
  startFilm.hidden = false
  if (document.activeElement === feature) startFilm.focus({preventScroll: true})
})
document.addEventListener('visibilitychange', () => {
  if (document.hidden && feature !== document.pictureInPictureElement) feature.pause()
})
if ('IntersectionObserver' in window) {
  const observer = new IntersectionObserver(([entry]) => {
    if (!entry.isIntersecting && feature !== document.pictureInPictureElement && !document.fullscreenElement) feature.pause()
  })
  observer.observe(feature)
}

const seasons = document.querySelectorAll('.switcher button')
const scene = document.querySelector('#landscape')
const time = document.querySelector('#time')
const reduced = matchMedia('(prefers-reduced-motion: reduce)')
let choice = document.querySelector('.switcher [aria-pressed=true]')

for (const season of seasons) {
  season.addEventListener('click', async () => {
    choice = season
    const image = season.querySelector('img')
    try {
      await image.decode()
    } catch {
      if (choice === season) time.textContent = '画面加载失败，请重试'
      return
    }
    if (choice !== season) return
    for (const item of seasons) item.setAttribute('aria-pressed', String(item === season))
    const changed = scene.src !== image.src
    scene.src = image.src
    scene.alt = season.dataset.scene
    time.textContent = season.getAttribute('aria-label') + ' '
    const clock = document.createElement('span')
    clock.textContent = season.dataset.time
    time.append(clock)
    if (changed && !reduced.matches) scene.animate([{opacity: .68}, {opacity: 1}], {duration: 320, easing:'ease-out'})
  })
}

const modal = document.querySelector('dialog')
const film = modal.querySelector('video')
const failed = modal.querySelector('#failed')
if (modal.showModal) {
  for (const link of document.querySelectorAll('[data-film]')) {
    link.addEventListener('click', event => {
      if (event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return
      event.preventDefault()
      modal.querySelector('#film-title').textContent = link.dataset.film
      failed.hidden = true
      failed.querySelector('a').href = link.href
      film.src = link.href
      feature.pause()
      modal.showModal()
      film.play().catch(() => { if (film.error) failed.hidden = false })
    })
  }
  film.addEventListener('error', () => { if (modal.open) failed.hidden = false })
  modal.querySelector('button').addEventListener('click', () => modal.close())
  modal.addEventListener('click', event => {
    if (event.target === modal) modal.close()
  })
  modal.addEventListener('close', () => {
    film.pause()
    film.removeAttribute('src')
    film.load()
  })
}
