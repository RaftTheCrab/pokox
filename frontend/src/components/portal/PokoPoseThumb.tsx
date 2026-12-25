'use client';

import { useEffect, useRef, useState } from 'react';
import * as THREE from 'three';
import { GLTFLoader, type GLTF } from 'three/examples/jsm/loaders/GLTFLoader.js';
import type { PokoAnimation } from './PokoAvatar3D';

const MODEL_URL = '/models/pokodefault.glb';
const THUMB_SIZE = 224;

interface AvatarColors {
  head: string;
  torso: string;
  arms: string;
  legs: string;
  armL?: string;
  armR?: string;
  legL?: string;
  legR?: string;
}

const SAMPLE_TIME_FOR_CLIP: Record<PokoAnimation, number> = {
  Poko_Idle: 0.2,
  Poko_Wave: 0.55,
  Poko_Walk: 0.3,
  Poko_Run: 0.22,
};

const YAW_FOR_CLIP: Record<PokoAnimation, number> = {
  Poko_Idle: 0.22,
  Poko_Wave: 0.26,
  Poko_Walk: 0.72,
  Poko_Run: 0.78,
};

// Shared singleton loader + single offscreen WebGL renderer so even many animated cards
// use only ONE WebGL context total (no context loss, no lag).
let cachedGltfPromise: Promise<GLTF> | null = null;

function loadBaseGltf(): Promise<GLTF> {
  if (!cachedGltfPromise) {
    cachedGltfPromise = new Promise<GLTF>((resolve, reject) => {
      const loader = new GLTFLoader();
      loader.load(MODEL_URL, resolve, undefined, (err) => {
        cachedGltfPromise = null;
        reject(err);
      });
    });
  }
  return cachedGltfPromise;
}

interface SharedStage {
  renderer: THREE.WebGLRenderer;
  scene: THREE.Scene;
  camera: THREE.PerspectiveCamera;
  root: THREE.Object3D;
  mixer: THREE.AnimationMixer;
  clips: Map<string, THREE.AnimationClip>;
  actions: Map<string, THREE.AnimationAction>;
  materials: {
    head: THREE.MeshStandardMaterial[];
    torso: THREE.MeshStandardMaterial[];
    armL: THREE.MeshStandardMaterial[];
    armR: THREE.MeshStandardMaterial[];
    legL: THREE.MeshStandardMaterial[];
    legR: THREE.MeshStandardMaterial[];
  };
  center: THREE.Vector3;
  size: THREE.Vector3;
  maxDim: number;
}

let sharedStagePromise: Promise<SharedStage> | null = null;
let sharedStageReady: SharedStage | null = null;

