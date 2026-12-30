// Generate the offline mesh and import sources from the same scene used by WebGL.
const fs = require('node:fs')
const path = require('node:path')
const { execFileSync } = require('node:child_process')
const buildPicnic = require('../../docs/picnic/scene.js')
const { picnicPath: keys } = require('../../docs/picnic/camera.js')
const textures = require('../../docs/picnic/textures.js')
const output = path.resolve(__dirname, '../../build/picnic')
const folder = path.join(output, 'Unreal/Content/PicnicData')
const art = path.join(output, 'art')
fs.mkdirSync(folder, { recursive: true })
fs.mkdirSync(art, { recursive: true })
for (const [name, uri] of Object.entries(textures)) {
  const img = Buffer.from(uri.split(',')[1], 'base64')
  execFileSync(
    'magick',
    ['-', '-alpha', 'off', '-depth', '8', '-strip', 'PNG24:' + path.join(art, 'T_' + name + '.png')],
    { input: img }
  )
}
execFileSync('ffmpeg', [
  '-y',
  '-v',
  'error',
  '-i',
  path.join(__dirname, '../../docs/picnic/breeze.mp3'),
  '-ac',
  '2',
  '-ar',
  '48000',
  '-c:a',
  'pcm_s16le',
  path.join(art, 'Garden.wav'),
])

const { vertices, indices, obstacles } = buildPicnic()
const parts = Array.from({ length: 11 }, () => ({ v: [], i: [] }))
const local = new Uint32Array(vertices.length / 12)
for (let j = 0; j < local.length; j++) {
  const a = j * 12,
    type = Math.round(vertices[a + 11]),
    p = parts[type]
  local[j] = p.v.length / 12
  const data = Array.from(vertices.subarray(a, a + 12))
  // Clockwise winding in UE, with Z-up normals on the cloth.
  for (let k = 3; k <= 5; k++) data[k] *= -1
  data[11] = (data[11] - type) * 1000
  if (type === 4 && data[2] > 8.5 && Math.hypot(data[0] - 33, data[1] - 11.61) < 5) {
    // Open the seven sepals toward the camera around the strawberry's stem.
    const cap = [32.465, 13.223, 10.81]
    for (let k = 0; k < 3; k++) data[k] = cap[k] + 1.31 * (data[k] - cap[k])
    data[0] -= 0.22
    data[1] += 0.09
    data[2] += 0.12
  }
  if (type === 2 && data[2] > 6.9) {
    // Offset the cream from the biscuit and break up the circular piping.
    const a = Math.atan2(data[1] - 11.5, data[0] - 33.2)
    const t = Math.min(1, (data[2] - 6.9) * 3.6)
    const r = t * (0.12 * Math.sin(5 * a) + 0.17 * Math.cos(3 * a) + 0.065 * Math.sin(16 * a))
    data[0] += r * Math.cos(a) - 0.16 * t
    data[1] += r * Math.sin(a) + 0.09 * t
    data[2] += t * (0.11 * Math.sin(4 * a + 0.74) + 0.076 * Math.cos(12 * a))
  }
  if (type === 7) {
    const angle = (data[6] - 0.5) * Math.PI * 2
    data[6] = data[6] * 4 + 0.28 + 0.097 * Math.sin(3 * angle) - 0.061 * Math.sin(2 * angle)
    data[7] =
      0.545 - (data[7] - 0.5) * 5.35 + 0.08 * Math.sin(data[6] * Math.PI * 1.5) + 0.076 * Math.sin(angle * 2)
  }
  p.v.push(...data)
}
for (let j = 0; j < indices.length; j += 3) {
  const type = Math.round(vertices[indices[j] * 12 + 11])
  parts[type].i.push(local[indices[j]], local[indices[j + 1]], local[indices[j + 2]])
}
// Individual drops on the tumbler and irregular crumbs on the blanket.
// The radius and height are in model centimetres.
let state = 57239
const rand = () => (state = (Math.imul(1664525, state) + 1013904223) >>> 0) / 4294967296
function grain(type, x, y, z, r, stretch, tint) {
  const { v, i } = parts[type],
    first = v.length / 12
  for (let l = 0; l <= 6; l++)
    for (let k = 0; k <= 9; k++) {
      const a = (k * 2 * Math.PI) / 9,
        b = (l / 6 - 0.5) * Math.PI
      const nx = Math.cos(a) * Math.cos(b),
        ny = Math.sin(a) * Math.cos(b),
        nz = Math.sin(b)
      const size = type === 9 ? r : r * (0.74 + 0.52 * rand())
      v.push(x + size * nx, y + size * ny, z + size * nz * stretch, nx, ny, nz, k / 9, l / 6, ...tint, 0)
      if (k && l) {
        const n = first + l * 10 + k
        i.push(n - 11, n, n - 10, n - 11, n - 1, n)
      }
    }
}
for (let j = 0; j < 580; j++) {
  const a = rand() * 6.283,
    height = 1.2 + rand() * 10.83,
    r = 0.009 + rand() ** 4 * 0.056
  const d = 3.09 + height * 0.065
  grain(9, 33 + d * Math.cos(a), -10.1 + d * Math.sin(a), height, r, 1.05 + rand() * 0.6, [1, 1, 1])
}
for (let j = 0; j < 98; j++) {
  const a = rand() * 6.283,
    d = 6.8 + rand() ** 3 * 3.45,
    r = 0.015 + rand() ** 3 * 0.099
  grain(10, 33.2 + d * Math.cos(a), 11.5 + d * Math.sin(a), r * 0.66, r, 0.55 + rand(), [
    1,
    0.57 + rand() * 0.27,
    0.29,
  ])
}

const data = []
function floats(array) {
  data.push(Buffer.from(new Float32Array(array).buffer))
}
function ints(array) {
  data.push(Buffer.from(new Uint32Array(array).buffer))
}
ints([0x50494331, keys.length, obstacles.length, parts.length])
floats(keys.flat())
floats(obstacles.flatMap(({ x, y, radius, top }) => [x, y, radius, top]))
for (const { v, i } of parts) {
  if (!v.every(Number.isFinite) || !i.every((x) => x < v.length / 12) || i.length % 3)
    throw Error('Invalid mesh')
  ints([v.length / 12, i.length])
  floats(v)
  ints(i)
}
fs.writeFileSync(path.join(folder, 'Scene.bin'), Buffer.concat(data))
console.log(
  'Picnic:',
  parts.length,
  'sections,',
  parts.reduce((n, p) => n + p.i.length / 3, 0),
  'triangles'
)
