const feature = document.querySelector('#feature')
const stage = document.querySelector('#film')
const startFilm = document.querySelector('#start-film')
const closeFilm = document.querySelector('#close-film')
const filmError = document.querySelector('#feature-error')
const toc = document.querySelector('.toc')
const nav = document.querySelector('#nav')

const community = document.querySelector('#community')
if (community) {
  const expires = Date.parse(community.querySelector('time').dateTime)
  function checkInvite () {
    const remaining = expires - Date.now()
    community.hidden = !(remaining > 0)
    if (!community.hidden) setTimeout(checkInvite, Math.min(remaining, 2147483647))
  }
  checkInvite()
}

const setMenu = open => {
  toc.setAttribute('aria-expanded', String(open))
  toc.textContent = open ? '收起' : '目录'
}
toc.addEventListener('click', () => setMenu(toc.getAttribute('aria-expanded') !== 'true'))
document.addEventListener('click', event => {
  if (event.target !== toc) setMenu(false)
})
nav.addEventListener('focusout', event => {
  if (event.relatedTarget && !nav.contains(event.relatedTarget) && event.relatedTarget !== toc) setMenu(false)
})

// Keep playback clear of page controls while the visitor watches the film.
let controlsTimer
function revealFilmControls () {
  stage.classList.remove('immersive')
  clearTimeout(controlsTimer)
  if (!stage.classList.contains('screening') || feature.paused || feature.ended || !filmError.hidden) return
  controlsTimer = setTimeout(() => {
    if (!feature.paused && filmError.hidden && stage.classList.contains('screening')) {
      stage.classList.add('immersive')
    }
  }, 2600)
}
for (const event of ['pointermove', 'pointerdown', 'keydown', 'focusin']) {
  stage.addEventListener(event, revealFilmControls, {passive: true})
}
for (const event of ['playing', 'pause', 'error', 'seeking']) {
  feature.addEventListener(event, revealFilmControls)
}
stage.classList.add('enhanced')
startFilm.hidden = false
function returnToPoster () {
  feature.pause()
  stage.classList.remove('screening', 'immersive')
  clearTimeout(controlsTimer)
  startFilm.hidden = false
  closeFilm.hidden = true
  filmError.hidden = true
  startFilm.focus({preventScroll: true})
}
function playbackError () {
  filmError.hidden = false
  closeFilm.hidden = false
}
startFilm.addEventListener('click', () => {
  setMenu(false)
  stage.classList.add('screening')
  closeFilm.hidden = false
  startFilm.hidden = true
  filmError.hidden = true
  feature.focus({preventScroll:true})
  if (feature.ended) feature.currentTime = 0
  if (feature.error) feature.load()
  feature.play().catch(error => { if (error.name !== 'AbortError') playbackError() })
})
closeFilm.addEventListener('click', returnToPoster)
feature.addEventListener('ended', () => {
  if (!document.fullscreenElement) returnToPoster()
})
feature.addEventListener('error', () => {
  if (stage.classList.contains('screening')) playbackError()
})
document.addEventListener('keydown', event => {
  if (event.key !== 'Escape' || document.fullscreenElement || document.querySelector('dialog[open]')) return
  if (toc.getAttribute('aria-expanded') === 'true') {
    setMenu(false)
    toc.focus()
  } else if (stage.classList.contains('screening')) returnToPoster()
})
document.addEventListener('visibilitychange', () => {
  if (document.hidden && feature !== document.pictureInPictureElement) feature.pause()
})
if ('IntersectionObserver' in window) {
  const playback = new IntersectionObserver(([entry]) => {
    if (!entry.isIntersecting && feature !== document.pictureInPictureElement && !document.fullscreenElement) feature.pause()
  })
  playback.observe(feature)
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
