// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// The OSDSYS menu cube, ported from DrawOsdCube in src/ee/osdsys/osd_scene.cpp.
// Coordinates are 640x480 display pixels; the canvas shows a window around the
// cube. Timing constants are per 60 Hz frame, as in osd_ui.cpp.

// A long lens keeps the cube from skewing as it turns.
const FOCAL = 400;
const CENTER = { x: 320, y: 240 };
const CUBE = { x: 2.65, z: 11.56, halfSize: 0.84 };
const FLOOR_Y = -2.0;
const VIEW = { x: 262, y: 110, width: 300, height: 270 };
const BACKGROUND = 'rgb(0 1 8)';
const INTENSITY = 0xe8;

const VERTICES = [
  [-1, -1, -1], [1, -1, -1], [1, 1, -1], [-1, 1, -1],
  [-1, -1, 1], [1, -1, 1], [1, 1, 1], [-1, 1, 1],
].map((vertex) => vertex.map((value) => value * CUBE.halfSize));

// Corner order and normals match the BIOS face table.
const FACES = [
  { corners: [0, 1, 2, 3], normal: [0, 0, -1] },
  { corners: [5, 4, 7, 6], normal: [0, 0, 1] },
  { corners: [4, 0, 3, 7], normal: [-1, 0, 0] },
  { corners: [1, 5, 6, 2], normal: [1, 0, 0] },
  { corners: [3, 2, 6, 7], normal: [0, 1, 0] },
  { corners: [4, 5, 1, 0], normal: [0, -1, 0] },
];

// Face lighting, as in ShadeCubeFace: a glow term keeps every face lit, a light
// from the upper left brightens faces turned toward it, and faces pointing at the
// viewer brighten so the cube looks lit from inside.
const LIGHTING = { glow: 0.56, key: 0.36, facing: 0.28, highlight: 0.4 };
const LIGHT = [-0.4963, 0.7444, -0.4467];

