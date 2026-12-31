async function picnic() {
  const get = (s) => document.querySelector(s)
  const canvas = get('canvas'),
    look = get('.look'),
    line = get('.look i')
  const { render, resize, obstacles } = await picnicRenderer(canvas)
  const film = get('.film')
  const play = get('#play'),
    scrub = get('input'),
    sound = get('#sound'),
    ambience = get('audio')
  const more = get('#more'),
    menu = get('aside'),
    full = get('#full'),
    reset = get('#reset')
  const buttons = [...document.querySelectorAll('[data-key]')]
  const codes = new Set([
    ...buttons.map((b) => b.dataset.key),
    'ArrowLeft',
    'ArrowRight',
    'ArrowUp',
    'ArrowDown',
  ])
  const held = new Set(),
    touches = new Map()
  function down(code) {
    if (held.has(code)) return true
    for (const key of touches.values()) if (key === code) return true
    return false
  }
  const reduced = matchMedia('(prefers-reduced-motion: reduce)').matches
  let camera = guidedView(0),
    t = 0,
    running = false,
    manual = false,
    wind = 0
  let drag = null,
    dx = 0,
    dy = 0,
    last = 0,
    lastDraw = 0,
    dirty = true

  // Simple static servers may ignore Range requests. A local blob keeps the
  // complete half-minute seekable even before the first play.
  async function loadAudio() {
    const url = ambience.dataset.src
    if (location.protocol === 'file:' || url.startsWith('data:')) ambience.src = url
    else {
      const response = await fetch(url)
      if (!response.ok) throw Error('环境声加载失败 ' + response.status)
      ambience.src = URL.createObjectURL(await response.blob())
    }
    audioState()
  }
  loadAudio().catch((error) => {
    console.warn(error)
    sound.hidden = true
  })
  function audioState() {
    if (!ambience.src) return
    if (document.hidden || !(running || manual)) {
      ambience.pause()
      return
    }
    // Do not queue seeks while previewing stills, especially at the loop boundary.
    if (running && Math.abs(ambience.currentTime - t) > 0.12) ambience.currentTime = t
    if (ambience.paused)
      ambience.play().catch((error) => {
        if (error.name !== 'AbortError') sound.hidden = true
      })
  }
  function updatePlayer() {
    play.firstElementChild.toggleAttribute('hidden', running)
    play.lastElementChild.toggleAttribute('hidden', !running)
    play.setAttribute(
      'aria-label',
      running ? '暂停漫游' : manual || t === 30 ? '重新播放漫游' : '播放 30 秒漫游'
    )
    reset.hidden = !manual && t === 0
    get('time').textContent = manual ? '自由漫游' : '0:' + String(Math.floor(t)).padStart(2, '0') + ' / 0:30'
    scrub.value = t
    scrub.style.setProperty('--pos', (t / 30) * 100 + '%')
    scrub.setAttribute('aria-valuetext', t.toFixed(1) + ' 秒')
  }
  function seek(value, playing) {
    t = clamp(value, 0, 30)
    running = playing && t < 30
    manual = false
    drag = null
    dx = dy = 0
    held.clear()
    touches.clear()
    camera = guidedView(t)
    wind = t
    dirty = true
    audioState()
    updatePlayer()
  }
  function toggle() {
    seek(manual || t >= 30 ? 0 : t, !running)
  }
  function takeover() {
    if (manual) return
    running = false
    manual = true
    audioState()
    updatePlayer()
  }
  function showMenu(show) {
    menu.hidden = !show
    more.setAttribute('aria-expanded', String(show))
  }
  film.addEventListener('click', () => {
    if (running) toggle()
    else if (manual) ambience.pause()
  })
  play.onclick = toggle
  reset.onclick = () => seek(0, false)
  scrub.oninput = () => seek(Number(scrub.value), running)
  scrub.onpointerup = () => scrub.blur()
  sound.onclick = () => {
    ambience.muted = !ambience.muted
    sound.querySelectorAll('path')[1].toggleAttribute('hidden', ambience.muted)
    sound.querySelectorAll('path')[2].toggleAttribute('hidden', !ambience.muted)
    sound.setAttribute('aria-label', ambience.muted ? '打开环境声' : '静音')
    audioState()
  }
  full.hidden = !document.fullscreenEnabled
  full.onclick = async () => {
    if (document.fullscreenElement) await document.exitFullscreen()
    else await document.documentElement.requestFullscreen()
  }
  document.onfullscreenchange = () =>
    full.setAttribute('aria-label', document.fullscreenElement ? '退出全屏' : '全屏')
  more.onclick = () => showMenu(menu.hidden)
  get('#hud').onclick = (e) => {
    look.hidden = get('.keys').hidden = !look.hidden
    e.currentTarget.textContent = look.hidden ? '显示按键提示' : '隐藏按键提示'
    showMenu(false)
  }
  document.addEventListener('pointerdown', (e) => {
    if (!menu.contains(e.target) && !more.contains(e.target)) showMenu(false)
  })
  const keyName = (e) => e.code.replace(/^(Shift|Control)(Left|Right)$/, '$1')
  window.addEventListener('keydown', (e) => {
    if (e.metaKey || e.altKey) return
    if (e.code === 'Escape') {
      showMenu(false)
      return
    }
    if (e.target === scrub && e.code.startsWith('Arrow')) return
    if (e.code === 'Space' && e.target.matches('button:focus-visible')) return
    const code = keyName(e)
    if (codes.has(code)) {
      e.preventDefault()
      takeover()
      held.add(code)
    } else if (!e.repeat && !e.ctrlKey) {
      if (code === 'KeyK') toggle()
      if (code === 'KeyR') seek(0, false)
      if (code === 'KeyM') sound.click()
      if (code === 'KeyF' && !full.hidden) full.click()
    }
  })
  window.addEventListener('keyup', (e) => held.delete(keyName(e)))
  function release() {
    held.clear()
    touches.clear()
    drag = null
    dx = dy = 0
  }
  window.addEventListener('blur', release)
  document.addEventListener('visibilitychange', () => {
    release()
    last = 0
    audioState()
  })
  document.addEventListener('click', (e) => {
    if (e.detail > 0) e.target.closest('button')?.blur()
  })
  for (const button of buttons) {
    button.onpointerdown = (e) => {
      e.preventDefault()
      takeover()
      touches.set(e.pointerId, button.dataset.key)
      button.setPointerCapture(e.pointerId)
    }
    button.onlostpointercapture = (e) => touches.delete(e.pointerId)
  }
  for (const target of [canvas, look]) {
    target.onpointerdown = (e) => {
      if (e.button !== 0 || drag) return
      target.setPointerCapture(e.pointerId)
      drag = { x: e.clientX, y: e.clientY, id: e.pointerId, moved: false }
    }
    target.onpointermove = (e) => {
      if (drag?.id !== e.pointerId) return
      const x = e.clientX - drag.x,
        y = e.clientY - drag.y
      if (!drag.moved && Math.hypot(x, y) < 3) return
      takeover()
      const speed = target === look ? 0.007 : 1.65 / canvas.clientWidth
      camera.yaw += x * speed
      camera.pitch = clamp(camera.pitch - y * speed, -1.24, 0.77)
      dx = clamp(x * 0.058, -1, 1)
      dy = clamp(y * 0.058, -1, 1)
      drag = { x: e.clientX, y: e.clientY, id: e.pointerId, moved: true }
      dirty = true
    }
    target.onpointerup = (e) => {
      if (drag?.id === e.pointerId && !drag.moved && target === canvas && !manual) toggle()
    }
    target.onlostpointercapture = (e) => {
      if (drag?.id === e.pointerId) drag = null
    }
  }

  function walk(dt) {
    const f = down('KeyW') - down('KeyS'),
      s = down('KeyD') - down('KeyA')
    const a = down('ArrowRight') - down('ArrowLeft'),
      b = down('ArrowUp') - down('ArrowDown')
    const speed = (down('Shift') ? 13 : 5) * dt
    camera.yaw += a * 1.14 * dt
    camera.pitch = clamp(camera.pitch + b * 0.87 * dt, -1.24, 0.77)
    if (a || b) {
      dx = a * 0.93
      dy = -b * 0.93
    }
    const x = Math.cos(camera.yaw),
      y = Math.sin(camera.yaw),
      step = speed / Math.max(1, Math.hypot(f, s))
    const pos = { x: camera.x + (f * x - s * y) * step, y: camera.y + (f * y + s * x) * step }
    // Keep the lens inside the hem and outside the food, also on descent.
    let z = clamp(camera.z + (down('Space') - down('Control')) * speed, 2.7, 20)
    const k = Math.max(1, Math.hypot(pos.x, pos.y) / 36)
    pos.x /= k
    pos.y /= k
    for (const o of obstacles) {
      const rx = pos.x - o.x,
        ry = pos.y - o.y,
        distance = Math.hypot(rx, ry)
      const safe = o.radius + 2.55
      if (distance >= safe || z > o.top + 1.25) continue
      if (!distance && camera.z <= o.top + 1.25) return
      if (camera.z > o.top + 1.25) z = o.top + 1.251
      else {
        pos.x = o.x + (safe * rx) / distance
        pos.y = o.y + (safe * ry) / distance
      }
    }
    // Projecting out of one object must not push the lens into its neighbour.
    if (
      Math.hypot(pos.x, pos.y) > 36.001 ||
      obstacles.some((o) => z <= o.top + 1.25 && Math.hypot(pos.x - o.x, pos.y - o.y) < o.radius + 2.549)
    )
      return
    Object.assign(camera, pos, { z })
    let focus = clamp(51 - pos.x * x - pos.y * y, 15, 60)
    for (const o of obstacles) {
      const rx = o.x - pos.x,
        ry = o.y - pos.y,
        distance = rx * x + ry * y
      if (
        distance > 0 &&
        camera.z + Math.tan(camera.pitch) * distance < o.top + 2 &&
        Math.abs(rx * y - ry * x) < o.radius + 0.48 * distance
      ) {
        focus = Math.min(focus, Math.max(3, distance - o.radius * 0.55))
      }
    }
    if (camera.pitch < -0.32) focus = Math.min(focus, z / -Math.sin(camera.pitch))
    camera.focus += (focus - camera.focus) * (1 - Math.exp(-dt * 5))
  }

  function tick(now) {
    const dt = last ? Math.min(0.1, (now - last) * 0.001) : 0
    last = now
    const previous = camera.yaw
    if (!running && !manual && !dirty) {
      requestAnimationFrame(tick)
      return
    }
    if (running) {
      t = Math.min(30, t + dt)
      wind = t
      camera = guidedView(t)
      dx = clamp(((camera.yaw - previous) / Math.max(0.001, dt)) * 8, -0.83, 0.83)
      if (t >= 30) {
        running = false
        audioState()
      }
      updatePlayer()
      dirty = true
    } else if (manual) {
      walk(dt)
      if (!reduced) wind += dt
      dirty = true
    }
    if (!drag && !running) {
      dx *= Math.exp(-dt * 13)
      dy *= Math.exp(-dt * 13)
    }
    const angle = Math.atan2(dy, dx)
    line.style.width = Math.min(40, Math.hypot(dx, dy) * 38) + '%'
    line.style.transform = 'rotate(' + angle + 'rad)'
    line.style.setProperty('--turn', -angle + 'rad')
    for (const button of buttons) {
      const key = button.dataset.key
      const guided = (key === 'KeyW' && (t < 1.65 || t > 28.5)) || (key === 'KeyD' && t > 28.5)
      button.classList.toggle('active', manual ? down(key) : guided)
    }
    if (dirty && now - lastDraw >= 1000 / 65) {
      render(camera, wind)
      dirty = false
      lastDraw = now
    }
    requestAnimationFrame(tick)
  }
  window.addEventListener('resize', () => {
    resize()
    dirty = true
  })
  canvas.addEventListener('webglcontextlost', (e) => {
    e.preventDefault()
    get('#notice').hidden = false
  })
  canvas.addEventListener('webglcontextrestored', () => location.reload())
  get('#notice').hidden = true
  get('#controls').hidden = false
  updatePlayer()
  requestAnimationFrame(tick)
}
picnic().catch((error) => {
  const note = document.querySelector('#notice')
  note.hidden = false
  note.textContent = error.message
  console.error(error)
})
