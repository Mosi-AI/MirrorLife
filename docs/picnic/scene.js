// MirrorLife coordinates, in centimetres. X forward, Y right, Z up.
function buildPicnic() {
  const { sin, cos, sqrt, atan2, hypot, PI } = Math
  const tau = PI * 2
  let seed = 711
  const random = () => (seed = (Math.imul(1664525, seed) + 1013904223) >>> 0) / 4294967296
  const add = (a, b, s = 1) => [a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s]
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
  const unit = (v) => v.map((x) => x / (hypot(...v) || 1))
  const up = [0, 0, 1]
  const vertices = [],
    indices = [],
    obstacles = []
  const stride = 12
  const fabric = 0,
    glass = 1,
    cake = 2,
    fruit = 3,
    leaf = 4,
    cane = 5,
    plant = 6,
    field = 7,
    straw = 8

  // Tessellate a parametric patch. Normals come from the displaced surface.
  function patch(mat, cols, rows, color, surface) {
    const start = vertices.length / stride
    for (let j = 0; j <= rows; ++j) {
      for (let i = 0; i <= cols; ++i) {
        const [p, u, v, tint = 1, wind = 0] = surface(i / cols, j / rows)
        vertices.push(
          ...p,
          0,
          0,
          0,
          u,
          v,
          color[0] * tint,
          color[1] * tint,
          color[2] * tint,
          mat + wind * 0.001
        )
        if (i && j) {
          const a = start + j * (cols + 1) + i
          indices.push(a - cols - 2, a - cols - 1, a, a - cols - 2, a, a - 1)
        }
      }
    }
    for (let j = 0; j <= rows; ++j) {
      for (let i = 0; i <= cols; ++i) {
        const k = (start + j * (cols + 1) + i) * stride
        const l = i ? k - stride : k,
          r = i < cols ? k + stride : k
        const b = j ? k - stride * (cols + 1) : k,
          t = j < rows ? k + stride * (cols + 1) : k
        const n = unit(
          cross(
            [vertices[r] - vertices[l], vertices[r + 1] - vertices[l + 1], vertices[r + 2] - vertices[l + 2]],
            [vertices[t] - vertices[b], vertices[t + 1] - vertices[b + 1], vertices[t + 2] - vertices[b + 2]]
          )
        )
        vertices[k + 3] = n[0]
        vertices[k + 4] = n[1]
        vertices[k + 5] = n[2]
      }
    }
  }

  function tube(mat, path, radius, tint, steps = 12, sides = 6, sway = 0) {
    const a = unit(add(path(1), path(0), -1))
    const b = unit(cross(a, Math.abs(a[0]) < 0.9 ? [1, 0, 0] : up))
    const c = cross(a, b)
    patch(mat, sides, steps, tint, (u, v) => {
      const p = add(add(path(v), b, cos(tau * u) * radius), c, sin(tau * u) * radius)
      return [p, u, v * 5, 1, sway * v * v]
    })
  }
  // A rumpled hem around a smooth centre leaves the bases in contact with the cloth.
  function hem(a) {
    return 53 + 7 * cos(a) + 3 * sin(3 * a) + 2 * cos(5 * a)
  }
  function height(x, y) {
    const a = atan2(y, x),
      r = hypot(x, y) / hem(a)
    const k = Math.max(0, Math.min(1, (r - 0.64) * 2.8))
    return (
      k *
        k *
        (1.1 +
          0.74 * sin(0.31 * x - 0.08 * y) +
          0.8 * cos(0.37 * y + 0.08 * x) +
          0.37 * sin(x * 0.68 + y * 0.35)) +
      10 * Math.exp(-((x - 59) ** 2 / 42 + (y - 14) ** 2 / 570))
    )
  }
  const white = [1, 1, 1]
  patch(fabric, 384, 100, white, (u, v) => {
    const a = u * tau,
      r = hem(a) * v,
      x = r * cos(a),
      y = r * sin(a)
    return [[x, y, height(x, y)], x, y]
  })

  // UV coordinates follow the measured contours of each row of the two food textures.
  // Each ring is [height, radius, source y, half width, centre x].
  function turn(mat, origin, axis, right, rings, color, detail, rough = 0, half = false) {
    const front = cross(axis, right)
    const size = mat === fruit ? [1254, 1254] : [1536, 1024]
    const rows = rings.length - 1
    patch(mat, detail, rows * 3, color, (u, v) => {
      const f = v * rows,
        i = Math.min(rows - 1, Math.floor(f)),
        w = f - i
      const [z, r, sy, sw, sx] = rings[i].map((n, j) => n + (rings[i + 1][j] - n) * w)
      const a = (u - 0.5) * (half ? PI : tau)
      const bump =
        rough *
        (0.5 * sin(a * 9 + z) +
          0.32 * sin(21 * a - z * 4) +
          0.25 * sin(58 * a + 3 * z) +
          0.23 * cos(91 * a + 27 * z))
      const radius = r * (1 + bump)
      const p = add(
        add(add(origin, axis, z + bump * r * 0.6), front, radius * cos(a)),
        right,
        radius * sin(a)
      )
      if (mat === cake && z > 7.3) {
        const ridge = Math.min(1, z - 7.3)
        p[2] += ridge * (0.135 * cos(6 * a + z * 3) + 0.061 * sin(21 * a) + 0.055 * sin(44 * a + z * 2))
      }
      return [p, (sx + sin(a) * sw) / size[0], sy / size[1], 1 + bump]
    })
  }

  function upright(mat, x, y, rings, radius, top, rough = 0) {
    const a = atan2(y, x)
    obstacles.push({ x, y, radius, top })
    turn(mat, [x, y, 0], up, [-sin(a), cos(a), 0], rings, white, mat === cake ? 256 : 128, rough)
  }
  upright(
    glass,
    33,
    -10.1,
    [
      [0, 0.01, 944, 0, 289],
      [0.01, 3, 940, 199, 289],
      [0.09, 3.12, 925, 205, 289],
      [1.02, 3.16, 873, 206, 289],
      [3, 3.27, 720, 214, 289],
      [6, 3.46, 528, 223, 289],
      [8.67, 3.66, 330, 237, 289],
      [10.98, 3.82, 169, 246, 289],
      [12.08, 3.91, 83, 249, 289],
      [12.38, 3.92, 66, 247, 289],
      [12.42, 3.87, 59, 208, 289],
      [12.37, 3.79, 74, 233, 289],
      [11.12, 3.7, 155, 233, 289],
      [11.11, 0.01, 104, 0, 290],
    ],
    3.95,
    13.1
  )
  tube(straw, (v) => [33.85, -8.68 + 1.72 * v, 11.12 + 5 * v], 0.245, [1, 0.91, 0.73], 3, 20)
  obstacles.push({ x: 33.85, y: -7.82, radius: 1.1, top: 16.12 })

  upright(
    cake,
    33.2,
    11.5,
    [
      [0, 0.01, 914, 0, 1024],
      [0.03, 5.12, 916, 344, 1024],
      [0.17, 5.86, 891, 415, 1024],
      [0.65, 6.31, 856, 452, 1024],
      [1.4, 6.58, 795, 466, 1024],
      [2.4, 6.74, 730, 473, 1024],
      [2.73, 6.65, 700, 468, 1024],
      [2.91, 6.19, 680, 446, 1024],
      [3.03, 6.09, 659, 413, 1024],
      [3.58, 6.52, 610, 465, 1024],
      [4.1, 6.26, 558, 422, 1024],
      [4.57, 5.94, 520, 401, 1024],
      [4.79, 6.13, 498, 416, 1024],
      [4.92, 6.47, 472, 450, 1024],
      [5.38, 6.41, 435, 444, 1024],
      [6.05, 6.05, 391, 411, 1024],
      [6.55, 5.38, 355, 375, 1024],
      [6.91, 4.51, 319, 312, 1024],
      [7.21, 3.16, 303, 207, 1024],
      [7.24, 3.54, 283, 237, 1024],
      [7.65, 3.65, 245, 234, 1024],
      [8.12, 3.18, 217, 211, 1024],
      [8.45, 2.8, 200, 161, 1024],
      [8.28, 2.16, 218, 149, 1024],
      [8.17, 0.02, 211, 1, 1017],
    ],
    6.88,
    12.3,
    0.036
  )

  function mint(origin, dir, wide, width, color) {
    patch(leaf, 10, 20, color, (u, v) => {
      const h = Math.pow(sin(PI * v), 0.76) * (1.2 - 0.5 * v)
      const s = (u - 0.5) * 2
      const p = add(add(origin, dir, v), wide, width * h * s * (1 + 0.036 * cos(PI * v * 20)))
      p[2] += h * (0.18 - 0.12 * s * s) + 0.055 * s * sin(v * 10)
      return [p, (922 + 184 * s * h) / 1254, (1152 - 544 * v) / 1254, 1 - 0.18 * Math.abs(s)]
    })
  }
  function sprig(base, angle, length, rise) {
    const dir = [cos(angle) * length, sin(angle) * length, rise]
    tube(plant, (v) => add(base, dir, v), 0.045, [0.38, 0.4, 0.09])
    for (let j = 0; j < 7; j++) {
      const a = angle + (j === 6 ? 0 : (j % 2 ? -1 : 1) * (0.6 + random() * 0.65))
      const l = 1.44 + random() * 0.9
      mint(
        add(base, dir, 0.14 + j * 0.14),
        [l * cos(a), l * sin(a), 0.3 + random() * 1.58],
        [-sin(a), cos(a), random() - 0.5],
        l * 0.32,
        [0.78, 0.75, 0.55]
      )
    }
  }
  function strawberry(origin, radius, angle, cut = false, facing = 0) {
    if (origin[2] < 4)
      obstacles.push({ x: origin[0], y: origin[1], radius: radius * 1.2, top: origin[2] + radius * 1.2 })
    const forward = [cos(facing), sin(facing), 0],
      side = [-sin(facing), cos(facing), 0]
    const tilt = cut ? 0.81 : 0
    const vertical = add([0, 0, cos(tilt)], forward, sin(tilt))
    const axis = add(add([0, 0, 0], side, sin(angle)), vertical, cos(angle))
    const right = add(
      side.map((v) => v * cos(angle)),
      vertical,
      -sin(angle)
    )
    const front = cross(axis, right)
    const shape = [
      [-1.18, 0.01, 560, 2],
      [-1.1, 0.2, 542, 38],
      [-0.75, 0.5, 450, 98],
      [-0.3, 0.76, 343, 153],
      [0.22, 0.98, 223, 212],
      [0.47, 1, 168, 210],
      [0.77, 0.88, 105, 184],
      [1.01, 0.6, 62, 125],
      [1.09, 0.31, 51, 64],
      [1.06, 0.01, 55, 0],
    ]
    const rings = shape.map(([z, r, y, w]) => [z * radius, r * radius, y, w, 320])
    if (cut) {
      // A real half berry, with its cut plane inclined towards the lens.
      const back = front.map((x) => -x)
      turn(
        fruit,
        origin,
        axis,
        right.map((x) => -x),
        rings,
        [0.93, 0.82, 0.8],
        48,
        0.014,
        true
      )
      patch(fruit, 20, shape.length - 1, white, (u, v) => {
        const [z, r, y, w] = rings[Math.round(v * (shape.length - 1))]
        const p = add(add(add(origin, axis, z), right, r * (u * 2 - 1)), back, -0.012)
        return [p, (934 + (u * 2 - 1) * w * 1.02) / 1254, y / 1254]
      })
    } else turn(fruit, origin, axis, right, rings, [0.89, 0.87, 0.89], 56, 0.012)
    const cap = add(origin, axis, radius * 1.075)
    for (let j = 0; j < 7; j++) {
      const a = (j * tau) / 7
      const d = add(add([0, 0, 0], right, cos(a)), front, sin(a))
      mint(
        cap,
        add(
          d.map((v) => v * 1.23),
          axis,
          -0.37 + random() * 0.97
        ),
        unit(add(cross(axis, d), axis, 0.72)),
        0.31,
        [0.84, 0.84, 0.62]
      )
    }
    tube(plant, (v) => add(add(cap, axis, v * 0.59), right, 0.16 * v * v), 0.07, [0.36, 0.36, 0.12], 4)
  }

  strawberry([33, 11.61, 9.62], 1.93, 0.96, false, 0.32)
  strawberry([22.96, -11.9, 1.57], 1.79, -0.74, false, -0.34)
  strawberry([24.45, 10.43, 1.36], 1.7, 1.04, true, 0.43)
  strawberry([34.35, -15.13, 1.45], 1.71, 0.67)
  strawberry([46.45, -3.78, 1.24], 1.43, 0.8)
  strawberry([40.3, 3.78, 1.15], 1.24, 0.69)
  for (const [x, y, r] of [
    [25.35, -9.8, 1],
    [24.3, 7.18, 1.02],
    [38, 4.08, 0.93],
    [45.4, -2.24, 0.84],
    [47, -3.18, 0.77],
    [43.46, 1.37, 0.94],
  ]) {
    const a = atan2(y, x)
    const rows = [
      [0, 0.01, 1143, 0],
      [0.07, 0.46, 1122, 94],
      [0.24, 0.76, 1081, 163],
      [0.58, 0.96, 1004, 211],
      [0.88, 1, 930, 227],
      [1.31, 0.89, 826, 193],
      [1.57, 0.65, 765, 144],
      [1.72, 0.37, 712, 69],
      [1.65, 0.02, 752, 2],
    ]
    turn(
      fruit,
      [x, y, 0],
      up,
      [-sin(a), cos(a), 0],
      rows.map(([z, d, v, w]) => [z * r, d * r, v, w, 316]),
      [0.84, 0.86, 0.92],
      44,
      0.009
    )
    obstacles.push({ x, y, radius: r, top: r * 1.7 })
  }
  sprig([25.97, -12.6, 0.12], 1.13, 2.7, 0.74)
  sprig([26.95, -11.95, 0.23], 1.48, 4.3, 1.43)
  sprig([27.47, -12.36, 0.18], -2.83, 2.8, 1.32)
  sprig([30.1, -16, 0.2], -1.64, 5.3, 1.6)
  sprig([22.1, -13.33, 0.12], 1.2, 3.1, 0.31)
  sprig([25.86, -13.6, 0.13], -1.8, 4.34, 1.21)
  sprig([28.1, -13.25, 0.08], -1.31, 4.13, 1.48)
  sprig([41, 3.5, 0.12], -1.44, 1.73, 0.72)
  sprig([28.1, -13.19, 0.14], -1.29, 5.1, 0.58)
  sprig([33.89, -8.74, 0.12], 1.17, 3.22, 0.46)
  sprig([44.84, 2.58, 0.08], 0.32, 3.62, 0.94)
  sprig([48.86, -3.19, 0.13], 1.37, 3.63, 1.02)

  // Interlaced willow rods. A narrower base, open mouth and twisted binding.
  const bx = 53,
    by = 5.76
  const wicker = [0.74, 0.45, 0.25]
  obstacles.push({ x: bx, y: by, radius: 6.55, top: 15 })
  patch(cane, 96, 6, [0.3, 0.135, 0.057], (u, v) => [
    [bx + (5 + v) * cos(u * tau), by + (5 + v) * sin(u * tau), 5.23 * v],
    u * 6,
    v,
  ])
  for (let j = 0; j < 34; j++) {
    const a = (j * tau) / 34
    tube(cane, (v) => [bx + (5.2 + v) * cos(a), by + (5.2 + v) * sin(a), 5.22 * v], 0.134, wicker, 5)
  }
  for (let j = 0; j < 17; j++) {
    patch(cane, 224, 8, wicker, (u, v) => {
      const a = u * tau,
        b = v * tau
      const r = 5.23 + j * 0.06 + 0.145 * cos(a * 17 + j * PI) + 0.124 * cos(b)
      return [
        [bx + r * cos(a), by + r * sin(a), 0.19 + j * 0.304 + 0.177 * sin(b) + 0.048 * sin(11 * a + j * 0.9)],
        u * 8,
        v,
        0.76 + 0.13 * sin(a * 17 + j * PI),
      ]
    })
  }
  for (let j = 0; j < 3; j++) {
    patch(cane, 360, 8, [0.8, 0.55, 0.32], (u, v) => {
      const a = u * tau,
        b = v * tau,
        t = 39 * a + (j * tau) / 3
      const r = 6.24 + 0.2 * cos(t) + 0.16 * cos(b)
      return [[bx + r * cos(a), by + r * sin(a), 5.23 + 0.2 * sin(t) + 0.16 * sin(b)], u * 7, v]
    })
  }
  for (let j = 0; j < 14; j++)
    sprig([bx - 3 + random() * 5, by - 3 + random() * 6, 3.9], j * 2.4, 2.9, 1.35 + random() * 1.9)
  for (const [x, y, z, r] of [
    [39.3, 2.68, 0.56, 0.55],
    [45.1, -0.87, 0.59, 0.61],
    [47.62, 7, 5.79, 0.68],
    [48, 8.16, 6.27, 0.63],
    [49, 5, 5.53, 0.61],
  ]) {
    patch(plant, 18, 12, [0.88, 0.052, 0.125], (u, v) => {
      const b = PI * (v - 0.5)
      return [[x + r * cos(u * tau) * cos(b), y + r * sin(u * tau) * cos(b), z + r * sin(b)], u, v]
    })
  }

  function daisy(base, head, radius, tilt, phase, near) {
    const stalk = add(head, base, -1),
      normal = unit([-cos(phase) * sin(tilt), -sin(phase) * sin(tilt), cos(tilt)])
    const side = unit(cross(up, normal)),
      back = cross(normal, side)
    const sway = 0.11 + random() * 0.18
    tube(
      plant,
      (v) => add(add(base, stalk, v), side, sin(v * PI) * 0.38),
      near ? 0.063 : 0.089,
      [0.41, 0.48, 0.127],
      7,
      5,
      sway
    )
    const petalCount = near ? 20 : 18
    for (let j = 0; j < petalCount; j++) {
      const a = (tau * (j + 0.16 * random())) / petalCount
      const d = add(
          side.map((c) => c * cos(a)),
          back,
          sin(a)
        ),
        w = cross(normal, d)
      const droop = 0.37 * random(),
        l = radius * (0.88 + random() * 0.14)
      patch(plant, near ? 4 : 2, near ? 7 : 6, [1.08, 1.048, 0.969], (u, v) => {
        const s = u * 2 - 1
        const p = add(
          add(head, d, l * (0.16 + v * 0.86 - 0.035 * s * s * v)),
          w,
          l * 0.146 * s * (0.64 + 0.36 * sin(PI * v))
        )
        const z = l * (0.09 * sin(v * PI) + 0.05 * s * s + v * v * (0.093 - droop))
        return [add(p, normal, z), u, v, 0.76 + 0.24 * v + 0.05 * sin(PI * u), sway]
      })
    }
    patch(plant, near ? 26 : 14, near ? 10 : 6, [1.12, 0.804, 0.082], (u, v) => {
      const a = u * tau,
        b = (v - 0.18) * 1.92
      const p = add(add(head, side, 0.323 * radius * cos(a) * cos(b)), back, 0.323 * radius * sin(a) * cos(b))
      return [add(p, normal, radius * (0.07 + 0.19 * sin(b))), u, v, 0.85 + random() * 0.2, sway]
    })
  }
  for (const [y, z, r, tilt, phase] of [
    [-1.62, 10.23, 1.78, 0.98, 1.19],
    [2.63, 10.42, 1.88, 1, -0.7],
    [4.82, 14.1, 1.92, 0.63, -0.56],
    [8.37, 11.65, 1.8, 1.02, 0.24],
    [-1.42, 13.15, 1.21, 0.91, -1.3],
    [1.06, 15.25, 1.46, 0.57, 0.62],
    [11.29, 15.55, 1.36, 0.7, 0.8],
  ]) {
    daisy([bx, by + random() * 4 - 2, 4.55], [51.5 + random() * 3, y, z], r, tilt, phase, true)
  }
  // Taller grass and independent flowers provide parallax in front of the far field.
  for (let i = 0; i < 3900; i++) {
    const a = random() * tau,
      r = hem(a) + 2.15 + random() * 24
    const x = r * cos(a),
      y = r * sin(a),
      h = 2.2 + random() ** 2.4 * 13,
      w = 0.04 + random() * 0.32
    const lean = (random() - 0.5) * 12,
      bend = (random() - 0.5) * 11,
      turn = random() * tau
    patch(plant, 2, 4, [0.34 + 0.24 * random(), 0.44 + 0.23 * random(), 0.12 + 0.1 * random()], (u, v) => {
      const side = (u * 2 - 1) * w * (1 - v * v)
      return [
        [
          x + side * cos(turn) + v * v * lean,
          y + side * sin(turn) + v * v * bend,
          v * h - 1.25 - 0.14 * Math.abs(2 * u - 1),
        ],
        u,
        v,
        (0.5 + v * 0.68) * (1.21 - 0.32 * u),
        0.34 * v * v,
      ]
    })
  }
  for (let i = 0; i < 340; i++) {
    const a = random() * tau,
      r = hem(a) + random() * 13 + 3.8,
      t = random() * tau
    mint(
      [r * cos(a), r * sin(a), -0.7],
      [cos(t) * 5, sin(t) * 5, 3 + random() * 6],
      [-sin(t), cos(t), random() - 0.5],
      0.52 + random() * 0.88,
      [0.71, 0.82, 0.63]
    )
  }
  for (let i = 0; i < 119; i++) {
    const a = random() * tau,
      r = hem(a) + random() * 20 + 2,
      x = r * cos(a),
      y = r * sin(a)
    daisy(
      [x, y, -0.56],
      [x + random() * 8 - 4, y + random() * 6 - 3, 4.25 + random() * 12.8],
      1.07 + random() * 1.12,
      0.32 + random() * 0.95,
      a + random() * 2 - 1,
      false
    )
  }
  // Surround the scene on all sides, including when looking steeply up or down.
  patch(field, 192, 32, white, (u, v) => {
    const a = (u - 0.5) * tau,
      b = (v - 0.5) * PI
    return [[190 * cos(a) * cos(b), 190 * sin(a) * cos(b), 190 * sin(b)], u, v]
  })
  return { vertices: new Float32Array(vertices), indices: new Uint32Array(indices), obstacles }
}

if (typeof module !== 'undefined') module.exports = buildPicnic