function dot(a, b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

function shadeFace(normal, center) {
  const lit = Math.max(0, dot(normal, LIGHT));
  const towardViewer = Math.max(0, -dot(normal, center) / Math.sqrt(dot(center, center)));
  const white = LIGHTING.highlight * lit ** 6;
  const brightness = LIGHTING.glow + LIGHTING.key * lit + LIGHTING.facing * towardViewer;
  const teal = Math.floor(Math.min(255, INTENSITY * brightness + 255 * white));
  return `rgb(${Math.floor(255 * white)} ${teal} ${teal})`;
}

function project([x, y, z]) {
  return [CENTER.x + (x * FOCAL) / z, CENTER.y - (y * FOCAL) / z];
}

// RotationY(yaw) * RotationX(pitch), applied right to left.
function rotate([x, y, z], yaw, pitch) {
  const y1 = y * Math.cos(pitch) - z * Math.sin(pitch);
  const z1 = y * Math.sin(pitch) + z * Math.cos(pitch);
  return [x * Math.cos(yaw) + z1 * Math.sin(yaw), y1, -x * Math.sin(yaw) + z1 * Math.cos(yaw)];
}

function transform(point, yaw, pitch, bob) {
  const [x, y, z] = rotate(point, yaw, pitch);
  return [x + CUBE.x, y + bob, z + CUBE.z];
}

// GS Gouraud fades both colour and alpha to zero at the rim, and additive
// blending multiplies them, so the light falls off as (1 - r)^2.
function radialLight(context, [x, y], radiusX, radiusY, alpha) {
  const peak = (0xa0 * alpha) / 0x80 / 255;
  const gradient = context.createRadialGradient(0, 0, 0, 0, 0, 1);
  for (let step = 0; step <= 8; step += 1) {
    const r = step / 8;
    gradient.addColorStop(r, `rgb(0 ${255 * peak * (1 - r) ** 2} ${255 * peak * (1 - r) ** 2})`);
  }
  context.save();
  context.translate(x, y);
  context.scale(radiusX, radiusY);
  context.fillStyle = gradient;
  context.beginPath();
  context.arc(0, 0, 1, 0, Math.PI * 2);
  context.fill();
  context.restore();
}

function draw(context, yaw, pitch, bob) {
  context.globalCompositeOperation = 'source-over';
  context.fillStyle = BACKGROUND;
  context.fillRect(VIEW.x, VIEW.y, VIEW.width, VIEW.height);

  context.globalCompositeOperation = 'lighter';
  radialLight(context, project([CUBE.x, FLOOR_Y, CUBE.z]), 120, 48, 0x30);
  radialLight(context, project([CUBE.x, bob, CUBE.z]), 87, 86, 0x24);

  context.globalCompositeOperation = 'source-over';
  const points = VERTICES.map((vertex) => project(transform(vertex, yaw, pitch, bob)));
  for (const face of FACES) {
    const [a, b, c] = face.corners.map((index) => points[index]);
    const area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
    if (area >= 0) {
      continue;
    }
    context.beginPath();
    face.corners.forEach((index, order) => {
      const [x, y] = points[index];
      if (order === 0) {
        context.moveTo(x, y);
      } else {
        context.lineTo(x, y);
      }
    });
    context.closePath();
    const center = transform(face.normal.map((value) => value * CUBE.halfSize), yaw, pitch, bob);
    const color = shadeFace(rotate(face.normal, yaw, pitch), center);
    context.fillStyle = color;
    context.strokeStyle = color;
    context.fill();
    context.stroke();
  }
}

function bobOffset(phase) {
  const direction = phase < 0.5 ? phase * 2 : (1 - phase) * 2;
  const smooth = direction * direction * (3 - 2 * direction);
  return (smooth * 2 - 1) * 0.22;
}

function start(canvas) {
  const context = canvas.getContext('2d');
  if (!context) {
    return;
  }

  const state = { yaw: 0.7, pitch: 0.35, velocity: 0.012, phase: 0.25, visible: true, last: 0 };
  const still = window.matchMedia('(prefers-reduced-motion: reduce)');

  function resize() {
    const scale = (canvas.clientWidth * Math.min(window.devicePixelRatio || 1, 2)) / VIEW.width;
    canvas.width = Math.round(VIEW.width * scale);
    canvas.height = Math.round(VIEW.height * scale);
    context.setTransform(scale, 0, 0, scale, -VIEW.x * scale, -VIEW.y * scale);
    context.lineWidth = 1 / scale;
    context.lineJoin = 'round';
  }

  function render() {
    draw(context, state.yaw, state.pitch, bobOffset(state.phase));
  }

  function frame(time) {
    const frames = state.last ? Math.min((time - state.last) / (1000 / 60), 4) : 1;
    state.last = time;
    state.yaw = (state.yaw + state.velocity * frames) % (Math.PI * 2);
    state.velocity += (0.012 - state.velocity) * (1 - 0.94 ** frames);
    state.pitch = (state.pitch + 0.0072 * frames) % (Math.PI * 2);
    state.phase = (state.phase + frames / 360) % 1;
    render();
    if (state.visible && !still.matches) {
      requestAnimationFrame(frame);
    } else {
      state.last = 0;
    }
  }

  function run() {
    if (state.visible && !still.matches) {
      requestAnimationFrame(frame);
    } else {
      render();
    }
  }

  resize();
  render();
  new ResizeObserver(() => {
    resize();
    render();
  }).observe(canvas);
  new IntersectionObserver(([entry]) => {
    const wasVisible = state.visible;
    state.visible = entry.isIntersecting;
    if (state.visible && !wasVisible) {
      run();
    }
  }).observe(canvas);
  still.addEventListener('change', run);

  // A tap spins it, like pressing left or right in the menu.
  canvas.addEventListener('pointerdown', () => {
    state.velocity += 0.10;
    if (still.matches) {
      state.yaw += 0.6;
      render();
    }
  });

  run();
}

const canvas = document.querySelector('#cube');
if (canvas) {
  start(canvas);
}