function getSharedStage(): Promise<SharedStage> {
  if (sharedStageReady) return Promise.resolve(sharedStageReady);
  if (sharedStagePromise) return sharedStagePromise;

  sharedStagePromise = loadBaseGltf()
    .then((gltf) => {
      const renderer = new THREE.WebGLRenderer({
        antialias: true,
        alpha: true,
        preserveDrawingBuffer: true,
        powerPreference: 'low-power',
      });
      renderer.setSize(THUMB_SIZE, THUMB_SIZE);
      renderer.setPixelRatio(1);
      renderer.outputColorSpace = THREE.SRGBColorSpace;
      renderer.toneMapping = THREE.ACESFilmicToneMapping;
      renderer.toneMappingExposure = 1.12;

      const scene = new THREE.Scene();
      scene.add(new THREE.HemisphereLight('#f8fafc', '#262b38', 1.45));

      const keyLight = new THREE.DirectionalLight('#ffffff', 1.1);
      keyLight.position.set(2.8, 5, 4.2);
      scene.add(keyLight);

      const backFill = new THREE.DirectionalLight('#e2e8f0', 0.55);
      backFill.position.set(-3, 2.5, -3.5);
      scene.add(backFill);

      const root = gltf.scene.clone(true);
      const hasSplitParts = Boolean(
        root.getObjectByName('Poko_Head') || root.getObjectByName('Poko_Torso'),
      );

      const materials: SharedStage['materials'] = {
        head: [],
        torso: [],
        armL: [],
        armR: [],
        legL: [],
        legR: [],
      };

      const makeMat = () =>
        new THREE.MeshStandardMaterial({
          color: new THREE.Color('#ffffff'),
          roughness: 0.52,
          metalness: 0.02,
        });

      root.traverse((obj) => {
        if (!(obj instanceof THREE.Mesh)) return;
        const name = obj.name || '';
        const parentName = obj.parent?.name || '';
        const label = `${name} ${parentName}`;

        if (
          hasSplitParts &&
          (name === 'Poko_Body' || name === 'Poko_Body_mesh' || parentName === 'Poko_Body')
        ) {
          obj.visible = false;
          return;
        }
        if (/Poko_Face/i.test(label)) {
          const src = obj.material;
          if (src instanceof THREE.MeshStandardMaterial) {
            const mat = src.clone();
            mat.transparent = true;
            mat.alphaTest = 0.05;
            mat.depthWrite = false;
            mat.side = THREE.FrontSide;
            obj.material = mat;
          }
          return;
        }

        if (/Poko_Head/i.test(label)) {
          const m = makeMat();
          obj.material = m;
          materials.head.push(m);
        } else if (/Poko_Torso/i.test(label)) {
          const m = makeMat();
          obj.material = m;
          materials.torso.push(m);
        } else if (/Poko_ArmL/i.test(label)) {
          const m = makeMat();
          obj.material = m;
          materials.armL.push(m);
        } else if (/Poko_ArmR/i.test(label)) {
          const m = makeMat();
          obj.material = m;
          materials.armR.push(m);
        } else if (/Poko_LegL/i.test(label)) {
          const m = makeMat();
          obj.material = m;
          materials.legL.push(m);
        } else if (/Poko_LegR/i.test(label)) {
          const m = makeMat();
          obj.material = m;
          materials.legR.push(m);
        }
      });

      scene.add(root);

      const box = new THREE.Box3().setFromObject(root);
      const center = new THREE.Vector3();
      const size = new THREE.Vector3();
      box.getCenter(center);
      box.getSize(size);
      const maxDim = Math.max(size.y, size.x, 1);

      const camera = new THREE.PerspectiveCamera(34, 1, 0.05, 50);

      const mixer = new THREE.AnimationMixer(root);
      const clips = new Map<string, THREE.AnimationClip>();
      const actions = new Map<string, THREE.AnimationAction>();
      for (const clip of gltf.animations ?? []) {
        clips.set(clip.name, clip);
        actions.set(clip.name, mixer.clipAction(clip));
      }

      const stage: SharedStage = { renderer, scene, camera, root, mixer, clips, actions, materials, center, size, maxDim };
      sharedStageReady = stage;
      return stage;
    })
    .catch((err) => {
      sharedStagePromise = null;
      throw err;
    });

  return sharedStagePromise;
}

function renderToCanvas(
  stage: SharedStage,
  targetCanvas: HTMLCanvasElement,
  colors: AvatarColors,
  animation: PokoAnimation,
  timeSec: number,
) {
  const apply = (mats: THREE.MeshStandardMaterial[], hex: string) => {
    for (const m of mats) m.color.set(hex);
  };
  apply(stage.materials.head, colors.head);
  apply(stage.materials.torso, colors.torso);
  apply(stage.materials.armL, colors.armL ?? colors.arms);
  apply(stage.materials.armR, colors.armR ?? colors.arms);
  apply(stage.materials.legL, colors.legL ?? colors.legs);
  apply(stage.materials.legR, colors.legR ?? colors.legs);

  // Sample the exact clip at wrapped timestamp with zero drift
  stage.mixer.stopAllAction();
  const clip =
    stage.clips.get(animation) ??
    stage.clips.get('Poko_Idle') ??
    stage.clips.values().next().value;
  if (clip) {
    const action = stage.actions.get(clip.name);
    if (action) {
      const dur = Math.max(clip.duration, 0.1);
      const wrapped = ((timeSec % dur) + dur) % dur;
      action.reset();
      action.enabled = true;
      action.setEffectiveWeight(1);
      action.setEffectiveTimeScale(1);
      action.play();
      action.time = wrapped;
      stage.mixer.update(0);
    }
  }
  stage.root.updateMatrixWorld(true);

  const yaw = YAW_FOR_CLIP[animation] ?? 0.25;
  const pitch = 0.08;
  const dist = stage.maxDim * 2.4;

  stage.camera.position.set(
    stage.center.x + Math.sin(yaw) * Math.cos(pitch) * dist,
    stage.center.y + Math.sin(pitch) * dist,
    stage.center.z + Math.cos(yaw) * Math.cos(pitch) * dist,
  );
  stage.camera.lookAt(stage.center.x, stage.center.y, stage.center.z);

  stage.renderer.render(stage.scene, stage.camera);

  const ctx = targetCanvas.getContext('2d');
  if (!ctx) return;
  ctx.clearRect(0, 0, targetCanvas.width, targetCanvas.height);
  ctx.drawImage(stage.renderer.domElement, 0, 0, targetCanvas.width, targetCanvas.height);
}

