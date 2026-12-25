'use client';

import { useEffect, useState } from 'react';
import * as THREE from 'three';
import { GLTFLoader, type GLTF } from 'three/examples/jsm/loaders/GLTFLoader.js';

const MODEL_URL = '/models/pokodefault.glb';
const headshotCache = new Map<string, string>();
const inFlight = new Map<string, Promise<string | null>>();

// Cache the parsed GLB once so we never re-fetch or re-parse for each friend color combo.
let cachedGltfPromise: Promise<GLTF> | null = null;
// Serialize offscreen WebGL renders so browsers never exhaust WebGL contexts or stall the GPU.
let renderQueue: Promise<void> = Promise.resolve();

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

function renderHeadshot(colors: {
  head: string;
  torso: string;
  arms: string;
  legs: string;
  armL?: string;
  armR?: string;
  legL?: string;
  legR?: string;
}): Promise<string | null> {
  const armL = colors.armL ?? colors.arms;
  const armR = colors.armR ?? colors.arms;
  const legL = colors.legL ?? colors.legs;
  const legR = colors.legR ?? colors.legs;
  const key = `${colors.head}|${colors.torso}|${armL}|${armR}|${legL}|${legR}`;
  const cached = headshotCache.get(key);
  if (cached) return Promise.resolve(cached);

  try {
    const stored = sessionStorage.getItem(`poko_hs_v1:${key}`);
    if (stored) {
      headshotCache.set(key, stored);
      return Promise.resolve(stored);
    }
  } catch {
    // ignore
  }

  const pending = inFlight.get(key);
  if (pending) return pending;

  const promise = new Promise<string | null>((resolve) => {
    renderQueue = renderQueue
      .catch(() => undefined)
      .then(async () => {
        const alreadyCached = headshotCache.get(key);
        if (alreadyCached) {
          resolve(alreadyCached);
          return;
        }
        let renderer: THREE.WebGLRenderer | null = null;
        try {
          const gltf = await loadBaseGltf();
          const size = 256;
          renderer = new THREE.WebGLRenderer({
            antialias: true,
            alpha: true,
            preserveDrawingBuffer: true,
            powerPreference: 'low-power',
          });
          renderer.setSize(size, size);
          renderer.setPixelRatio(1);
          renderer.outputColorSpace = THREE.SRGBColorSpace;
          renderer.toneMapping = THREE.ACESFilmicToneMapping;
          renderer.toneMappingExposure = 1.12;

          const scene = new THREE.Scene();

          const hemi = new THREE.HemisphereLight('#f8fafc', '#262b38', 1.15);
          scene.add(hemi);

          const keyLight = new THREE.DirectionalLight('#fff8eb', 1.45);
          keyLight.position.set(2.5, 4.5, 3.8);
          scene.add(keyLight);

          const rimLight = new THREE.DirectionalLight('#93c5fd', 0.65);
          rimLight.position.set(-3, 2.5, -3);
          scene.add(rimLight);

          const root = gltf.scene.clone(true);
          const hasSplitParts = Boolean(
            root.getObjectByName('Poko_Head') || root.getObjectByName('Poko_Torso'),
          );

          let headBox: THREE.Box3 | null = null;
          const clonedMaterials: THREE.Material[] = [];

          root.traverse((obj) => {
            if (!(obj instanceof THREE.Mesh)) return;
            const name = obj.name || '';
            const parentName = obj.parent?.name || '';
            const label = `${name} ${parentName}`;

            if (hasSplitParts && (name === 'Poko_Body' || name === 'Poko_Body_mesh' || parentName === 'Poko_Body')) {
              obj.visible = false;
              return;
            }

            if (/Poko_Face/i.test(label)) {
              obj.castShadow = false;
              obj.receiveShadow = false;
              obj.renderOrder = 2;
              const src = obj.material;
              if (src instanceof THREE.MeshStandardMaterial) {
                const mat = src.clone();
                mat.transparent = true;
                mat.alphaTest = 0.05;
                mat.depthWrite = false;
                mat.side = THREE.FrontSide;
                mat.needsUpdate = true;
                obj.material = mat;
                clonedMaterials.push(mat);
              }
              return;
            }

            const setPartColor = (hex: string) => {
              const src = Array.isArray(obj.material) ? obj.material[0] : obj.material;
              const mat =
                src instanceof THREE.MeshStandardMaterial
                  ? src.clone()
                  : new THREE.MeshStandardMaterial({ roughness: 0.45, metalness: 0.04 });
              mat.color.set(hex);
              mat.needsUpdate = true;
              obj.material = mat;
              clonedMaterials.push(mat);
            };

            if (/Poko_Head/i.test(label)) {
              setPartColor(colors.head);
              headBox = new THREE.Box3().setFromObject(obj);
            } else if (/Poko_Torso/i.test(label)) {
              setPartColor(colors.torso);
            } else if (/Poko_ArmL/i.test(label)) {
              setPartColor(armL);
            } else if (/Poko_ArmR/i.test(label)) {
              setPartColor(armR);
            } else if (/Poko_Arm/i.test(label)) {
              setPartColor(colors.arms);
            } else if (/Poko_LegL/i.test(label)) {
              setPartColor(legL);
            } else if (/Poko_LegR/i.test(label)) {
              setPartColor(legR);
            } else if (/Poko_Leg/i.test(label)) {
              setPartColor(colors.legs);
            }
          });

          scene.add(root);

          const fullBox = new THREE.Box3().setFromObject(root);
          const fullSize = new THREE.Vector3();
          fullBox.getSize(fullSize);

          const focusBox = headBox ?? fullBox;
          const headCenter = new THREE.Vector3();
          const headSize = new THREE.Vector3();
          focusBox.getCenter(headCenter);
          focusBox.getSize(headSize);

          const targetY = headCenter.y - headSize.y * 0.16;
          const camDist = Math.max(headSize.y * 3.15, fullSize.y * 0.92);
          const yaw = 0.28;
          const pitch = 0.1;

          const camera = new THREE.PerspectiveCamera(32, 1, 0.05, 50);
          camera.position.set(
            headCenter.x + Math.sin(yaw) * Math.cos(pitch) * camDist,
            targetY + Math.sin(pitch) * camDist,
            headCenter.z + Math.cos(yaw) * Math.cos(pitch) * camDist,
          );
          camera.lookAt(headCenter.x, targetY, headCenter.z);

          renderer.render(scene, camera);
          const dataUrl = renderer.domElement.toDataURL('image/png');

          for (const mat of clonedMaterials) mat.dispose();

          if (dataUrl) {
            headshotCache.set(key, dataUrl);
            try {
              sessionStorage.setItem(`poko_hs_v1:${key}`, dataUrl);
            } catch {
              // ignore quota errors
            }
          }

          resolve(dataUrl);
        } catch {
          resolve(null);
        } finally {
          renderer?.dispose();
          renderer?.forceContextLoss();
          inFlight.delete(key);
        }
      });
  });

  inFlight.set(key, promise);
  return promise;
}

