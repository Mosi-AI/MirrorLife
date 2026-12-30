// Camera samples in seconds, degrees and degrees per second. Keep yaw unwrapped
// through the full turn so dragging the timeline works in both directions.
const picnicPath = [
  [0, 0, 0],
  [1.6, 0, 0],
  [3.25, -7, -5.5],
  [7.5, -32, -5.5],
  [12, -57, -6.5],
  [14, -80, -21],
  [16.5, -167, -45],
  [19.4, -283, -26],
  [21, -312, -9],
  [25.5, -339, -5],
  [28.6, -353.8, 0],
  [30, -353.8, 0],
]
const rad = Math.PI / 180
const clamp = (a, min, max) => Math.max(min, Math.min(max, a))
function smooth(a, b, x) {
  const k = clamp((x - a) / (b - a), 0, 1)
  return k * k * (3 - 2 * k)
}
function guidedView(t) {
  const i = picnicPath.findIndex(([at], i) => i > 0 && at >= t)
  const [start, a, da] = picnicPath[i - 1],
    [end, b, db] = picnicPath[i]
  const k = (t - start) / (end - start)
  const yaw = (a + (b - a) * smooth(0, 1, k) + k * (1 - k) * (end - start) * ((1 - k) * da - k * db)) * rad
  const step = smooth(0, 1.65, t),
    finish = smooth(28.5, 30, t)
  const lawn = smooth(8, 12, t) * (1 - smooth(20, 23.5, t))
  return {
    x: 3.18 * step + 2.9 * finish,
    y: 1.2 * finish,
    z: 7.2,
    yaw,
    pitch: -0.121 + 0.009 * step + 0.003 * lawn,
    focus: 30 - 2 * step - 2 * finish + 19 * lawn,
  }
}

if (typeof module !== 'undefined') module.exports = { picnicPath, guidedView }