// Global throttled RAF loop shared by all mounted live-animated thumbnails
interface LiveSubscriber {
  canvas: HTMLCanvasElement;
  getState: () => { colors: AvatarColors; animation: PokoAnimation; animate: boolean };
  hovered: boolean;
}

const subscribers = new Set<LiveSubscriber>();
let rafId: number | null = null;
let lastTickMs = 0;

function tick(nowMs: number) {
  if (subscribers.size === 0) {
    rafId = null;
    return;
  }
  rafId = requestAnimationFrame(tick);

  if (document.hidden) return;
  // ~30 fps is silky smooth for small preview cards and very light on CPU/GPU
  if (nowMs - lastTickMs < 32) return;
  lastTickMs = nowMs;

  if (!sharedStageReady) return;
  const tSec = nowMs / 1000;

  for (const sub of subscribers) {
    const { colors, animation, animate } = sub.getState();
    if (!animate && !sub.hovered) continue;
    renderToCanvas(sharedStageReady, sub.canvas, colors, animation, tSec);
  }
}

function ensureLoop() {
  if (rafId === null && subscribers.size > 0) {
    rafId = requestAnimationFrame(tick);
  }
}

const staticThumbCache = new Map<string, string>();

export function PokoPoseThumb({
  colors,
  animation = 'Poko_Idle',
  alt = '',
  animate = false,
  animateOnHover = false,
}: {
  colors: AvatarColors;
  animation?: PokoAnimation;
  alt?: string;
  /** Play the real 3D animation continuously inside the thumbnail card. */
  animate?: boolean;
  /** Play the animation only while hovering the card (nice for Outfits). */
  animateOnHover?: boolean;
}) {
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const propsRef = useRef({ colors, animation, animate });
  propsRef.current = { colors, animation, animate };

  const [ready, setReady] = useState(false);

  const armL = colors.armL ?? colors.arms;
  const armR = colors.armR ?? colors.arms;
  const legL = colors.legL ?? colors.legs;
  const legR = colors.legR ?? colors.legs;
  const colorKey = `${animation}|${colors.head}|${colors.torso}|${armL}|${armR}|${legL}|${legR}`;

  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas) return;
    let active = true;

    const sub: LiveSubscriber = {
      canvas,
      getState: () => propsRef.current,
      hovered: false,
    };

    const onEnter = () => {
      sub.hovered = true;
      if (animateOnHover) {
        subscribers.add(sub);
        ensureLoop();
      }
    };
    const onLeave = () => {
      sub.hovered = false;
      if (animateOnHover && !animate) {
        subscribers.delete(sub);
      }
    };

    if (animateOnHover) {
      canvas.addEventListener('pointerenter', onEnter);
      canvas.addEventListener('pointerleave', onLeave);
    }

    getSharedStage()
      .then((stage) => {
        if (!active) return;
        const sampleT = SAMPLE_TIME_FOR_CLIP[animation] ?? 0.2;
        renderToCanvas(stage, canvas, propsRef.current.colors, animation, sampleT);
        setReady(true);

        if (animate) {
          subscribers.add(sub);
          ensureLoop();
        } else {
          try {
            staticThumbCache.set(colorKey, canvas.toDataURL('image/png'));
          } catch {
            // ignore
          }
        }
      })
      .catch(() => {
        if (active) setReady(false);
      });

    return () => {
      active = false;
      subscribers.delete(sub);
      if (animateOnHover) {
        canvas.removeEventListener('pointerenter', onEnter);
        canvas.removeEventListener('pointerleave', onLeave);
      }
    };
  }, [colorKey, animation, animate, animateOnHover]);

  return (
    <canvas
      ref={canvasRef}
      width={THUMB_SIZE}
      height={THUMB_SIZE}
      role="img"
      aria-label={alt || `${animation} preview`}
      style={{
        width: '100%',
        height: '100%',
        objectFit: 'contain',
        display: 'block',
        opacity: ready ? 1 : 0,
        transition: 'opacity 160ms ease',
      }}
    />
  );
}