export function PokoHeadshot({
  headColor = '#facc15',
  torsoColor = '#2563eb',
  armsColor = '#facc15',
  legsColor = '#1f2937',
  armLColor,
  armRColor,
  legLColor,
  legRColor,
  size = 22,
  border,
}: {
  headColor?: string;
  torsoColor?: string;
  armsColor?: string;
  legsColor?: string;
  armLColor?: string;
  armRColor?: string;
  legLColor?: string;
  legRColor?: string;
  size?: number;
  border?: string;
}) {
  const armL = armLColor ?? armsColor;
  const armR = armRColor ?? armsColor;
  const legL = legLColor ?? legsColor;
  const legR = legRColor ?? legsColor;
  const key = `${headColor}|${torsoColor}|${armL}|${armR}|${legL}|${legR}`;
  const [src, setSrc] = useState<string | null>(() => headshotCache.get(key) ?? null);

  useEffect(() => {
    let active = true;
    const cached = headshotCache.get(key);
    if (cached) {
      setSrc(cached);
      return;
    }
    renderHeadshot({
      head: headColor,
      torso: torsoColor,
      arms: armsColor,
      legs: legsColor,
      armL,
      armR,
      legL,
      legR,
    }).then((url) => {
      if (active && url) setSrc(url);
    });
    return () => {
      active = false;
    };
  }, [key, headColor, torsoColor, armsColor, legsColor, armL, armR, legL, legR]);

  return (
    <span
      style={{
        width: size,
        height: size,
        borderRadius: '50%',
        overflow: 'hidden',
        flexShrink: 0,
        display: 'inline-flex',
        alignItems: 'center',
        justifyContent: 'center',
        background: 'radial-gradient(circle at 50% 35%, #343947 0%, #1c1f27 100%)',
        border: border ?? '1px solid rgba(255,255,255,0.14)',
      }}
    >
      {src ? (
        <img
          src={src}
          alt=""
          width={size}
          height={size}
          loading="lazy"
          decoding="async"
          style={{ width: '100%', height: '100%', objectFit: 'cover', display: 'block' }}
        />
      ) : null}
    </span>
  );
}
