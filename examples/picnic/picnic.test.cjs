// Run with node --test examples/picnic/picnic.test.cjs. No UE installation needed.
const assert = require('node:assert/strict')
const test = require('node:test')
const buildPicnic = require('../../docs/picnic/scene.js')
const { guidedView, picnicPath } = require('../../docs/picnic/camera.js')

test('the full turn can be scrubbed backwards without a jump at 180 degrees', () => {
  const degrees = (t) => (guidedView(t).yaw * 180) / Math.PI
  assert.equal(picnicPath[0][0], 0)
  assert.equal(picnicPath.at(-1)[0], 30)
  for (const [time, angle] of picnicPath) {
    assert.ok(Math.abs(degrees(time) - angle) < 1e-6)
  }
  let previous = degrees(30)
  for (let frame = 899; frame >= 0; frame--) {
    const current = degrees(frame / 30)
    assert.ok(Math.abs(current - previous) < 2, 'discontinuous yaw at frame ' + frame)
    previous = current
  }
})

test('the shared mesh splits into UE material sections and the tour clears the food', () => {
  const { vertices, indices, obstacles } = buildPicnic()
  const stride = 12
  const material = (v) => Math.round(vertices[v * stride + 11])
  assert.equal(vertices.length % stride, 0)
  assert.equal(indices.length % 3, 0)
  assert.ok(vertices.every(Number.isFinite))
  const used = new Set()
  for (let i = 0; i < indices.length; i += 3) {
    const id = material(indices[i])
    assert.ok(id >= 0 && id < 9)
    assert.equal(material(indices[i + 1]), id)
    assert.equal(material(indices[i + 2]), id)
    used.add(id)
  }
  assert.equal(used.size, 9)
  assert.ok(obstacles.length > 0)
  for (let frame = 0; frame <= 900; frame++) {
    const camera = guidedView(frame / 30)
    assert.ok(Object.values(camera).every(Number.isFinite))
    for (const { x, y, radius, top } of obstacles) {
      assert.ok(camera.z > top + 1.25 || Math.hypot(x - camera.x, y - camera.y) >= radius + 2.55)
    }
  }
})
